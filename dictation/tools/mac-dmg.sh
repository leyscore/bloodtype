#!/bin/sh
# Puts an app that Apple accepted (mac-release.sh) in a disk image: open it, drag Bloodtype to Applications.
#   SIGN="Developer ID Application: NAME (TEAM)" PROFILE=NAME dictation/tools/mac-dmg.sh Bloodtype.app OUT.dmg
# Needs dmgbuild (`pip install dmgbuild`, Python 3.11 or later). The image is sent to Apple: ask first.
set -eu
: "${SIGN:?the name of the certificate}"
: "${PROFILE:?what xcrun notarytool store-credentials was given as a name}"
here=$(cd "$(dirname "$0")" && pwd)
app=$(cd "$1" && pwd); dmg=$2
codesign --verify --deep --strict "$app"; xcrun stapler validate "$app"
rm -f "$dmg"
dmgbuild -s "$here/dmg/settings.py" -D here="$here" -D app="$app" Bloodtype "$dmg"
codesign --force --timestamp --sign "$SIGN" "$dmg"
xcrun notarytool submit "$dmg" --keychain-profile "$PROFILE" --wait
xcrun stapler staple "$dmg"; xcrun stapler validate "$dmg"
spctl --assess --type open --context context:primary-signature --verbose=2 "$dmg"
ls -l "$dmg"; shasum -a 256 "$dmg"
