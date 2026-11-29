#!/usr/bin/env bash
# Builds PuddleJumper from this checkout into an .rpm in OUTDIR/rpm-ARCH
# and makes OUTDIR a dnf repository (packaging/linux/dnf-repo.sh): with
# GPG_KEY set the package and repomd.xml are signed with it. For the
# current Fedora; rpm works out the libraries it needs, so the package is
# for the release it's built on.
#
#   packaging/rpm/build.sh OUTDIR
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
root=$(cd "$here/../.." && pwd)
out=$(mkdir -p "${1:?usage: build.sh OUTDIR}" && cd -- "$1" && pwd)
pkgs=rpm-$(uname -m)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

rpmbuild -bb "$here/puddlejumper.spec" \
  --define "_topdir $work" \
  --define "pj_root $root" \
  --define "pj_version $("$root/packaging/linux/version.sh")"
mkdir -p "$out/$pkgs"
rm -f "$out/$pkgs"/*.rpm
cp "$work"/RPMS/*/*.rpm "$out/$pkgs/"
if [[ -n ${GPG_KEY:-} ]]; then
  rpmsign --addsign --define "_gpg_name $GPG_KEY" "$out/$pkgs"/*.rpm
fi
"$root/packaging/linux/dnf-repo.sh" "$out" "$pkgs"
