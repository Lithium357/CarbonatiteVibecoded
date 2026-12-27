"""Inventory a trusted local Debian 13 build. Never run ldd on untrusted binaries."""
import csv
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys


def output(*args):
    return subprocess.check_output(args, text=True)


def inventory(binary):
    listing = output("ldd", binary)
    if "not found" in listing:
        raise SystemExit("Unresolved runtime library")
    paths = sorted({str(Path(p).resolve(strict=True))
                    for p in re.findall(r"(?:=> |^\s*)(/\S+)", listing, re.M)})
    if not paths:
        raise SystemExit("No dynamic libraries found")
    owners = {}
    for row in output("dpkg-query", "-S", *paths).splitlines():
        package, path = row.split(": ", 1)
        owners[path] = package
    packages = {}
    fmt = "${binary:Package}\\t${Version}\\t${source:Package}\\t${source:Version}\\n"
    for row in output("dpkg-query", "-W", "-f=" + fmt, *sorted(set(owners.values()))).splitlines():
        package, version, source, revision = row.split("\t")
        packages[package] = (version, source, revision)
    return [(Path(p).name, hashlib.sha256(Path(p).read_bytes()).hexdigest(),
             owners[p], *packages[owners[p]]) for p in paths]


def main(binary, tracker, updates):
    rows = inventory(binary)
    writer = csv.writer(sys.stdout, lineterminator="\n")
    writer.writerow(["library", "sha256", "package", "version", "source", "source_version"])
    writer.writerows(sorted(rows))
    if not tracker:
        return
    raw = Path(tracker).read_bytes()
    print("Tracker SHA256", hashlib.sha256(raw).hexdigest(), file=sys.stderr)
    data = json.loads(raw)
    versions = {}
    if updates:
        # Model source version changes separately from the actual installed SBOM.
        for line in Path(updates).read_text().splitlines():
            pkg, revision, _, _ = line.split()
            sources = {r[4] for r in rows if r[2].split(":")[0] == pkg}
            if len(sources) != 1:
                raise SystemExit("Unmatched package " + pkg)
            versions[sources.pop()] = revision
        print("Projected review using pinned Debian source versions", file=sys.stderr)
    count = 0
    for source, version in sorted({row[-2:] for row in rows}):
        version = versions.get(source, version)
        if source not in data:
            print(source, "no tracker records", file=sys.stderr)
        for advisory, record in sorted(data.get(source, {}).items()):
            release = record.get("releases", {}).get("trixie")
            if not release:
                continue
            status = release["status"]
            fix = release.get("fixed_version")
            if status == "resolved" and fix:
                check = subprocess.run(["dpkg", "--compare-versions", version, "ge", fix])
                if check.returncode == 0:
                    continue
                if check.returncode != 1:
                    check.check_returncode()
                status = "below fixed version"
            print(source, version, advisory, status, fix or "-", file=sys.stderr)
            count += 1
    print(count, "records require review", file=sys.stderr)
    if count:
        raise SystemExit(2)


if __name__ == "__main__":
    if len(sys.argv) not in (2, 3, 4):
        raise SystemExit("Usage: python3 debian.py trusted-binary [tracker.json [debian-updates.txt]]")
    main(sys.argv[1], sys.argv[2] if len(sys.argv) >= 3 else None,
         sys.argv[3] if len(sys.argv) == 4 else None)
