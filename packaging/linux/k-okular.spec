Name: k-okular
Version: 0.9.0
Release: 1%{?dist}
Summary: PDF reader with handwriting and annotation tools
License: GPL-2.0-or-later
URL: https://github.com/yanghua-177/K-Okular
Requires: qt6-qtsvg, qt6-qtbase-gui, breeze-icon-theme, kf6-kio-core
%global __provides_exclude_from ^/opt/k-okular/.*
%global __requires_exclude ^libOkular6Core\\.so.*$
%global debug_package %{nil}

%description
K-Okular is a PDF reader based on KDE Okular with a floating ink toolbar.

%install
cp -a %{payload}/. %{buildroot}/

%files
/opt/k-okular
/usr/bin/k-okular
/usr/share/applications/k-okular.desktop
/usr/share/icons/hicolor/*/apps/k-okular.png
