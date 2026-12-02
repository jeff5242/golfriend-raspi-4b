#!/bin/sh
# 用指定板子的設定執行 idf.py。每塊板子有自己的 sdkconfig 與 build 目錄，互不影響。
#
#   tools/idf_board.sh guition build
#   tools/idf_board.sh ws4b -p /dev/cu.usbmodemXXXX build flash
#
# guition：sdkconfig ＋ build/（和直接執行 idf.py 相同）。
# ws4b   ：sdkconfig.ws4b ＋ build_ws4b/，預設值是 sdkconfig.defaults 再疊 sdkconfig.defaults.ws4b。
# sdkconfig.local（不進 git）存在時最後疊上去：放 WiFi、裝置代碼這類只留在本機的設定。
# 預設值只在該板子的 sdkconfig 還不存在時套用；之後用 menuconfig 改。
set -eu
cd "$(dirname "$0")/.."

board="${1:-}"
[ $# -gt 0 ] && shift
case "$board" in
    guition) exec idf.py "$@" ;;
    ws4b) ;;
    *) echo "usage: $0 guition|ws4b <idf.py arguments>" >&2; exit 2 ;;
esac

defaults="sdkconfig.defaults;sdkconfig.defaults.$board"
[ -f sdkconfig.local ] && defaults="$defaults;sdkconfig.local"
exec idf.py -B "build_$board" -D "SDKCONFIG=sdkconfig.$board" -D "SDKCONFIG_DEFAULTS=$defaults" "$@"
