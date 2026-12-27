#!/bin/sh
# Makes the Bloodtype that others download, on a Mac with an Apple processor: signed, checked by Apple, in a zip.
#   SIGN="Developer ID Application: NAME (TEAM)" PROFILE=NAME dictation/tools/mac-release.sh OUT_DIR
# PROFILE names what `xcrun notarytool store-credentials` kept in the keychain. The app is sent to Apple: ask first.
set -eu
: "${SIGN:?the name of the certificate; security find-identity -v -p codesigning lists them}"
: "${PROFILE:?what xcrun notarytool store-credentials was given as a name}"
here=$(cd "$(dirname "$0")" && pwd)
"$here/mac-app.sh" "$1"
# Without --norsrc, unzip leaves "._" files in the app and its signature is refused.
out=$(cd "$1" && pwd); app="$out/Bloodtype.app"; zip="$out/bloodtype-mac-arm64.zip"
codesign --verify --strict --verbose=2 "$app"
rm -f "$zip"; ditto -c -k --norsrc --noextattr --keepParent "$app" "$zip"
xcrun notarytool submit "$zip" --keychain-profile "$PROFILE" --wait
# Apple's answer goes inside the app, so that it opens without a network; then the zip is made again.
xcrun stapler staple "$app"
spctl --assess --type execute --verbose=2 "$app"
rm -f "$zip"; ditto -c -k --norsrc --noextattr --keepParent "$app" "$zip"
ls -l "$zip"; shasum -a 256 "$zip"
