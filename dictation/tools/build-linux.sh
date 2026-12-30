#!/bin/bash
# build-linux.sh OUT_FILE: the app for Linux (x64, AVX2), smaller than what `blood build --release` makes and as fast.
# Needs clang 19 and lld 19, and what tools/setup-linux.sh installs.
set -eo pipefail
out=$(realpath -m "$1"); cd "$(dirname "$0")/../.."; mkdir -p "$(dirname "$out")"
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
BLOOD_CPU=x86-64-v3 blood build dictation.app.main --emit ir -o "$D/ll" --release | tail -1
python3 dictation/tools/lean.py "$D/ll"
flags=$(sed -n 's/^cflags: //p' "$D/ll/MANIFEST.txt")
ls "$D"/ll/*.ll | xargs -P4 -I{} sh -c "clang-19 -c $flags"' "$1" -o "$1.o"' _ {}
n=0; native=
while IFS= read -r l; do
  case "$l" in
    "native-cflags: "*) native=${l#native-cflags: } ;;
    "native-src: "*) l=${l#native-src: }; n=$((n+1)); clang-19 -c $native -ffunction-sections -fdata-sections "$D/ll/${l%% *}" -o "$D/ll/native-$n.o" ;;
  esac
done < "$D/ll/MANIFEST.txt"
clang-19 -fuse-ld=lld-19 -pie -Wl,--gc-sections,--icf=all,-O2,--build-id=none,-z,pack-relative-relocs,-z,relro,-z,now,-s "$D"/ll/*.o -o "$out" \
  -L/usr/local/lib -lwgpu_native -lX11 -lXi -lXtst -lXext -lfreetype -lharfbuzz -lfontconfig -lwayland-client -lxkbcommon -lxcb -lxcb-randr -lm -lpthread -ldl
ls -l "$out"
