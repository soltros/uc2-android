# Third-party notices

This project is licensed under GPL-3.0 (see `LICENSE`). It includes or links the
following third-party components:

## uc2-recomp

The widescreen (Hor+) and boot-wait hooks in `runtime/src/hle/widescreen.cpp`
were ported from [uc2-recomp](https://github.com/ClydeyEXE/uc2-recomp) under the
MIT license:

```text
MIT License

Copyright (c) 2026 ClydeyEXE

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## SDL 3

The Android APK bundles SDL 3.4.22 (https://www.libsdl.org/), Copyright (c) 1997-2026
Sam Lantinga and SDL contributors, under the zlib license.

## shaderc

Shader compilation links against shaderc (https://github.com/google/shaderc),
Copyright 2015 Google Inc., under the Apache License 2.0 with LLVM exceptions.

## tomlplusplus

Configuration parsing uses toml++ (https://github.com/marzer/tomlplusplus),
Copyright (c) Mark Gillard, under the MIT license.

## AMD FidelityFX Super Resolution 1.0

Post-processing headers and shaders are derived from AMD FidelityFX FSR 1.0
(https://github.com/GPUOpen-Effects/FidelityFX-FSR), Copyright (c) 2021 Advanced
Micro Devices, Inc., under the MIT license.

## Rust crates

`xrecomp`, `xdvdfs`, `xbe`, and `uc2fs-ffi` are part of this repository. Their
third-party dependencies listed in `Cargo.lock` are used under their respective
licenses (predominantly MIT and Apache-2.0), including `iced-x86`, `clap`,
`serde`, `toml`, `sha1`, and `thiserror`.

## Testing

Catch2 (BSL-1.0) is used only for tests and is not included in the APK.

## App icon

The app icon is an original geometric design created for this project and
released under CC0 1.0 Universal (`android/icon.svg`).
