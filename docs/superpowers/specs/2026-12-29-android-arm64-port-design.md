# Android arm64 port — design

Date: 2026-12-29
Status: approved (approach chosen in conversation: "Native arm64 port, phased")

## Intent

Run the recompiled Xbox games (UC2 first, then Riddick and Obi-Wan) natively on
Android arm64 phones, from the user's own disc, with no PC and no translation
layer (no Box64, no Termux). The user asked to "devise how you can port these
launchers to android, and then do it"; the chosen route is a phased native
arm64 port starting with UC2 because its codebase is the cleanest: one Linux
runtime, one Rust recompiler, one Qt/QML launcher, docs and tests in tree.

## Goals

- An arm64-v8a APK that runs UC2 from a user-supplied Xbox ISO, using the
  same Vulkan renderer and SDL3 layer as the Linux build. The game library is
  precompiled on the PC at APK build time and sits inside the APK; the phone
  never compiles the game.
- Same game behaviour on device as on the Linux port: SDL gamepad input,
  saves, settings.
- A PC-side build path (the convention of Android recomp ports): lift the
  game from the user's ISO on the PC, cross-compile it to arm64 and package
  it in the APK; at runtime the user picks the folder holding their game
  files (ISO) with the Android folder picker and presses Play.
- Reuse the SDK-side fixes for Riddick and Obi-Wan afterwards; do not fork UC2
  into a separate codebase — the Linux build keeps working.

## Non-goals (v1)

- No full parity of every launcher tab on day one. Core flow: pick game
  folder, check files, play, settings, saves. Online lobby, texture packs,
  shader precompile UI, cheats tabs can lag.
- No x86/x86-64 Android, no ARMv7, no iOS.
- No game data in the repo or the APK.
- No Riddick/Obi work in P0/P1 except keeping the shared design.

## Constraints (found in the code)

- **Host x87/SSE state is x86-only in UC2.** The runtime keeps the guest FPU
  state in the host CPU: `runtime/src/cpu/fpu_guard.h` uses `<xmmintrin.h>`
  and inline asm (`fnstenv`/`fldcw`/`fnstcw`/`fnstsw`/`fldenv`),
  `runtime/include/uc2rt/guest.h` implements the x87 helpers on top of host
  `long double` (80-bit x87) and `fldcw`, `runtime/src/cpu/thread.cpp` does
  `fninit`/`fldcw`/`fldenv`, and `runtime/src/cpu/time.cpp` calls
  `__builtin_ia32_pause()`. On arm64 there is no x87, `long double` is not
  80-bit, and FPSR semantics differ, so the guest x87 state must become a
  software implementation (or a soft-FPU layer) shared by the runtime and the
  lifted-code helper ABI. This is the main risk and the biggest chunk.
- Lifted game C is arch-neutral C11 (`shard_*.c` call `uc2_x87_*`/`uc2_sse_*`
  helpers). Only `GENERATED_C_FLAGS` is host-specific: it includes
  `-mno-red-zone`, which arm64 must drop; the flag list needs to become
  target-aware.
- Bionic vs glibc: `runtime/CMakeLists.txt` links the Rust staticlib with
  `gcc_s;util;rt;pthread;m;dl;c` — `librt`/`libutil` do not exist on Android;
  `memfd_create` needs API 30; `dlopen(path, RTLD_NOW)` of `uc2_game.so`
  needs `libuc2rt.so` resolvable (SONAME + app native lib dir).
- SDL3 on Android needs the Java `SDLActivity` + JNI glue and an SDL
  entry point; the runtime creates windows with `SDL_WINDOW_VULKAN` and polls
  `SDL_WaitEventTimeout`, which maps onto the Android backend.
- Vulkan: system loader `libvulkan.so` from the NDK; swapchain from the
  Android surface via SDL3; shader cache must move to app-private dirs.
- shaderc (glslang) must be built for arm64 Android; Rust crates
  (`uc2fs-ffi`, `xrecomp`) must be cross-compiled to
  `aarch64-linux-android`.
- XDG paths do not exist on Android; `--data-dir`, plain file paths from the
  folder picker and app-private dirs replace them.
- The reference recomp port Fallout_Android (github.com/ttom795/Fallout_Android)
  sets the conventions this port follows: precompiled game code in the APK
  (built on the PC with the user's game files), a plain Android launcher
  activity (no Qt), a folder picker (ACTION_OPEN_DOCUMENT_TREE converted to a
  plain path), `targetSdk 29` + `requestLegacyExternalStorage` so the native
  code can read the game folder with plain file calls, validation of the
  user's game files in the launcher, saves/settings written inside the game
  folder, an SDLActivity subclass that passes the folder as argv to native
  code, minSdk 28, arm64-v8a only.
- This server has Docker and network, but no Android SDK/NDK, no emulator
  with KVM access, and no phone. Builds can be verified, on-device behaviour
  must be checked by the user on their phone.

## Approaches considered

1. **Native arm64 port, phased (chosen).** Rebuild runtime + recompiler +
   game for arm64-v8a, replace the host x87 layer, ship an SDL3 Android
   activity and UI, with the game library cross-built on the PC first and
   on-device compilation later. True native port, reusable for all three
   games, heaviest work, needs device testing by the user.
2. **Termux/Box64 wrapper.** Run the existing x86-64 Linux build via Termux,
   proot, Box64 and Turnip. Fastest to a running game, but not native, poor
   battery/CPU, and Obi-Wan is Windows-only (needs Wine+Box64).
3. **Launcher UI only, remote host.** Port just the launcher front-ends and
   connect to a PC running the game. Smallest scope, but the phone still
   needs a PC and the game doesn't run on device.

Chosen: 1, because the user wants the games running on the phone itself and
UC2's architecture (clean C runtime, Rust recompiler, SDL3 + Vulkan) is the
best base to reuse across the other two.

## How — phases

### P0 — ARM64 build spike (UC2, no UI)

- Provision NDK (r27+), CMake/Ninja, Android SDK build-tools/platform, and
  Rust `aarch64-linux-android` target (Docker container or local prefix).
- Cross-compile, for `arm64-v8a`:
  - `libuc2fs_ffi.a` (Rust staticlib) and `xrecomp` (host tool, optionally
    arm64 too);
  - SDL3 (Android backend), shaderc, toml++, FSR embed;
  - `libuc2rt.so` and `uc2-run` from `runtime/`.
- Port the x86-only bits: software x87/FPU state and helpers (`guest.h`,
  `fpu_guard.h`, `thread.cpp`, `time.cpp`), bionic link fixes, target-aware
  `GENERATED_C_FLAGS` in `xrecomp`.
- Cross-build `uc2_game.so` for arm64 from a user ISO on the server, via a
  new script; link against the arm64 `libuc2rt.so` with `--no-undefined`.
- Verification: compile/link success, no x86 intrinsics/asm left under
  `NDK` toolchain, host Linux tests still pass.

### P1 — Android app (APK)

Follow the Fallout_Android conventions (see Constraints):

- `android/` Gradle project: `LauncherActivity` (plain Android views, landscape)
  with a "Choose game folder" button (`ACTION_OPEN_DOCUMENT_TREE`, tree URI →
  plain path; legacy storage on `targetSdk 29`), a readiness check of the
  chosen folder (an Xbox ISO/DVD image present), a Graphism/settings row if
  needed, and Play. SharedPreferences remembers the folder.
- `GameActivity extends org.libsdl.app.SDLActivity` (SDL3 Java sources),
  `getLibraries()` returning `SDL3`, `main`, ..., `getArguments()` returning
  `--iso <iso path> --game <game lib> --data-dir <game folder>/uc2-data`.
  `main()` in the runtime is renamed by SDL_main and called by SDLActivity in
  the app process (no exec).
- The game library is precompiled at APK build time: `xrecomp lift` the user's
  ISO on the PC into generated C, compile it for arm64 with the NDK into
  `libuc2_game.so`, package it in the APK (jniLibs). `scripts/build-apk.sh`
  chains lift → NDK game build → gradle assemble. Missing ISO at build time
  fails the build with a clear message; the APK contains no game data.
- Saves/settings/logs go in `<game folder>/uc2-data` (passed as `--data-dir`),
  like Fallout's `<game folder>/port/save`; the launcher creates it.
- Touch → virtual gamepad overlay plus physical controller (SDL gamepad).
- Bundled `arm64-v8a` libs: `libSDL3.so`, `libuc2rt.so`, `libuc2_game.so`,
  `libmain.so` (SDL entry), shaderc static.
- Verification: APK builds and installs via `adb`; user runs it on phone.

### P2 — Riddick and Obi-Wan

- Port the shared Xbox XBE Recomp SDK (same FPU/SDL3/Bionic work) and their
  ImGui menu to the Android shell; Obi-Wan's SDK comes from its upstream fork
  and its Windows-only scripts have to be replaced.

## Calls made for the builder

- minSdk 30 (for `memfd_create`), target the current NDK API level.
- Keep `uc2-run`'s CLI and logic; the Android build calls its `main` through
  SDLActivity's SDL_main entry with argv from `getArguments()` (a small JNI
  entry instead of spawning processes from Java).
- The game library is built on the PC at APK build time; nothing compiles on
  the device, and the app has no script/node/rust toolchain.
- Linux build stays the default; Android is an opt-in CMake toolchain /
  Gradle project, guarded by `ANDROID` rather than replacing glibc paths.
- Put the tooling for the server under `scripts/` and the Android app under
  `android/`.
