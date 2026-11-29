# PuddleJumper for Fedora, built from the checkout this file is in:
# packaging/rpm/build.sh passes the checkout (pj_root) and the version
# (pj_version, from packaging/linux/version.sh).
#
#   rpmbuild -bb --define "pj_root $PWD" --define "pj_version $(packaging/linux/version.sh)" packaging/rpm/puddlejumper.spec

Name:           puddlejumper
Version:        %{pj_version}
Release:        1%{?dist}
Summary:        Terminal for local, tmux and Rex sessions, VNC, RDP and web tabs
License:        GPL-2.0-or-later
URL:            https://github.com/undefinedopcode/puddlejumper

BuildRequires:  cmake ninja-build gcc-c++ git-core pkgconf
BuildRequires:  qt6-qtbase-devel qt6-qtsvg-devel qt6-qtwebsockets-devel qt6-qtwebengine-devel
BuildRequires:  yaml-cpp-devel zlib-devel qtkeychain-qt6-devel
BuildRequires:  pkgconfig(freerdp3) pkgconfig(freerdp-client3) pkgconfig(winpr3)
# The libraries it links are found by rpm itself.
Requires:       hicolor-icon-theme
Recommends:     qt6-qtwayland tmux
Suggests:       atlantis

# A debug package would be 25 MB more on every release (as on Arch).
%global debug_package %{nil}
# No %changelog: the version says which commit it is.
%global source_date_epoch_from_changelog 0

%description
PuddleJumper is a terminal for Linux and macOS. Besides local shells it
opens tmux sessions and Rex (atlantis) sessions as tabs and panes, and has
VNC, RDP and web tabs.

%build
%set_build_flags
cmake -S %{pj_root} -B build -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=%{_prefix} \
    -DPUDDLEJUMPER_WEB=ON
cmake --build build --target puddlejumper

%install
DESTDIR=%{buildroot} cmake --install build --strip

%files
%{_bindir}/puddlejumper
%{_datadir}/applications/puddlejumper.desktop
%{_datadir}/icons/hicolor/scalable/apps/puddlejumper.svg
