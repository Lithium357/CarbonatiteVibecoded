#!/bin/sh
# Release.cmake edits CMakeLists.txt, so package only in a disposable copy.
set -eu
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
cp CMakeLists.txt Release.cmake Capture.inc.cpp main.cpp tests.cpp \
    crypto.cpp crypto.h session.cpp session.h media.cpp media.h playback.cpp playback.h "$work/"
cp -R AuditTests "$work/"
cd "$work"
if ! cmake -P Release.cmake > release.log 2>&1; then
    grep -v 'PNG-' release.log | tail -60
    exit 1
fi
for archive in dist/*.tar.gz dist/*.zip; do
    [ -f "$archive" ] || continue
    cmake -E tar tf "$archive" > contents
    grep -E '/Carbonatite(\.exe)?$' contents
    if grep -Ei '/(capture|loopback|session_limits|audit_checks|gui_checks|viewer_checks|media_checks|acvp)(\.exe)?$|\.(png|log)$' contents; then
        echo "Unexpected testing material in package" >&2
        exit 1
    fi
    case "$archive" in
        *.zip)
            platform=Windows
            grep -i '/platforms/qwindows.dll$' contents
            grep -Ei '/(lib)?SDL2[^/]*\.dll$' contents
            ;;
        *) platform=Linux ;;
    esac
    test -s "dist/$platform-chat.png"
    echo "Local smoke and package checks passed for $archive"
    exit 0
done
echo "No archive found" >&2
exit 1
