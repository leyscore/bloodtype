#!/bin/bash
# release.sh OUT_FOLDER: what people download for Windows and Linux, and the source that goes with it, made under Linux.
# Needs what build-windows.sh, build-linux.sh and build-wgpu.sh need, plus patchelf and zip. The Mac's is made by mac-release.sh, on a Mac.
# The names never change from one version to the next, so that a page can point at them; SHA256SUMS says which file is which.
set -eo pipefail
cd "$(dirname "$0")/../.."; OUT=$(realpath -m "$1"); mkdir -p "$OUT"
[ -z "$(git status --porcelain -- dictation pkg)" ] || { echo "Commit first: the source given must be the one that was built." >&2; exit 1; }
commit=$(git rev-parse --short=12 HEAD); when=$(git log -1 --format=%ct)
version=$(sed -n 's/^version=//p' dictation/tools/mac-app.sh)
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
blood_home=$(dirname "$(realpath "$(command -v blood)")"); [ -f "$blood_home/LICENSE" ] || blood_home=$HOME/.blood/default

blood_version() { sed -n 's/.*toolchain: "\(.*\)".*/\1/p' workspace.blood; }
papers() { # FOLDER: the licence, and what comes from others
  cp dictation/ears/LICENSE "$1/LICENSE.txt"; cp dictation/ears/NOTICE "$1/NOTICE.txt"
  { cat dictation/ears/THIRD-PARTY.md dictation/app/sounds.NOTICE; printf '\n\nThe Onest typeface\n\n'; cat dictation/app/onest.LICENSE
    printf '\n\nBlood, and its interface toolkit\n\n'; cat "$blood_home/LICENSE" "$blood_home/THIRD-PARTY-NOTICES.md" "$blood_home/UNICODE-LICENSE.txt"
    [ -z "$2" ] || { printf '\n\nwgpu-native, in lib/\n\n'; cat "$2"; }; } > "$1/THIRD-PARTY.txt"
  cat > "$1/README.txt" <<T
Bloodtype $version ($commit)

$3

Bloodtype is free software, under the Apache License 2.0 (LICENSE.txt, NOTICE.txt).
Its source is bloodtype-source.tar.gz, offered in the same place as this download.
T
}

bash dictation/tools/build-windows.sh "$D/win" > /dev/null & windows=$!

w="$D/w/Bloodtype"; mkdir -p "$w"
wait $windows
cp "$D/win/bloodtype.exe" "$D/win/bloodtype.com" "$w/"
papers "$w" "" "Put this folder where it will stay, then open bloodtype.exe. It lives next to the clock.
Needs Windows 10 or 11, 64 bits, and a processor of 2013 or later (AVX2).
In a terminal, \"bloodtype transcribe FILE\" writes the words of a recording."
find "$D/w" -exec touch -d "@$when" {} +
rm -f "$OUT/bloodtype-windows-x64.zip"; (cd "$D/w" && zip -qrX9 "$OUT/bloodtype-windows-x64.zip" Bloodtype)

l="$D/l/bloodtype"; mkdir -p "$l/lib"
dictation/tools/build-linux.sh "$l/bloodtype" | tail -1
dictation/tools/build-wgpu.sh "$l/lib/libwgpu_native.so" 2>&1 | tail -1
cp dictation/logo/bloodtype.png "$l/"
# Its graphics library is beside it; the others come with every desktop.
patchelf --set-rpath '$ORIGIN/lib' "$l/bloodtype"
papers "$l" dictation/tools/licences/wgpu-native.txt "Put this folder where it will stay, then open bloodtype. Holding a key needs X11; Wayland is not supported yet.
Needs a system of 2024 or later (glibc 2.38: Ubuntu 24.04, Fedora 39, Debian 13), Vulkan, and a processor with AVX2.
In a terminal, \"./bloodtype transcribe FILE\" writes the words of a recording."
tar -C "$D/l" --sort=name --owner=0 --group=0 --numeric-owner --mtime="@$when" -c bloodtype | gzip -n9 > "$OUT/bloodtype-linux-x64.tar.gz"

s="$D/s/bloodtype-source"; mkdir -p "$s"
git archive HEAD dictation pkg tools/windows/mingw.h tools/windows/stub.c tools/entitlements.plist tools/setup-linux.sh | tar x -C "$s"
rm -rf "$s/dictation/try" "$s/dictation/tools/MAC.md"
# What was changed in Blood's toolkit is marked with the name of the app it was first changed for.
other=$(printf 'Kal%s' ka)
grep -rl "$other" "$s/pkg" | xargs -r sed -i "s/Added for $other: /Added: /; s/added for $other, /added, /; s/$other: /Changed: /"
if grep -rniI "$other" "$s"; then echo "The source names another app." >&2; exit 1; fi
cat > "$s/workspace.blood" <<T
/// Bloodtype, a dictation app.
/// \`pkg/\` is copied from Blood $(blood_version) and changed in places (MIT, see \`pkg/LICENSE-BLOOD\`); \`dictation/\` is the app.
Workspace {
    members: ["pkg/**", "dictation/**"]
    toolchain: "$(blood_version)"
}
T
cp dictation/ears/LICENSE dictation/ears/NOTICE "$s/"
cat > "$s/README.md" <<T
# Bloodtype $version ($commit)

The whole source of the app. Apache License 2.0; \`pkg/\` comes from Blood, under MIT.

- Linux: \`tools/setup-linux.sh\`, then \`BLOOD_CPU=x86-64-v3 blood build dictation.app.main --release -o bloodtype\`; smaller, with Clang 19 and lld: \`dictation/tools/build-linux.sh bloodtype\`
- Windows, from Linux: \`dictation/tools/build-windows.sh OUT\`
- Mac: \`dictation/tools/mac-app.sh OUT\`

How it is made: \`dictation/README.md\`.
T
# What is given must build.
(cd "$s" && BLOOD_CPU=x86-64-v3 blood build dictation.app.main --release -o "$D/again" | tail -1)
tar -C "$D/s" --sort=name --owner=0 --group=0 --numeric-owner --mtime="@$when" -c bloodtype-source | gzip -n9 > "$OUT/bloodtype-source.tar.gz"
cd "$OUT"; sha256sum bloodtype-*.* > SHA256SUMS; ls -l; cat SHA256SUMS
