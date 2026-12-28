#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
set -euo pipefail
source_dir=$(pwd)
mkdir -p "$1"
cd "$1"
if [[ ! -d craftmaster ]]; then
    git clone --depth=1 https://invent.kde.org/packaging/craftmaster.git
fi
craftmaster() {
    python3 -u craftmaster/CraftMaster.py --config "$source_dir/packaging/android/CraftMaster.ini" --target android-arm64-clang "$@"
}
craftmaster --setup
craftmaster -c -i craft
craftmaster -c --install-deps okular
craftmaster -c --no-cache --options "okular.srcDir=$source_dir" okular
craftmaster -c --package --options "okular.srcDir=$source_dir" okular
tools="$ANDROID_HOME/build-tools/$ANDROID_BUILD_TOOLS_REVISION"
mkdir -p preview
if [[ ! -f preview.jks ]]; then
    keytool -genkeypair -keystore preview.jks -storepass android -keypass android -alias preview -keyalg RSA -dname "CN=K-Okular Preview" -validity 3650
fi
apk="preview/K-Okular-android-arm64.apk"
"$tools/apksigner" sign --ks preview.jks --ks-pass pass:android --out "$apk" apk/*.apk
"$tools/apksigner" verify "$apk"
"$tools/aapt" dump badging "$apk" | grep -E '^(package|native-code|launchable-activity)'
unzip -Z1 "$apk" | grep -i okularGenerator_poppler
sha256sum "$apk"
