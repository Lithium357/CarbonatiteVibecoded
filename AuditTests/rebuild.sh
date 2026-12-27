#!/bin/sh
# Compare two Linux Release binaries with one toolchain and different build paths.
set -eu
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
for dir in first second; do
    cmake -S . -B "$work/$dir" -DBUILD_TESTING=OFF -DCMAKE_BUILD_TYPE=Release "$@"
    cmake --build "$work/$dir" --target Carbonatite --parallel 3
    sha256sum "$work/$dir/Carbonatite"
done
cmp "$work/first/Carbonatite" "$work/second/Carbonatite"
echo "Release executables match"
