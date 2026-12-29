#!/bin/sh
# Makes Bloodtype.app, on a Mac with an Apple processor: dictation/tools/mac-app.sh OUT_DIR
# Needs Blood 0.0.23 and Xcode's command line tools; with OBJECTS=, made by mac-kit.sh under Linux, the tools alone.
#
# Alone, it is signed on the spot only, without Apple. For a copy that others download:
#   SIGN="Developer ID Application: NAME (TEAM)" dictation/tools/mac-app.sh OUT_DIR
# The system ties what it allows (microphone, keys) to the signature. Signed on the spot, that is this very build, and it asks again
# after each one; signed with a certificate, it is the name app.bloodtype and the team, and an update keeps what was allowed.
# `codesign -d -r- Bloodtype.app` says which. So the name and the team never change once people have the app.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$1"
out=$(cd "$1" && pwd)
cd "$here/../.."
app="$out/Bloodtype.app"
version=0.1.2
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources"
if [ -n "${OBJECTS:-}" ]; then
  # What mac-kit.sh made: only what talks to the system is compiled here.
  made=$(mktemp -d); trap 'rm -rf "$made"' EXIT
  n=0; flags=
  while IFS= read -r l; do
    case "$l" in
      "native-cflags: "*) flags=${l#native-cflags: } ;;
      "native-src: "*) l=${l#native-src: }; n=$((n+1)); xcrun clang -c $flags "$OBJECTS/${l%% *}" -o "$made/$n.o" ;;
    esac
  done < "$OBJECTS/MANIFEST.txt"
  frameworks=
  for f in AppKit ApplicationServices Carbon CoreText QuartzCore AudioToolbox AVFoundation CoreAudio Foundation Metal CoreGraphics ImageIO UniformTypeIdentifiers CoreVideo IOSurface; do frameworks="$frameworks -framework $f"; done
  xcrun clang --target=arm64-apple-macosx15.0 -Wl,-dead_strip -o "$app/Contents/MacOS/bloodtype" "$OBJECTS"/*.o "$made"/*.o $frameworks -lobjc -lm
  notices="$OBJECTS/THIRD-PARTY-NOTICES.md"
else
cpu=dictation/ears/cpu.blood
main=dictation/app/main.blood
cp "$cpu" "$out/cpu.before"
cp "$main" "$out/main.before"
trap 'cp "$out/cpu.before" "$cpu"; cp "$out/main.before" "$main"; rm -f "$out/cpu.before" "$out/main.before"' EXIT
# The instructions of the M1 and later.
sed -i '' 's/SDOT: bool = false/SDOT: bool = true/' "$cpu"
# The larger models hear on the graphics card, and on the processor where it cannot be used.
sed -i '' 's/ears\.card\.Cards\.No/ears.card.Metal, ears.card.Cards.Mac/' "$main"
BLOOD_CPU=apple-m1 blood build dictation.app.main --release -o "$app/Contents/MacOS/bloodtype"
  # What Blood itself holds from others.
  notices="$(dirname "$(realpath "$(command -v blood)")")/THIRD-PARTY-NOTICES.md"
  [ -f "$notices" ] || notices="$HOME/.blood/default/THIRD-PARTY-NOTICES.md"
fi
strip -x "$app/Contents/MacOS/bloodtype"
cp dictation/logo/bloodtype.icns "$app/Contents/Resources/bloodtype.icns"
cp dictation/ears/LICENSE "$app/Contents/Resources/LICENSE.txt"
cp dictation/ears/NOTICE "$app/Contents/Resources/NOTICE.txt"
cat dictation/ears/THIRD-PARTY.md dictation/app/sounds.NOTICE dictation/app/onest.LICENSE pkg/LICENSE-BLOOD > "$app/Contents/Resources/THIRD-PARTY.txt"
cat "$notices" >> "$app/Contents/Resources/THIRD-PARTY.txt"
cat > "$app/Contents/Info.plist" <<P
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleIdentifier</key><string>app.bloodtype</string>
<key>CFBundleName</key><string>Bloodtype</string>
<key>CFBundleExecutable</key><string>bloodtype</string>
<key>CFBundleIconFile</key><string>bloodtype</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleShortVersionString</key><string>$version</string>
<key>CFBundleVersion</key><string>$version</string>
<key>CFBundleDevelopmentRegion</key><string>en</string>
<key>CFBundleLocalizations</key><array><string>en</string><string>fr</string></array>
<key>LSMinimumSystemVersion</key><string>15.0</string>
<key>LSUIElement</key><true/>
<key>NSMicrophoneUsageDescription</key><string>Bloodtype listens while you hold your key, and only then. What you say stays on this Mac.</string>
<key>NSHighResolutionCapable</key><true/>
</dict></plist>
P
if [ -n "${SIGN:-}" ]; then
  codesign --force --options runtime --timestamp --entitlements tools/entitlements.plist --sign "$SIGN" "$app"
else
  codesign --force --sign - "$app"
fi
du -sk "$app" "$app/Contents/MacOS/bloodtype"
