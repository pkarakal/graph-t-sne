#!/usr/bin/env bash
# Install the OpenCilk 3.0 release (x86_64, built on Ubuntu 24.04; it also
# runs on newer glibc distributions such as Fedora) without root.
#
#   scripts/install-opencilk.sh [PREFIX]     default: ~/.local/opt/opencilk-3.0.0
#
# CMake finds it there automatically; elsewhere pass -DTSNE_OPENCILK_ROOT=PREFIX.
set -euo pipefail
VERSION=3.0.0
PREFIX=${1:-$HOME/.local/opt/opencilk-$VERSION}
TARBALL=opencilk-$VERSION-x86_64-linux-gnu-ubuntu-24.04.tar.gz
URL=https://github.com/OpenCilk/opencilk-project/releases/download/opencilk/v3.0/$TARBALL

if [ -x "$PREFIX/bin/clang++" ]; then
  echo "OpenCilk already in $PREFIX"
  exit 0
fi
[ "$(uname -m)" = x86_64 ] || { echo "this release is for x86_64 only" >&2; exit 1; }
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
echo "downloading $URL (about 1.4 GB)"
curl -fL --retry 3 -o "$tmp/$TARBALL" "$URL"
mkdir -p "$PREFIX"
tar -xzf "$tmp/$TARBALL" -C "$PREFIX" --strip-components=1
"$PREFIX/bin/clang++" --version | head -1
