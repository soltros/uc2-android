#!/usr/bin/env bash
# Boots a headless Android emulator, installs and runs the UC2 APK, and saves logs.
#   scripts/vm-test.sh APK [ISO]
# Env: UC2_VM_ABI (default x86_64), UC2_VM_RUN_SECONDS (default 60),
#      UC2_VM_AVD (default uc2test-$ABI), UC2_VM_LOG_ROOT (default ./vm)
set -euo pipefail

[ $# -ge 1 ] || { echo "usage: $0 APK [ISO]" >&2; exit 2; }
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
apk="$(realpath -- "$1")"
iso="${2:-$PWD/UC2.iso}"
iso="$(realpath -- "$iso")"
sdk="${ANDROID_HOME:-$HOME/android-sdk}"
export ANDROID_HOME="$sdk" ANDROID_SDK_ROOT="$sdk"
export JAVA_HOME="${JAVA_HOME:-/usr/lib/jvm/java-21-openjdk-amd64}"
adb="$sdk/platform-tools/adb"
emu="$sdk/emulator/emulator"
export PATH="$sdk/platform-tools:$sdk/emulator:$sdk/cmdline-tools/latest/bin:$PATH"

abi="${UC2_VM_ABI:-x86_64}"
case "$abi" in
  arm64-v8a) image="${UC2_VM_IMAGE:-system-images;android-36;google_apis;arm64-v8a}" ;;
  x86_64)    image="${UC2_VM_IMAGE:-system-images;android-36;google_apis;x86_64}" ;;
  *) echo "unsupported UC2_VM_ABI=$abi" >&2; exit 2 ;;
esac
avd="${UC2_VM_AVD:-uc2test-a11plus-$abi}"
serial="${UC2_VM_SERIAL:-emulator-5554}"
run_seconds="${UC2_VM_RUN_SECONDS:-60}"
log_root="${UC2_VM_LOG_ROOT:-$PWD/vm}"
stamp="$(date +%Y%m%d-%H%M%S)"
out="$log_root/${stamp}-${abi}"
mkdir -p "$out"

# 1. Create the AVD once, profiled after the Samsung Galaxy Tab A11+
# (1920x1200 90Hz, 206ppi, 6GB RAM, Android 16 / Dimensity 7300).
if [ ! -d "$HOME/.android/avd/$avd.avd" ]; then
  echo "== creating AVD $avd (Galaxy Tab A11+ profile) =="
  echo no | avdmanager create avd -n "$avd" -k "$image" --force > "$out/avd-create.log" 2>&1
  cfg="$HOME/.android/avd/$avd.avd/config.ini"
  python3 - "$cfg" <<'EOF'
import sys
p = sys.argv[1]
want = {
    'hw.keyboard': 'yes',
    'hw.gpu.enabled': 'yes',
    'hw.gpu.mode': 'swiftshader_indirect',
    'hw.ramSize': '6144',
    'hw.cpu.ncore': '6',
    'disk.dataPartition.size': '128G',
    'hw.lcd.width': '1920',
    'hw.lcd.height': '1200',
    'hw.lcd.density': '213',
    'hw.initialOrientation': 'landscape',
    'hw.camera.back': 'none',
    'hw.camera.front': 'none',
}
lines = []
seen = set()
try:
    lines = open(p).read().splitlines()
except FileNotFoundError:
    pass
for l in lines:
    if '=' in l and not l.startswith('#'):
        k = l.split('=', 1)[0].strip()
        if k in want:
            l = f'{k}={want[k]}'
            seen.add(k)
    lines.append(l) if False else None
# rebuild preserving order
outl = []
for l in lines:
    outl.append(l)
for k, v in want.items():
    if k not in seen:
        outl.append(f'{k}={v}')
open(p, 'w').write('\n'.join(outl) + '\n')
EOF
fi

# 2. Start the emulator if it is not already running.
if ! $adb devices | grep -q "^$serial[[:space:]]*device"; then
  echo "== starting emulator $avd =="
  nohup "$emu" -avd "$avd" -port 5554 -no-window -no-audio -no-boot-anim \
    -gpu swiftshader_indirect -no-snapshot -camera-back none -camera-front none \
    > "$out/emulator.log" 2>&1 &
  echo $! > "$out/emulator.pid"
  for i in $(seq 1 180); do
    boot="$($adb -s "$serial" shell getprop sys.boot_completed 2>/dev/null | tr -d '\r' || true)"
    [ "$boot" = "1" ] && break
    sleep 2
  done
  boot="$($adb -s "$serial" shell getprop sys.boot_completed 2>/dev/null | tr -d '\r' || true)"
  if [ "$boot" != "1" ]; then
    echo "FAILED: emulator did not boot" >&2
    tail -30 "$out/emulator.log" >&2 || true
    exit 1
  fi
fi
$adb -s "$serial" root >/dev/null 2>&1 || true
sleep 1
$adb -s "$serial" wait-for-device
$adb -s "$serial" shell settings put global window_animation_scale 0 >/dev/null 2>&1 || true
$adb -s "$serial" shell settings put global transition_animation_scale 0 >/dev/null 2>&1 || true
$adb -s "$serial" shell settings put global animator_duration_scale 0 >/dev/null 2>&1 || true
$adb -s "$serial" shell svc power stayon true >/dev/null 2>&1 || true
$adb -s "$serial" shell input keyevent 82 >/dev/null 2>&1 || true

# 3. Put the ISO in shared storage once.
remote_iso="/storage/emulated/0/xbox-files/UC2.iso"
iso_size="$(stat -c %s "$iso")"
$adb -s "$serial" shell mkdir -p /storage/emulated/0/xbox-files >/dev/null 2>&1 || true
have="$($adb -s "$serial" shell "stat -c %s '$remote_iso' 2>/dev/null || echo 0" | tr -d '\r')"
if [ "$have" != "$iso_size" ]; then
  echo "== pushing ISO ($iso_size bytes) =="
  $adb -s "$serial" push "$iso" "$remote_iso"
fi

# 4. Install the APK.
echo "== installing APK =="
$adb -s "$serial" uninstall com.uc2android >/dev/null 2>&1 || true
$adb -s "$serial" install -r -g "$apk" > "$out/install.log" 2>&1 || {
  cat "$out/install.log" >&2; exit 1;
}
$adb -s "$serial" shell appops set com.uc2android MANAGE_EXTERNAL_STORAGE allow >/dev/null 2>&1 || true
$adb -s "$serial" shell pm grant com.uc2android android.permission.READ_EXTERNAL_STORAGE >/dev/null 2>&1 || true
$adb -s "$serial" shell pm grant com.uc2android android.permission.WRITE_EXTERNAL_STORAGE >/dev/null 2>&1 || true

# 5. Run the game activity, capture progress/logs.
$adb -s "$serial" logcat -c >/dev/null 2>&1 || true
$adb -s "$serial" shell "rm -f /storage/emulated/0/xbox-files/uc2-data/uc2.log /storage/emulated/0/xbox-files/uc2-data/launch.log; mkdir -p /storage/emulated/0/xbox-files/uc2-data/build" >/dev/null 2>&1 || true
if [ "${UC2_VM_FRESH_SAVES:-0}" = "1" ]; then
  $adb -s "$serial" shell "rm -rf /storage/emulated/0/xbox-files/uc2-data/saves" >/dev/null 2>&1 || true
fi
$adb -s "$serial" shell am force-stop com.uc2android >/dev/null 2>&1 || true
pull_file() {
  local remote="$1" host="$2" tmp="$2.tmp"
  if $adb -s "$serial" shell "cat '$remote'" > "$tmp" 2>/dev/null && [ -s "$tmp" ]; then
    mv "$tmp" "$host"
  else
    rm -f "$tmp"
  fi
}
remote_data="/storage/emulated/0/xbox-files/uc2-data"
echo "== launching game =="
$adb -s "$serial" shell am start -n com.uc2android/.GameActivity \
  --es iso "$remote_iso" --es data_dir "$remote_data" > "$out/am-start.log" 2>&1 || true
cat "$out/am-start.log"
# Optional scripted run from the title screen into a Capture the Flag match.
if [ "${UC2_VM_AUTOPLAY:-0}" = "1" ]; then
  (
    key() { echo "$(date +%T) key dur=$1 code=$2" >> "$out/keys.log"; $adb -s "$serial" shell input keyevent --duration "$1" "$2" >> "$out/keys.log" 2>&1 || true; }
    sleep 20; key 1200 111          # title: Start
    sleep 4; key 500 9               # main menu: down to Instant Action
    sleep 2; key 1000 62             # A: enter Instant Action
    sleep 6; key 1000 62             # profile prompt: Yes
    sleep 6; key 1000 62             # confirm default profile name "Player"
    sleep 6; key 1000 62             # select Capture the Flag
    sleep 5
    for _ in 1 2 3 4 5 6; do key 350 9; sleep 0.4; done
    sleep 2; key 1000 62             # open map list
    sleep 8; key 1000 62             # select first map
    sleep 8; key 1200 111            # character select: Start = join
    sleep 6; key 1200 111            # Begin Match? prompt
    sleep 5; key 1000 62             # Yes: begin match
    sleep 20                         # map load to the READY screen
    echo "$(date +%T) fire down/up" >> "$out/keys.log"
    $adb -s "$serial" shell input motionevent DOWN 960 600 >> "$out/keys.log" 2>&1 || true
    sleep 2
    $adb -s "$serial" shell input motionevent MOVE 960 600 >> "$out/keys.log" 2>&1 || true
    $adb -s "$serial" shell input motionevent UP 960 600 >> "$out/keys.log" 2>&1 || true
  ) &
fi
start_ts=$(date +%s)
last_report=-1
alive_at_end=0
while :; do
  now=$(date +%s); el=$((now - start_ts))
  alive="$($adb -s "$serial" shell pidof com.uc2android 2>/dev/null | tr -d '\r' || true)"
  sz="$($adb -s "$serial" shell "stat -c %s $remote_data/uc2.log 2>/dev/null || echo 0" | tr -d '\r')"
  if [ $((el / 10)) -gt "$last_report" ]; then
    last_report=$((el / 10))
    if [ "${sz:-0}" -gt 0 ] 2>/dev/null; then
      pull_file "$remote_data/uc2.log" "$out/uc2.log"
      cp -f "$out/uc2.log" "$out/uc2-${el}s.log" 2>/dev/null || true
    fi
    echo "[$el s] pid=${alive:-none} uc2.log=${sz:-0} bytes"
  fi
  if [ -z "$alive" ] && [ "$el" -ge 4 ]; then
    sleep 2
    alive2="$($adb -s "$serial" shell pidof com.uc2android 2>/dev/null | tr -d '\r' || true)"
    if [ -z "$alive2" ]; then break; fi
  fi
  [ "$el" -ge "$run_seconds" ] && { alive_at_end=1; break; }
  sleep 2
done

# 6. Collect logs and screenshot.
echo "== collecting logs =="
$adb -s "$serial" exec-out screencap -p > "$out/screen.png" 2>/dev/null || true
if [ -s "$out/screen.png" ] && command -v tesseract >/dev/null 2>&1; then
  tesseract "$out/screen.png" stdout > "$out/ocr.txt" 2>/dev/null || true
fi
$adb -s "$serial" logcat -d -v threadtime > "$out/logcat.txt" 2>/dev/null || true
pull_file "$remote_data/uc2.log" "$out/uc2.log"
pull_file "$remote_data/launch.log" "$out/launch.log"
pull_file "$remote_data/build/hints.txt" "$out/hints.txt"
if [ "$alive_at_end" = 1 ]; then
  $adb -s "$serial" shell am force-stop com.uc2android >/dev/null 2>&1 || true
fi

# 7. Summarize.
status="UNKNOWN"
if [ -f "$out/uc2.log" ]; then
  if grep -qE 'SIGSEGV|SIGBUS|SIGILL|SIGFPE|fatal:' "$out/uc2.log"; then status="CRASH";
  elif grep -q 'indirect miss' "$out/uc2.log"; then status="HINT_MISS";
  elif [ "$alive_at_end" = 1 ]; then status="RUNNING";
  fi
elif [ -f "$out/launch.log" ]; then
  status="LAUNCH_FAIL"
fi
{
  echo "status=$status"
  echo "abi=$abi"
  echo "alive_at_end=$alive_at_end"
  echo "logdir=$out"
  echo "--- am-start ---"
  cat "$out/am-start.log" 2>/dev/null || true
  echo "--- uc2.log tail ---"
  tail -25 "$out/uc2.log" 2>/dev/null || true
  echo "--- launch.log tail ---"
  tail -15 "$out/launch.log" 2>/dev/null || true
  if [ -f "$out/hints.txt" ]; then echo "--- hints ---"; cat "$out/hints.txt"; fi
} | tee "$out/summary.txt"
echo "STATUS=$status LOGDIR=$out"
