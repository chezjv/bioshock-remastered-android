#!/bin/sh
# Device test loop over adb (configure AC_SERIAL in work/local.env or environment; see tools/env.sh).
#   tools/device.sh install                        install latest APK from out/
#   tools/device.sh run ['K=V;..'] ['opt = v;..']  clear logcat, launch the game (autostart)
#   tools/device.sh shot [name]                    screenshot -> work/<name>.png
#   tools/device.sh log [n]                        last n BioShockInfiniteRecomp/DXVK logcat lines (default 80)
#   tools/device.sh sh '<cmd>'                     adb shell
#   tools/device.sh stop                           force-stop the app
cd "$(dirname "$0")/.."
. ./tools/env.sh
PKG=ch.plum.bioshockremastered
ADB="adb${AC_SERIAL:+ -s $AC_SERIAL}"
case "$1" in
  install)
    APK=$(ls -t out/BioShockInfinite-Android-*.apk | head -1)
    [ -n "$APK" ] || { echo "no APK in out/"; exit 1; }
    $ADB install -r -g "$APK" ;;
  run)
    shift
    ENVX=""; [ -n "$1" ] && ENVX="--es env '$1'"
    [ -n "$2" ] && ENVX="$ENVX --es dxvk_conf '$2'"
    $ADB shell "am force-stop $PKG; logcat -c; input keyevent KEYCODE_WAKEUP; am start -n $PKG/.MainActivity --ez autostart true --ez unlock true $ENVX | tail -1" ;;
  shot)
    N=${2:-dev-shot}
    mkdir -p work
    $ADB exec-out screencap -p > "work/$N.png" && ls -la "work/$N.png" ;;
  log) $ADB shell "logcat -d -s BioShockInfiniteRecomp:V DXVK:V | tail -n ${2:-80}" ;;
  sh) $ADB shell "$2" ;;
  stop) $ADB shell "am force-stop $PKG" ;;
  *) sed -n 2,9p "$0" ;;
esac
