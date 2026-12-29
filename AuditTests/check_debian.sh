#!/bin/sh
# Review a trusted trixie build, retain all advisories and gate known available fixes.
set -eu
dir=${1:-build}
tracker=${2:-}
if [ -z "$tracker" ]; then
    tracker="$dir/tracker.json"
    curl -fsSL --retry 3 --max-time 120 https://security-tracker.debian.org/tracker/data/json -o "$tracker"
fi
rc=0
python3 AuditTests/debian.py "$dir/Carbonatite" "$tracker" > "$dir/libraries.csv" 2> "$dir/advisories.txt" || rc=$?
if [ "$rc" -ne 0 ] && [ "$rc" -ne 2 ]; then
    tail -10 "$dir/advisories.txt" >&2
    exit "$rc"
fi
grep -E '^Tracker SHA256 |^[0-9]+ records require review$' "$dir/advisories.txt"
grep -Eq '^[0-9]+ records require review$' "$dir/advisories.txt"
if grep -F ' below fixed version ' "$dir/advisories.txt"; then
    echo 'Installed runtime is below a Debian security fix. Review before release.' >&2
    exit 1
fi
if [ "$rc" -eq 2 ]; then
    echo '::warning::Open or undetermined package advisories require review. See advisories.txt.'
fi
