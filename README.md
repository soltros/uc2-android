# Unreal Championship 2 — Android

Native Android port of **Unreal Championship 2: The Liandri Conflict** (Xbox, 2005),
using static recompilation. The original x86 game code is translated into C, compiled
into an arm64 library, and run by a small runtime with SDL3 and Vulkan.

This repository contains **no game code, art, sound, maps, or other game data**.
You need your own copy of the Xbox disc image.

## Requirements

- Android 11 or newer, arm64 device
- Vulkan 1.3
- An Xbox-compatible controller (Bluetooth or USB)
- Your own Unreal Championship 2 Xbox ISO (USA/Europe release, XBE SHA-1
  `1f6e3417b6a912b5d3503593fd54d9b7a92c4bd0`)

## Install and play

1. Copy the Xbox `.iso` to your device.
2. Install the APK from [Releases](../../releases/latest).
3. Open **Unreal Championship 2**, grant all-files access, choose the folder
   containing the `.iso`, then press **Play**.

Saves and runtime files are kept in `uc2-data` next to the folder you selected.
The first launch takes a little longer while caches are created.

## Controls

Use an Xbox-compatible controller: left stick moves, triggers fire, face buttons
use abilities and weapons, Start pauses. Touch controls are not implemented.

## Building

You need Linux, a JDK, Android SDK with NDK r27+, CMake, Ninja, Gradle 8.7,
and Rust with the `aarch64-linux-android` target. Build SDL3, shaderc and the
runtime for `arm64-v8a`, then run:

```bash
scripts/build-apk.sh /path/to/your/game.iso
```

The APK is written to the output directory, or to `uc2-android.apk` in the
current directory. The runtime is lifted from the ISO with `xrecomp`, the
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
