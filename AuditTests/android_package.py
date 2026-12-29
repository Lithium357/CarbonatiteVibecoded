"""Inspect the signed APK and inventory its one bundled third-party Java input."""
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys
import zipfile

tools, apk, bc = map(Path, sys.argv[1:])


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def check(ok, message):
    if not ok:
        raise SystemExit(message)


def tool(name, *args):
    return subprocess.check_output([tools / name, *args, apk], text=True)


tool('apksigner', 'verify', '--min-sdk-version', '28')
badging = tool('aapt', 'dump', 'badging')
version = re.search(r"package: name='org.carbonatite.chat' .*versionName='([^']+)'", badging)
check(version and "sdkVersion:'28'" in badging and "targetSdkVersion:'35'" in badging,
      'Unexpected application or SDK')
permissions = tool('aapt', 'dump', 'permissions').splitlines()
check(sorted(permissions) == sorted([
    'package: org.carbonatite.chat',
    "uses-permission: name='android.permission.INTERNET'",
    "uses-permission: name='android.permission.ACCESS_NETWORK_STATE'"]), 'Permission drift')
with zipfile.ZipFile(apk) as package:
    entries = package.namelist()
    check(len(entries) == len(set(entries)), 'Duplicate APK entry')
    check(package.read('assets/BouncyCastle.txt').startswith(b'Copyright'), 'Missing license')
    check([x for x in entries if x.endswith('.dex')] == ['classes.dex'], 'Unexpected DEX')
    check(not any(x.lower().endswith(('.p12', '.jks', '.pem', '.so', '.jar', '.log'))
                  for x in entries), 'Unexpected payload')
classes = re.findall(r"Class descriptor\s+: '([^']+)'", tool('dexdump', '-l', 'plain'))
for name in ['Chat', 'Session', 'Media', 'Viewer', 'Crypto', 'Photo']:
    check('Lorg/carbonatite/chat/' + name + ';' in classes, 'Missing ' + name)
for name in ['DeviceTest', 'SecurityChecks', 'Interop']:
    check(not any(name in c for c in classes), 'Packaged test class')
check(digest(bc) == '82cf3a2af766c3bc874f6d36b9f20a8b99a8f09762dc776e8a227a45d8daaafb',
      'Unexpected BC input')
print(json.dumps({
    'bomFormat': 'CycloneDX', 'specVersion': '1.6', 'version': 1,
    'metadata': {'component': {
        'type': 'application', 'name': 'org.carbonatite.chat', 'version': version.group(1),
        'hashes': [{'alg': 'SHA-256', 'content': digest(apk)}]}},
    'components': [{
        'type': 'library', 'group': 'org.bouncycastle', 'name': 'bcprov-jdk18on',
        'version': '1.83', 'purl': 'pkg:maven/org.bouncycastle/bcprov-jdk18on@1.83',
        'description': 'Input JAR before R8 shrinking. Excludes Android OS and SDK tooling.',
        'hashes': [{'alg': 'SHA-256', 'content': digest(bc)}]}]
}, indent=2))
