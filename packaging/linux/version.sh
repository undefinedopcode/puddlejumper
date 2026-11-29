#!/usr/bin/env bash
# The package version, as the Arch package has it: the project's version,
# the commits on this branch and the commit, 0.2.0.r812.gabcdef0. So every
# push is a newer package, for dpkg and rpm alike. (No "+" or "~": GitHub
# renames release assets with them.)
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
v=$(sed -n 's/^ *VERSION \([0-9.]*\)$/\1/p' "$root/CMakeLists.txt" | head -1)
echo "$v.r$(git -C "$root" rev-list --count HEAD).g$(git -C "$root" rev-parse --short=7 HEAD)"
