"""Convert the Debian library CSV to a partial CycloneDX 1.6 inventory."""
import csv
import json
import re
import sys
from urllib.parse import quote


def convert(rows):
    packages = {}
    seen = set()
    for row in rows:
        name, _, arch = row["package"].partition(":")
        version = row["version"]
        purl = "pkg:deb/debian/" + quote(name, safe="") + "@" + quote(version, safe="")
        if arch:
            purl += "?arch=" + quote(arch, safe="")
        package = packages.setdefault(purl, {
            "type": "library", "bom-ref": purl, "name": name, "version": version,
            "purl": purl, "components": [],
            "properties": [
                {"name": "debian:source", "value": row["source"]},
                {"name": "debian:source-version", "value": row["source_version"]},
            ],
        })
        digest = row["sha256"]
        file_id = (purl, row["library"])
        if not re.fullmatch(r"[0-9a-f]{64}", digest) or file_id in seen:
            raise ValueError("Missing hash or duplicate library")
        seen.add(file_id)
        package["components"].append({
            "type": "file", "name": row["library"],
            "hashes": [{"alg": "SHA-256", "content": digest}],
        })
    if not packages:
        raise ValueError("Empty inventory")
    return {
        "bomFormat": "CycloneDX", "specVersion": "1.6", "version": 1,
        "metadata": {"component": {
            "type": "application", "name": "Carbonatite",
            "description": "Linux loader inventory only. Excludes late-loaded plugins and build tools."
        }},
        "components": [packages[key] for key in sorted(packages)],
        "compositions": [{"aggregate": "incomplete"}],
    }


if __name__ == "__main__":
    with open(sys.argv[1], newline="", encoding="utf-8") as source:
        print(json.dumps(convert(csv.DictReader(source)), indent=2))
