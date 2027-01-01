#!/usr/bin/env bash
# Builds the UC2 Android APK from a disc image:
#   scripts/build-apk.sh ISO [OUTDIR]
# Needs an arm64 runtime build (UC2_ANDROID_RT_BUILD, default
# /tmp/opencode/uc2-android-build) with libuc2rt.so, and the Android SDK/NDK.
set -euo pipefail

[ $# -ge 1 ] || { echo "usage: $0 ISO [OUTDIR]" >&2; exit 2; }
build_type="${UC2_BUILD_TYPE:-debug}"
case "$build_type" in
  debug) ;;
  release)
    for key in UC2_KEYSTORE UC2_KEYSTORE_PASS UC2_KEY_ALIAS UC2_KEY_PASS; do
      [[ -n "${!key:-}" ]] || { echo "Release signing requires $key" >&2; exit 2; }
    done
    ;;
  *) echo "Expected UC2_BUILD_TYPE=debug or release" >&2; exit 2 ;;
esac
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
iso="$(realpath -- "$1")"
[ -e "$iso" ] || { echo "$0: no such disc image: $1" >&2; exit 2; }
out="${2:-$root/build/android/$(basename "${iso%.*}")}"
mkdir -p -- "$out"
out="$(cd -- "$out" && pwd)"
abi="${UC2_ANDROID_ABI:-arm64-v8a}"
case "$abi" in
  arm64-v8a) cctriple="aarch64-linux-android30-clang"; prefix_default="$HOME/android-prefix/arm64"; rt_default="/tmp/opencode/uc2-android-build" ;;
  x86_64)    cctriple="x86_64-linux-android30-clang";  prefix_default="$HOME/android-prefix/x86_64"; rt_default="/tmp/opencode/uc2-android-build-x86_64" ;;
  *) echo "$0: unsupported UC2_ANDROID_ABI=$abi" >&2; exit 2 ;;
esac
export UC2_ANDROID_ABI="$abi"
rt="${UC2_ANDROID_RT_BUILD:-$rt_default}"
sdk="${ANDROID_HOME:-$HOME/android-sdk}"
ndk="${ANDROID_NDK_HOME:-$(ls -d "$sdk"/ndk/* | sort -V | tail -1)}"
cc="$ndk/toolchains/llvm/prebuilt/linux-x86_64/bin/$cctriple"
strip="$ndk/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip"
jobs="$(nproc)"

# Refresh both native libraries when the configured build is available.
if [[ -f "$rt/CMakeCache.txt" ]]; then
  cmake --build "$rt" --target main --parallel "$jobs"
fi
[ -f "$rt/libuc2rt.so" ] || { echo "$0: missing $rt/libuc2rt.so" >&2; exit 2; }

nm="$ndk/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-nm"
symbols="$("$nm" -D --defined-only "$rt/libuc2rt.so")"
for method in controls stats; do
  if [[ "$symbols" != *"Java_com_uc2android_GameActivity_$method"* ]]; then
    echo "Rebuild the Android runtime: missing GameActivity.$method in $rt/libuc2rt.so" >&2
    exit 2
  fi
done

# 1. Lift the disc.
cargo build --release -p xrecomp --manifest-path "$root/Cargo.toml" >/dev/null
xrecomp="$root/target/release/xrecomp"
rm -rf -- "$out/gen" "$out/obj"
hints="${UC2_HINTS:-$root/hints.txt}"
hint_args=()
[[ -f "$hints" ]] && hint_args=(--hints "$hints")
"$xrecomp" lift "$iso" -o "$out/gen" --check-ret "${hint_args[@]}"

# 2. Compile the lifted C for arm64. -mno-red-zone is x86-only.
mapfile -t flags < "$out/gen/cflags.txt"
if [ "$abi" = "arm64-v8a" ]; then
  mapfile -t aflags < <(printf '%s\n' "${flags[@]}" | grep -v -- '-mno-red-zone')
else
  mapfile -t aflags < <(printf '%s\n' "${flags[@]}")
  aflags+=(-DUC2_PORTABLE_FP)
fi
for i in "${!aflags[@]}"; do [[ "${aflags[$i]}" == -O* ]] && aflags[$i]="-O2"; done
mkdir -p -- "$out/obj"
export UC2_CC_FLAGS
UC2_CC_FLAGS="$(printf '%s\n' "${aflags[@]}" "-I$root/runtime/include")"
export UC2_OBJ_DIR="$out/obj"
export UC2_CC="$cc"
find "$out/gen" -maxdepth 1 \( -name 'shard_*.c' -o -name 'functions.c' \) -print0 | sort -z |
  xargs -0 -n1 -P"$jobs" bash -c '
    mapfile -t f <<< "$UC2_CC_FLAGS"
    "$UC2_CC" "${f[@]}" -c "$1" -o "$UC2_OBJ_DIR/$(basename "$1" .c).o"
  ' _
shopt -s nullglob
objs=("$out/obj"/*.o)
[ "${#objs[@]}" -gt 0 ] || { echo "$0: no objects were compiled" >&2; exit 1; }
"$cc" "${aflags[@]}" -shared -Wl,--no-undefined "${objs[@]}" \
  "$rt/libuc2rt.so" -lm -Wl,-rpath,'$ORIGIN' -o "$out/libuc2_game.so"
"$strip" --strip-unneeded "$out/libuc2_game.so"

# 3. Package: runtime, SDL3, game, main.
libs="$root/android/app/src/main/jniLibs/$abi"
mkdir -p "$libs"
cp -f "$out/libuc2_game.so" "$libs/libuc2_game.so"
cp -f "$rt/libuc2rt.so" "$libs/libuc2rt.so"
"$strip" --strip-unneeded "$libs/libuc2rt.so"
prefix="${UC2_ANDROID_PREFIX:-$prefix_default}"
cp -f "$prefix/lib/libSDL3.so" "$libs/libSDL3.so"
"$strip" --strip-unneeded "$libs/libSDL3.so"
cp -f "$rt/libmain.so" "$libs/libmain.so"
"$strip" --strip-unneeded "$libs/libmain.so"

gradle="${GRADLE:-$HOME/tools/gradle-8.7/bin/gradle}"
"$gradle" -p "$root/android" "assemble${build_type^}" --no-daemon -q
apk="$root/android/app/build/outputs/apk/$build_type/app-$build_type.apk"
cp -f "$apk" "$out/uc2-android.apk"
echo "built $out/uc2-android.apk"
