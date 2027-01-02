# SPDX-License-Identifier: GPL-3.0-or-later
Name:           aloha-social
Version:        1.0.0
Release:        1%{?dist}
Summary:        Native desktop client for Aloha Social and the Fediverse
License:        GPL-3.0-or-later
URL:            https://github.com/AlohaSocial/Desktop
Source0:        %{name}-%{version}.tar.gz
ExclusiveArch:  x86_64 aarch64

# Prefer the distributions' own CMake providers to an independently downloaded
# Qt SDK. This works with Fedora's grouped Qt packages and the openSUSE splits.
BuildRequires:  cmake >= 3.28
BuildRequires:  gcc-c++ >= 13
BuildRequires:  pkgconfig
BuildRequires:  cmake(Qt6Core) >= 6.8
BuildRequires:  cmake(Qt6Gui) >= 6.8
BuildRequires:  cmake(Qt6Network) >= 6.8
BuildRequires:  cmake(Qt6OpenGL) >= 6.8
BuildRequires:  cmake(Qt6Sql) >= 6.8
BuildRequires:  cmake(Qt6Qml) >= 6.8
BuildRequires:  cmake(Qt6Quick) >= 6.8
BuildRequires:  cmake(Qt6QuickControls2) >= 6.8
BuildRequires:  cmake(Qt6Svg) >= 6.8
BuildRequires:  cmake(Qt6WebSockets) >= 6.8
BuildRequires:  cmake(Qt6Widgets) >= 6.8
BuildRequires:  cmake(Qt6DBus) >= 6.8
BuildRequires:  cmake(Qt6LinguistTools) >= 6.8
BuildRequires:  cmake(Qt6ShaderTools) >= 6.8
BuildRequires:  cmake(Qt6Multimedia) >= 6.8
BuildRequires:  cmake(Qt6Test) >= 6.8
BuildRequires:  pkgconfig(mpv)
BuildRequires:  desktop-file-utils
BuildRequires:  python3
Requires:       ca-certificates
Requires:       hicolor-icon-theme

%if 0%{?suse_version}
BuildRequires:  ninja
BuildRequires:  libopenssl-3-devel >= 3.0
BuildRequires:  AppStream
BuildRequires:  dbus-1-daemon
BuildRequires:  dejavu-fonts
BuildRequires:  Mesa-dri
BuildRequires:  qt6-declarative-imports >= 6.8
BuildRequires:  qt6-multimedia-imports >= 6.8
BuildRequires:  qt6-imageformats >= 6.8
BuildRequires:  qt6-network-tls >= 6.8
BuildRequires:  qt6-sql-sqlite >= 6.8
# tst_AlohaWindow uses the private GUI target on Qt < 6.10 (Leap 16).
BuildRequires:  qt6-gui-private-devel >= 6.8
# These plug-ins are not ELF link dependencies, and are needed even with
# weak dependencies disabled on a fresh system.
Requires:       qt6-declarative-imports >= 6.8
Requires:       qt6-multimedia-imports >= 6.8
Requires:       qt6-multimedia >= 6.8
Requires:       qt6-imageformats >= 6.8
Requires:       qt6-network-tls >= 6.8
Requires:       qt6-sql-sqlite >= 6.8
Requires:       qt6-wayland >= 6.8
%else
BuildRequires:  ninja-build
BuildRequires:  openssl-devel >= 3.0
BuildRequires:  appstream
BuildRequires:  dbus-daemon
BuildRequires:  dejavu-sans-fonts
BuildRequires:  mesa-dri-drivers
BuildRequires:  qt6-qtimageformats >= 6.8
Requires:       qt6-qtbase >= 6.8
Requires:       qt6-qtbase-gui >= 6.8
Requires:       qt6-qtdeclarative >= 6.8
Requires:       qt6-qtmultimedia >= 6.8
Requires:       qt6-qtimageformats >= 6.8
Requires:       qt6-qtwayland >= 6.8
%endif

%description
Aloha Social is a desktop client for Aloha Social (via Nextcloud), Mastodon
and other Fediverse servers with a compatible Mastodon API. It supports text,
photos, videos, shorts, notifications, messaging and digital well-being tools.
It uses the native distribution libraries for Qt, libmpv and OpenSSL.

%prep
%autosetup -n %{name}-%{version}

%build
# Use the distro's RPM hardening flags; do not enable the release updater,
# download dependencies, or link a privately bundled codec/Qt build.
%{?set_build_flags}
export CXXFLAGS="${CXXFLAGS:-%{optflags}}"
cmake -S . -B build-rpm -G Ninja \
    -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DCMAKE_CXX_FLAGS_RELWITHDEBINFO:STRING=-DNDEBUG \
    -DCMAKE_INSTALL_PREFIX=%{_prefix} \
    -DCMAKE_INSTALL_LIBDIR=%{_libdir} \
    -DCMAKE_INSTALL_DATADIR=%{_datadir} \
    -DALOHA_BUILD_TESTS=ON \
    -DALOHA_WITH_MPV=ON \
    -DALOHA_UPDATE_CHECK=OFF
cmake --build build-rpm %{?_smp_mflags}

%install
DESTDIR=%{buildroot} cmake --install build-rpm
# CMake's native path uses the executable name; use our RPM package's name
# for license ownership. No dependency licenses are copied from the buildroot:
# distro-provided Qt, libmpv/FFmpeg and OpenSSL carry their own notices.
mv %{buildroot}%{_datadir}/licenses/alohasocial %{buildroot}%{_datadir}/licenses/%{name}

%check
# Exercise the full upstream test suite with its own local mock server and
# temporary D-Bus service. The test job never touches a real user account.
export QT_QPA_PLATFORM=offscreen
export LIBGL_ALWAYS_SOFTWARE=1
ctest --test-dir build-rpm --output-on-failure --parallel 2 --timeout 180
desktop-file-validate %{buildroot}%{_datadir}/applications/com.nextcloud.AlohaSocial.desktop
appstreamcli validate --no-net %{buildroot}%{_datadir}/metainfo/com.nextcloud.AlohaSocial.metainfo.xml

%files
%license %{_datadir}/licenses/%{name}/
%{_bindir}/alohasocial
%{_datadir}/applications/com.nextcloud.AlohaSocial.desktop
%{_datadir}/metainfo/com.nextcloud.AlohaSocial.metainfo.xml
%{_datadir}/icons/hicolor/*/apps/com.nextcloud.AlohaSocial.png
%{_datadir}/icons/hicolor/scalable/apps/com.nextcloud.AlohaSocial.svg
%{_datadir}/icons/hicolor/symbolic/apps/com.nextcloud.AlohaSocial-symbolic.svg

%changelog
* Sat Jan 02 2027 Aloha Social contributors - 1.0.0-1
- Add native Fedora and openSUSE RPM packaging.
