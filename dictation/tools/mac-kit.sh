#!/bin/bash
# mac-kit.sh OUT.tar.gz: what is made of the Mac app under Linux: all of Blood's part, compiled. The Mac then only compiles the
# few files that talk to its system, links and signs, in a minute and without Blood:
#   tar xzf OUT.tar.gz && OBJECTS=$PWD/bloodtype-kit/objects bloodtype-kit/dictation/tools/mac-app.sh OUT_DIR
# Needs clang 19.
set -eo pipefail
out=$(realpath -m "$1"); cd "$(dirname "$0")/../.."
[ -z "$(git status --porcelain -- dictation pkg)" ] || { echo "Commit first." >&2; exit 1; }
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
git archive HEAD | tar x -C "$D"; k="$D/kit/bloodtype-kit"; mkdir -p "$k/objects" "$k/tools" "$k/pkg"
# As mac-app.sh does.
sed -i 's/SDOT: bool = false/SDOT: bool = true/' "$D/dictation/ears/cpu.blood"
sed -i 's/ears\.card\.Cards\.No/ears.card.Metal, ears.card.Cards.Mac/' "$D/dictation/app/main.blood"
(cd "$D" && BLOOD_CPU=apple-m1 blood build dictation.app.main --target aarch64-apple-darwin --emit ir -o "$D/ll" --release | tail -1)
python3 dictation/tools/lean.py "$D/ll"
flags=$(sed -n 's/^cflags: //p' "$D/ll/MANIFEST.txt")
ls "$D"/ll/*.ll | xargs -P4 -I{} sh -c "clang-19 -c $flags"' "$1" -o "$2/$(basename "$1" .ll).o"' _ {} "$k/objects"
cp -r "$D/ll/native" "$D/ll/MANIFEST.txt" "$k/objects/"
git archive HEAD dictation/tools dictation/logo dictation/app/sounds.NOTICE dictation/app/onest.LICENSE dictation/ears/LICENSE dictation/ears/NOTICE dictation/ears/THIRD-PARTY.md pkg/LICENSE-BLOOD tools/entitlements.plist | tar x -C "$k"
home=$(dirname "$(realpath "$(command -v blood)")"); [ -f "$home/THIRD-PARTY-NOTICES.md" ] || home=$HOME/.blood/default
cp "$home/THIRD-PARTY-NOTICES.md" "$k/objects/"
git rev-parse HEAD > "$k/objects/COMMIT"
tar -C "$D/kit" --owner=0 --group=0 -czf "$out" bloodtype-kit; ls -l "$out"; sha256sum "$out"
