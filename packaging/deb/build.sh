#!/usr/bin/env bash
# Builds PuddleJumper from this checkout into a .deb in OUTDIR and makes
# OUTDIR a flat apt repository (packaging/linux/apt-repo.sh), signed with
# GPG_KEY if it's set. For Ubuntu 26.04 (build-deps lists what it needs);
# the libraries it depends on are worked out by dpkg-shlibdeps, so the
# package is for the release it's built on.
#
#   packaging/deb/build.sh OUTDIR
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
root=$(cd "$here/../.." && pwd)
out=$(mkdir -p "${1:?usage: build.sh OUTDIR}" && cd -- "$1" && pwd)
version=$("$root/packaging/linux/version.sh")
arch=$(dpkg --print-architecture)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
pkg=$work/debian/puddlejumper   # where dpkg-shlibdeps expects it

cmake -S "$root" -B "$work/build" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX=/usr \
  -DPUDDLEJUMPER_WEB=ON
cmake --build "$work/build" --target puddlejumper
DESTDIR="$pkg" cmake --install "$work/build" --strip

# The libraries it links, as packages (dpkg-shlibdeps wants a debian/control,
# and the package's DEBIAN folder to know where its root is).
mkdir -p "$work/debian" "$pkg/DEBIAN"
printf 'Source: puddlejumper\n\nPackage: puddlejumper\nArchitecture: any\n' > "$work/debian/control"
shlibs=$(cd "$work" && dpkg-shlibdeps -O -e "debian/puddlejumper/usr/bin/puddlejumper" | sed -n 's/^shlibs:Depends=//p')

cat > "$pkg/DEBIAN/control" <<CONTROL
Package: puddlejumper
Version: $version
Architecture: $arch
Maintainer: undefinedopcode <undefinedopcode@users.noreply.github.com>
Installed-Size: $(du -sk --exclude=DEBIAN "$pkg" | cut -f1)
Depends: $shlibs, qt6-qpa-plugins, hicolor-icon-theme
Recommends: qt6-wayland, tmux
Suggests: atlantis
Section: x11
Priority: optional
Homepage: https://github.com/undefinedopcode/puddlejumper
Description: Terminal for local, tmux and Rex sessions, VNC, RDP and web tabs
 PuddleJumper is a terminal for Linux and macOS. Besides local shells it
 opens tmux sessions and Rex (atlantis) sessions as tabs and panes, and
 has VNC, RDP and web tabs.
CONTROL
dpkg-deb --root-owner-group -Zxz --build "$pkg" "$out/puddlejumper_${version}_${arch}.deb"
"$root/packaging/linux/apt-repo.sh" "$out" PuddleJumper
