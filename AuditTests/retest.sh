#!/bin/sh
# Run on Debian 13 amd64 with a trusted local build and the ACVP fixtures.
set -eu
build=${1:?pass build directory}
vectors=${2:?pass ACVP directory}
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
while read -r package version digest path; do
    file="$work/$package.deb"
    if [ -n "${DEB_CACHE:-}" ]; then
        cp "$DEB_CACHE/$package.deb" "$file"
    else
        curl -fsSL "https://deb.debian.org/$path" -o "$file"
    fi
    echo "$digest  $file" | sha256sum -c -
    test "$(dpkg-deb -f "$file" Version)" = "$version"
    test "$(dpkg-deb -f "$file" Package)" = "$package"
    dpkg-deb -x "$file" "$work/root"
done < "$(dirname "$0")/debian-updates.txt"
libs="$work/root/usr/lib/x86_64-linux-gnu"
run() {
    "$libs/ld-linux-x86-64.so.2" --library-path "$libs" "$@"
}
run --list "$build/Carbonatite" > "$work/linked"
for name in libc.so.6 libcrypto.so.3 libdbus-1.so.3 libfreetype.so.6 libgssapi_krb5.so.2 \
            libk5crypto.so.3 libkrb5.so.3 libkrb5support.so.0 libnghttp2.so.14 libzstd.so.1; do
    grep -F "$name => $libs/$name " "$work/linked" >/dev/null || {
        echo "Expected isolated library $name missing" >&2
        exit 1
    }
done
run "$build/audit_checks"
run "$build/media_checks"
run "$build/acvp" "$vectors"
run "$build/session_limits"
run "$build/loopback"
QT_QPA_PLATFORM=offscreen run "$build/gui_checks" --local
echo "Isolated Debian retest passed"
