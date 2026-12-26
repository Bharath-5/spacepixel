#!/bin/sh
# Runs the Windows build on Linux: tools/wine.sh wined3d|dxvk PROGRAM.exe [options]
# wined3d is Wine's own Direct3D; dxvk needs DXVK=/folder/with/x64, and VKD3D=/folder/with/x64 (vkd3d-proton) for Direct3D 12. WINE picks the Wine program.
set -e
here=$(cd "$(dirname "$0")/.." && pwd); mode=$1; exe=$(realpath "$2"); shift 2
: "${WINE:=$here/build-cross/wine/usr/bin/wine}" "${DXVK:=$here/build-cross/dxvk}" "${VKD3D:=$here/build-cross/vkd3d}" "${WINEPREFIX:=$here/build-cross/wineprefix}"
[ -x "$WINE" ] || WINE=wine
export WINEPREFIX VKD3D_DEBUG="${VKD3D_DEBUG:-none}" VKD3D_SHADER_CACHE_PATH="${VKD3D_SHADER_CACHE_PATH:-0}" WINEDEBUG="${WINEDEBUG:--all}" DXVK_LOG_LEVEL="${DXVK_LOG_LEVEL:-none}" WINEDLLOVERRIDES="mscoree,mshtml=;winemenubuilder.exe=d"
if [ "$mode" = dxvk ]; then
    # A folder of its own, so that DXVK's DLLs are found first without changing the Wine prefix.
    dir=$(dirname "$exe")/dxvk-run; mkdir -p "$dir"; for f in "$DXVK/x64/d3d11.dll" "$DXVK/x64/dxgi.dll" "$VKD3D/x64/d3d12.dll" "$VKD3D/x64/d3d12core.dll" "$exe"; do
        [ -f "$f" ] || continue
        to=$dir/$(basename "$f"); cmp -s "$f" "$to" || { cp "$f" "$to.$$" && mv -f "$to.$$" "$to"; }   # replaced in one step: another run may be using it
    done
    exe=$dir/$(basename "$exe"); WINEDLLOVERRIDES="$WINEDLLOVERRIDES;d3d11,dxgi=n;d3d12,d3d12core=n,b"
elif [ "$mode" != wined3d ]; then echo "usage: $0 wined3d|dxvk PROGRAM.exe [options]" >&2; exit 2; fi
exec "$WINE" "$exe" "$@"
