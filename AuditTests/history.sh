#!/bin/sh
# Scan reachable history of a full checkout. Only report counts, never file contents.
set -eu
test "$(git rev-parse --is-shallow-repository)" = false || {
    echo 'Full history required' >&2
    exit 1
}
temp=$(mktemp -d)
trap 'rm -rf "$temp"' EXIT
git log --all --format= --name-only --no-renames > "$temp/paths"
git log --all --format=%H --no-ext-diff --no-textconv --no-renames \
    -G '^-----BEGIN ([A-Z0-9]+ )*PRIVATE KEY-----' > "$temp/markers"
LC_ALL=C sort -u "$temp/paths" > "$temp/unique"
awk 'tolower($0) ~ /(^|\/)(id_rsa|id_ed25519|\.env|local\.properties|keystore\.properties)$|\.(p12|pfx|keystore|jks|key|mobileprovision)$/ {n++}
     END {print n+0}' "$temp/unique" > "$temp/count"
echo "Potential private filenames: $(cat "$temp/count")"
echo "Commits with private key marker changes: $(wc -l < "$temp/markers")"
test "$(cat "$temp/count")" = 0 && test ! -s "$temp/markers"
