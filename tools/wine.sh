#!/bin/sh
# Runs the Windows build on Linux: tools/wine.sh wined3d|dxvk PROGRAM.exe [options]
# wined3d is Wine's own Direct3D; dxvk needs DXVK=/folder/with/x64. WINE picks the Wine program.
set -e
here=$(cd "$(dirname "$0")/.." && pwd); mode=$1; exe=$(realpath "$2"); shift 2
: "${WINE:=$here/build-cross/wine/usr/bin/wine}" "${DXVK:=$here/build-cross/dxvk}" "${WINEPREFIX:=$here/build-cross/wineprefix}"
[ -x "$WINE" ] || WINE=wine
export WINEPREFIX WINEDEBUG="${WINEDEBUG:--all}" DXVK_LOG_LEVEL="${DXVK_LOG_LEVEL:-none}" WINEDLLOVERRIDES="mscoree,mshtml=;winemenubuilder.exe=d"
if [ "$mode" = dxvk ]; then
    # A folder of its own, so that DXVK's DLLs are found first without changing the Wine prefix.
    dir=$(dirname "$exe")/dxvk-run; mkdir -p "$dir"; for f in "$DXVK/x64/d3d11.dll" "$DXVK/x64/dxgi.dll" "$exe"; do
        to=$dir/$(basename "$f"); cmp -s "$f" "$to" || { cp "$f" "$to.$$" && mv -f "$to.$$" "$to"; }   # replaced in one step: another run may be using it
    done
    exe=$dir/$(basename "$exe"); WINEDLLOVERRIDES="$WINEDLLOVERRIDES;d3d11,dxgi=n"
elif [ "$mode" != wined3d ]; then echo "usage: $0 wined3d|dxvk PROGRAM.exe [options]" >&2; exit 2; fi
exec "$WINE" "$exe" "$@"
