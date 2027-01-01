# Unreal Championship 2 — Android

Native Android port of **Unreal Championship 2: The Liandri Conflict** (Xbox, 2005),
using static recompilation. The original x86 game code is translated into C, compiled
into an arm64 library, and run by a small runtime with SDL3 and Vulkan.

This repository contains **no game code, art, sound, maps, or other game data**.
You need your own copy of the Xbox disc image.

## Requirements

- Android 11 or newer, arm64 device
- Vulkan 1.3
- An Xbox-compatible controller (Bluetooth or USB) or the optional touch controller
- Your own Unreal Championship 2 Xbox ISO (USA/Europe release, XBE SHA-1
  `1f6e3417b6a912b5d3503593fd54d9b7a92c4bd0`)

## Install and play

1. Copy the Xbox `.iso` to your device.
2. Install the APK from [Releases](../../releases/latest).
3. Open **Unreal Championship 2**, grant all-files access, choose the folder
   containing the `.iso` on internal storage or an SD card, then press **Play**.
   If the launcher finds multiple images, select the UC2 disc from the list.
   It checks the selected folder and two levels of subfolders.

Saves and runtime files are kept in `uc2-data` inside the folder you selected.
The Android runtime checks the SHA-1 of `default.xbe` against the supported
revision before loading game code. This does not verify every file on the disc.
The first launch takes a little longer while caches are created.

## If the game does not start

- If Play is disabled, reconnect the storage, confirm all-files access and
  choose the folder again. Cloud folders are unsupported.
- **Play in safe mode** requests 1×, bilinear filtering and 30 FPS. It disables
  anti-aliasing, bloom, SSAO, dynamic resolution, overlap, texture packs and
  shader caching without changing your saved profile.
- After a crash, reopen the launcher and choose **Export diagnostics**.
  Android may also supply an exit reason. Include your phone model and the last
  screen you saw when reporting an issue. Review local paths before sharing.
  The export includes the launcher log, current runtime log and one previous
  runtime log when available.

## Report a bug

Select **Report a bug** from the launcher or the game error dialog. Add what
happened and how to reproduce it. The editable draft includes device and graphics
details, the last recorded status and a summary of recognized runtime events.
Raw logs stay on the device. **Open GitHub** sends the draft in a URL that may
be saved in browser history. Review it before opening GitHub and submitting
a public issue. You can also [file a report manually](https://github.com/soltros/uc2-android/issues/new?template=android_bug.md).

## Controls

Use an Xbox-compatible controller: left stick moves, triggers fire, face buttons
use abilities and weapons, Start pauses. Enable **On-screen controller** in
**Graphics and controls** for multitouch sticks and Xbox buttons. Physical
controllers have dead zone, invert-look and A/B swap options.

## Graphics and controls

Pick Performance, Balanced, Quality or Ultra, then adjust individual options.
Changes apply when starting a new game process. Settings are saved per device model.
The initial Custom profile keeps the previous Android graphics defaults.

| Profile | Scale | Filter | AA | AF | Bloom | Ambient occlusion |
| --- | --- | --- | --- | --- | --- | --- |
| Performance | 1× | Bilinear | Off | 2× | Off | Off |
| Balanced | 1.5× | FSR 1 at 80% | FXAA | 4× | Low | Off |
| Quality | 2× | FSR 1 | SMAA | 8× | Normal | Half |
| Ultra | 3× | FSR 1 | SMAA | 16× | Normal | Full |

- **Internal resolution** scales the original render targets. A 640×480 target
  becomes 960×720 at 1.5× or 1280×960 at 2×. Match display rounds the shorter
  screen edge to the nearest multiple of 480, capped at 4×.
- **Aspect ratio** defaults to auto. Choose 4:3, 3:2, 16:10, 16:9, 18:9,
  19.5:9, 20:9, 21:9 or 32:9. Widescreen adjusts the game view. Fullscreen
  movies retain their original shape. Stretch fills the entire screen.
  Integer scaling uses whole pixel multiples when possible and bypasses post-processing.
- **FSR output** limits intermediate resolution before the final display blit.
  A smaller percentage trades detail for lower GPU cost.
- **Dynamic resolution** adjusts in 0.25× steps between 1× and the selected
  maximum when Vulkan timestamps are available. It needs a maximum above 1×.
  Battery saver requests 30 FPS, dynamic resolution and disables bloom and SSAO.
  Thermal protection caps at 30 FPS at severe heat and lowers dynamic scale to 1×.
  Refresh alignment uses a whole divisor of the current display refresh rate.
- **Overlap CPU recording** is experimental and off by default. It requires
  push descriptors, reserves a second pair of buffers, and still waits for
  guest visibility results and previous GPU work before submitting.
- The optional overlay reports successful presents, average frame interval,
  sampled GPU time, render scale and dropped acquisitions. Export diagnostics
  saves device information and up to 512 KiB per log to a location you choose.
  Logs can include local paths. Review them before sharing.
- Place DDS replacements in `uc2-data/override/textures`. On devices without
  BC support, compressed replacements decode to BGRA on the worker thread
  with a 128 MiB decoded limit per replacement. Clear shader cache removes
  compiled shaders and pipeline history from the app cache.

## Building

You need Linux, a JDK, Android SDK with NDK r27+, CMake, Ninja, Gradle 8.7,
and Rust with the `aarch64-linux-android` target. Build SDL3 (3.4.22 for the bundled Java bindings), shaderc and the
runtime for `arm64-v8a`, then run:

```bash
scripts/build-apk.sh /path/to/your/game.iso
```

Set `UC2_ANDROID_RT_BUILD` to the configured Android CMake build directory.
The script rebuilds the native targets when CMakeCache.txt exists and checks
the JNI symbols before lifting the ISO. The default APK path is
`build/android/<disc-name>/uc2-android.apk`.

Set `UC2_ANDROID_PREFIX` to the dependency prefix containing `lib/libSDL3.so`.
The script refreshes SDL on every build. Debug is the default. For a release,
set `UC2_BUILD_TYPE=release` and supply `UC2_KEYSTORE` (absolute path),
`UC2_KEYSTORE_PASS`, `UC2_KEY_ALIAS` and `UC2_KEY_PASS` in the environment.
Use the same signing key as the installed APK to allow upgrades.

Run the launcher storage regression tests from the repository root with a JDK:

```bash
classes=$(mktemp -d)
javac -d "$classes" android/app/src/main/java/com/uc2android/DiscFiles.java android/app/src/main/java/com/uc2android/BugReport.java android/tests/*.java
java -ea -cp "$classes" com.uc2android.DiscFilesTest
java -ea -cp "$classes" com.uc2android.BugReportTest
```

Optional CMake switches for the Android runtime:

- `-DUC2_THIN_LTO=ON` enables ThinLTO in Release and RelWithDebInfo.
- `-DUC2_TRAIN=ON` collects an instrumentation profile when the activity pauses.
  For a debug APK, retrieve the profile from the app's files directory with
  `adb exec-out run-as com.uc2android cat files/<profile>.profraw > session.profraw`.
  Merge with the matching NDK's `llvm-profdata merge -o uc2.profdata session.profraw`.
  Reconfigure with `-DUC2_TRAIN=OFF -DUC2_PROFILE=/absolute/path/uc2.profdata`.
- Run the portable policy tests with
  `c++ -std=c++20 -Iruntime/src runtime/tests/android_graphics.cpp -o /tmp/uc2-test && /tmp/uc2-test`.

The runtime is lifted from the ISO with `xrecomp`, the
generated C is compiled with the NDK, and Gradle packages the APK.

## Credits and license

Based on the [uc2-linux](https://github.com/linuxopt/uc2-linux) static
recompilation project. Widescreen hooks are from
[uc2-recomp](https://github.com/ClydeyEXE/uc2-recomp) under the MIT license.
Bundled third-party libraries and their licenses are listed in
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

The project is licensed under the **GNU General Public License v3.0**; see
[LICENSE](LICENSE). The app icon is an original geometric design released under
CC0 1.0.
