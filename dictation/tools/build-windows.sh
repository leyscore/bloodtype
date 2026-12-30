#!/bin/bash
# build-windows.sh FOLDER : bloodtype.exe and bloodtype.com for Windows (x64, AVX2), made under Linux.
# Needs: apt install clang-18 lld-18 gcc-mingw-w64-x86-64.
set -e
OUT=$(realpath -m "$1"); cd "$(dirname "$0")/../.."; mkdir -p "$OUT"
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
BLOOD_CPU=x86-64-v3 blood build dictation.app.main --target x86_64-pc-windows-msvc --emit ir -o "$D/ll" --release | tail -1
python3 dictation/tools/lean.py "$D/ll"
C="clang-18 -c --target=x86_64-w64-windows-gnu"
ls "$D"/ll/*.ll | xargs -P4 -I{} $C -O3 -march=x86-64-v3 -ffp-contract=off -Wno-override-module -ffunction-sections -fdata-sections {} -o {}.o
W="$C -O2 -std=c23 -DWIN32_LEAN_AND_MEAN -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0A00 -Wall -Wextra"
$W dictation/reach/win.c -o "$D/reach.o"
$W dictation/sound/win.c -o "$D/sound.o"
U="$C -O2 -std=c23 -DWIN32_LEAN_AND_MEAN -DNOMINMAX -DUNICODE -D_UNICODE -DCOBJMACROS -w -Ipkg/ui/win -Ipkg/ui/mac -Ipkg/ui/desktop"
$U -include tools/windows/mingw.h pkg/ui/win/d3d12_win.c -o "$D/d3d12.o"
for f in linux/wayland_stubs win/text_win win/shell_win win/uia_win desktop/win/desktop_win; do $U pkg/ui/$f.c -o "$D/$(basename $f).o"; done
$C -O2 tools/windows/stub.c -o "$D/stub.o"
ls "$D"/ll/*.o "$D"/*.o > "$D/objs"
echo '1 ICON "dictation/logo/bloodtype.ico"' > "$D/icon.rc"; x86_64-w64-mingw32-windres "$D/icon.rc" "$D/icon.o"
L="clang-18 --target=x86_64-w64-mingw32 -fuse-ld=lld -Wl,--gc-sections -Wl,--icf=all -Wl,-s"
# lld, never GNU ld: that one misplaces the variables of a thread when Windows moves the program.
$L -static "@$D/objs" "$D/icon.o" -o "$OUT/bloodtype.exe" -Wl,--stack,8388608 -Wl,--subsystem,windows \
  -lntdll -ladvapi32 -lsynchronization -lbcrypt -lws2_32 -lucrt -luser32 -lshell32 -lgdi32 -lversion -lwinmm \
  -ld3d12 -ldxgi -ldwrite -ldcomp -ldwmapi -limm32 -lole32 -loleaut32 -ldxguid -luuid -lwindowscodecs -lshlwapi
$C -Os dictation/tools/com.c -o "$D/com.obj"
$L -nostdlib -Wl,--subsystem,console -Wl,-e,start "$D/com.obj" -o "$OUT/bloodtype.com" -lkernel32
ls -la "$OUT"
