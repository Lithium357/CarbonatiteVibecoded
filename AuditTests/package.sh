#!/bin/sh
# Release.cmake edits CMakeLists.txt, so package only in a disposable copy.
set -eu
output=$PWD/build
mkdir -p "$output"
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
cp Desktop.md CMakeLists.txt Release.cmake Capture.inc.cpp main.cpp tests.cpp \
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
            # Record the actual staged files, including dynamically loaded plugins.
            printf 'file,sha256,package,version\n' > "$output/windows.csv"
            find Carbonatite-Windows11-x64 -type f | LC_ALL=C sort > stage
            while IFS= read -r file; do
                name=${file##*/}
                digest=$(sha256sum "$file")
                owner=Carbonatite
                version=${GITHUB_SHA:-local}
                case "$name" in
                    *.dll|*.DLL)
                        case "$name" in
                            qwindows.dll) original=$(find /ucrt64 -iname qwindows.dll -print -quit) ;;
                            *) original=$(find /ucrt64/bin -maxdepth 1 -iname "$name" -print -quit) ;;
                        esac
                        cmake -E compare_files "$original" "$file"
                        owner=$(pacman -Qoq "$original")
                        version=$(pacman -Q "$owner")
                        version=${version#* }
                        ;;
                esac
                printf '%s,%s,%s,%s\n' "$file" "${digest%% *}" "$owner" "$version" >> "$output/windows.csv"
            done < stage
            wc -l "$output/windows.csv"
            grep -i '/platforms/qwindows.dll$' contents
            grep -Ei '/(lib)?SDL2[^/]*\.dll$' contents
            ;;
        *) platform=Linux ;;
    esac
    test -s "dist/$platform-chat.png"
    grep -E '/Desktop.md$' contents
    mkdir -p "$output/desktop"
    cp "$archive" "$output/desktop/"
    echo "Local smoke and package checks passed for $archive"
    exit 0
done
echo "No archive found" >&2
exit 1
