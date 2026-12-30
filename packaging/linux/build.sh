#!/bin/bash
set -euo pipefail
source /etc/os-release
out="$PWD/packages"
stage="$PWD/payload"
root="$stage/opt/k-okular"
mkdir -p "$out" "$root/lib/qt6/plugins/okular_generators"
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DCMAKE_SKIP_INSTALL_RPATH=ON \
    -DOKULAR_UI=desktop -DCMAKE_INSTALL_PREFIX=/opt/k-okular \
    -DKDE_INSTALL_LIBDIR=lib -DKDE_INSTALL_QTPLUGINDIR=lib/qt6/plugins \
    -DFORCE_NOT_REQUIRED_DEPENDENCIES='KF6Wallet;KF6DocTools;KF6Purpose;Qt6TextToSpeech;Qt6::MultimediaWidgets;TIFF;LibSpectre;KExiv2Qt6;DjVuLibre;EPub;QMobiPocket6;Discount'
cmake --build build --parallel 4
DESTDIR="$PWD/install" cmake --install build --strip
app="$PWD/install/opt/k-okular"
cp -a "$app/bin" "$app/share" "$root/"
cp -a "$app"/lib/libOkular6Core.so.* "$root/lib/"
cp -a "$app/lib/qt6/plugins/kf6" "$root/lib/qt6/plugins/"
cp "$app/lib/qt6/plugins/okular_generators/okularGenerator_poppler.so" "$root/lib/qt6/plugins/okular_generators/"
cp -r LICENSES "$root/"
install -Dm755 packaging/linux/k-okular "$stage/usr/bin/k-okular"
desktop-file-validate packaging/linux/k-okular.desktop
install -Dm644 packaging/linux/k-okular.desktop "$stage/usr/share/applications/k-okular.desktop"
for size in 16 22 32 48 64 128 512; do
    install -Dm644 "icons/$size-apps-okular.png" "$stage/usr/share/icons/hicolor/${size}x$size/apps/k-okular.png"
done
if [[ $ID == fedora ]]; then
    rpmbuild -bb --define "payload $stage" --define "_rpmdir $out" packaging/linux/k-okular.spec
    dnf install -y "$out"/x86_64/*.rpm
else
    mkdir -p debian "$stage/DEBIAN"
    echo 'Source: k-okular' > debian/control
    deps=$(dpkg-shlibdeps --ignore-missing-info -O -l"$root/lib" -xlibokular6core5 "$root/bin/okular" "$root"/lib/qt6/plugins/{kf6/parts,okular_generators}/*.so "$root"/lib/libOkular6Core.so.*.*.*)
    cat > "$stage/DEBIAN/control" <<CONTROL
Package: k-okular
Version: 0.9.0-1
Architecture: amd64
Maintainer: K-Okular <yanghua-177@users.noreply.github.com>
Homepage: https://github.com/yanghua-177/K-Okular
Depends: ${deps#shlibs:Depends=}, qt6-qpa-plugins, qt6-image-formats-plugins, libqt6svg6, breeze-icon-theme, kio6
Description: PDF reader with handwriting and annotation tools based on KDE Okular
CONTROL
    dpkg-deb --root-owner-group --build "$stage" "$out/k-okular_0.9.0-1_ubuntu${VERSION_ID}_amd64.deb"
    apt-get install -y "$out"/*.deb
fi
update-desktop-database /usr/share/applications
grep 'application/pdf=.*k-okular.desktop' /usr/share/applications/mimeinfo.cache
xvfb-run -a dbus-run-session -- bash -ec '
    gio launch /usr/share/applications/k-okular.desktop "$PWD/autotests/data/simple-multipage.pdf"
    timeout 40 xdotool search --sync --onlyvisible --name "simple-multipage.pdf"
'
