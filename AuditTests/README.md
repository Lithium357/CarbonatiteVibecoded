# Reproduce the CB1 assessment

In a fresh checkout of d788919d38e22e862b5782cf1d6ed78ee98e1ae8 use CMake 3.21+, C++20, Qt 6.4+ Widgets and Network, SDL2 development files, and OpenSSL 3.5+ with ML-KEM and ML-DSA enabled. Install FFmpeg 7+ on PATH for sending and the Linux conversion test. Allow IPv4 loopback UDP. No STUN server or user data is needed.

```sh
cmake -S . -B build-audit -DBUILD_TESTING=ON
cmake --build build-audit --config Release
ctest --test-dir build-audit -C Release --no-tests=error -V
```

On Linux also install Qt's offscreen platform plugin for gui_checks. Expect media_checks, audit_checks, session_limits and session to exit 0. The authentication failure printed in the second session is intentional. A bind error invalidates the run. All tests use fatal checks even in Release.

Debian qt6-base-dev and qt6-base-dev-tools version 6.8.2+dfsg-9+deb13u2 had observed SHA-256 digests 63660073c1f113ea2e9370ebf4cb0cbf198195093e4520f958783e20eac163f2 and 7f2b2e72d3f42d08bdc132b53d661ca86723895d797ff9c44c28987e49398f4c respectively. These identify inputs, without attesting provenance.

## Ephemeral media

See [formats, threat model and manual capture procedure](../EphemeralMedia.md). Run the complete suite above. For Linux builds use the Qt offscreen plugin, SDL2, Python 3 and FFmpeg 7+ with fd input, lavfi, PNG, MPEG-4, AAC and PCM. The build conditionally adds viewer_checks when FFmpeg and Python are found. Check the test list with `ctest --test-dir build-audit -N` before reporting results.

* media_checks exercises per-item key derivation, nonce layout, wrong roots, changed headers and ciphertext, reordered chunks, duplicates, truncation, byte limits, malformed formats, one opening, expiry and capture status logic. No real desktop capture is attempted.
* session tests encrypted audio between two peers alongside the existing file and chat checks. It verifies a decrypted audio chunk and loss of access on session shutdown.
* gui_checks exercises the actual window handlers, rejection of legacy data, viewer close and session end on Linux. The test uses synthetic in-memory pixels.
* viewer_checks creates disposable synthetic sender fixtures in a private directory, initializes Qt with no media first, and exercises the converter and player with the offscreen plugin and dummy audio driver. It compares file hashes before and after and watches for creations, modifications and moves into monitored directories using inotify. HOME, XDG directories, working directory and TMPDIR point into that tree. It does not monitor every system directory or establish physical erasure. Do not substitute personal files.

## Optional NIST ACVP inputs

Download the five public [NIST ACVP example sets](https://github.com/usnistgov/ACVP-Server/tree/3adf0837732eab0f801b387692b2db2166687208/gen-val/json-files) once. The executable checks all five SHA-256 digests. No download happens during build or test.

```sh
set -eu
mkdir -p build-audit/vectors
base=https://raw.githubusercontent.com/usnistgov/ACVP-Server/3adf0837732eab0f801b387692b2db2166687208/gen-val/json-files
for setname in ML-KEM-keyGen-FIPS203 ML-DSA-keyGen-FIPS204 ML-KEM-encapDecap-FIPS203 ML-DSA-sigGen-FIPS204 ML-DSA-sigVer-FIPS204
do
  curl -fsSL "$base/$setname/internalProjection.json" -o "build-audit/vectors/$setname.json"
done
cmake -S . -B build-audit -DBUILD_TESTING=ON -DACVP_DIR="$PWD/build-audit/vectors"
cmake --build build-audit --config Release
ctest --test-dir build-audit -C Release --no-tests=error -V
```

Expect seven tests on Linux with Python 3, FFmpeg, acvp and offscreen Qt, or five on Windows with acvp. To disable the optional target, reconfigure with -DACVP_DIR=.

ML-KEM group 6 cases 96–105 include five modified ciphertexts. Compare all 32 output bytes even for implicit rejection. For ML-DSA, use pure external signatures with empty contexts. Verify sigGen group 5 case 66 and group 17 case 247, then require rejection of sigVer group 5 case 72. The provider also reproduces deterministic signature 66 and ML-KEM encapsulation group 3 cases 51–75, then compares raw public and private keys from both keyGen group 3 sets for cases 51–75. Only test code supplies fixed inputs. The production wrappers use fresh randomness. Never reuse example keys outside tests.

## Session boundaries

session_limits uses a friend test harness to seed a synthetic chat state with disposable keys on loopback. It exercises duplicate delivery, ping replay, size and queue restrictions, retry caching, the final allowed packet, refusal of the next packet and automatic timer-driven shutdown. A synthetic STUN server exercises truncation, transaction mismatch, required attribute failure and a separate forced timeout. The counter is advanced directly to the boundary. The separate session test exercises the real handshake.

## Release build comparison

Run `sh AuditTests/rebuild.sh` on Linux with CMake on PATH. Pass any extra toolchain location arguments after the script name. It creates two distinct temporary build trees from the same checkout with testing disabled, prints both Release executable hashes and compares every byte before cleanup. Host, source path and compiler remain fixed.

## Expected values

* Provider-only block check uses the [FIPS 197 AES-256 example](https://doi.org/10.6028/NIST.FIPS.197) from the original Appendix C.3. ECB is used only to isolate one block for testing.
* HMAC-SHA-512 uses [RFC 4231 §4.2](https://www.rfc-editor.org/rfc/rfc4231#section-4.2). The public random generator must report ready after the application requests 12 bytes.

* SHA-512 uses the [NIST abc example](https://csrc.nist.gov/CSRC/media/Projects/Cryptographic-Standards-and-Guidelines/documents/examples/SHA512.pdf).
* AES-256-GCM uses the zero key, 96-bit zero IV, one zero block, empty AAD and full tag from [OpenSSL 3.5.0 EVP fixtures](https://github.com/openssl/openssl/blob/openssl-3.5.0/test/recipes/30-test_evp_data/evpciph_aes_common.txt). Fixed IVs are fixtures only.
* Recompute the application-specific RFC 5869 vector independently of Carbonatite with Python 3.8+.

```python
import hashlib, hmac
salt = hashlib.sha512(b"context").digest()
prk = hmac.digest(salt, bytes(32), "sha512")
print(hmac.digest(prk, b"CB1 A to B\x01", "sha512")[:32].hex())
```

For the original STUN regression, use the historical audit driver and headers from a912276c76aeed89de64103bbbe2ca88c76003c0 in a disposable checkout. Build once with session.cpp from 9082395 and expect the final mandatory attribute assertion to fail. Restore the matching session.cpp and rebuild for a passing comparison. The newer timing driver requires newer session interfaces.

## Linux privacy and dependency checks

The GUI test injects synthetic signals into a separate build of the production window. It requires the offscreen platform so it never writes to the desktop clipboard. The Linux trace uses strace on the trusted loopback driver and checks explicit IP destinations on sendmsg, sendto, sendmmsg and connect. It fails on unexpected IP addresses or missing sends. It does not inspect payloads or establish process-wide network isolation.

```sh
python3 AuditTests/local_trace.py build-audit/loopback
curl -fsSL https://security-tracker.debian.org/tracker/data/json -o build-audit/tracker.json
python3 AuditTests/debian.py build-audit/Carbonatite build-audit/tracker.json > build-audit/libraries.csv
```

Use only a trusted local Debian 13 build. The inventory uses ldd, dpkg-query and library SHA-256 hashes. Omit the tracker argument to generate just the CSV. The live advisory feed changes. Scan results go to stderr. Exit 2 means records require review when the summary prints. Missing tracker entries are reported separately. A package match alone does not establish impact.

For the 2026-12-27 amd64 snapshot, compare against the updated source versions and independently retest with the matching binaries. The projection leaves the installed inventory unchanged. Run each command separately because the comparison can return 2.

```sh
python3 AuditTests/debian.py build-audit/Carbonatite build-audit/tracker.json AuditTests/debian-updates.txt > build-audit/installed.csv
timeout 180 sh AuditTests/retest.sh build-audit build-audit/vectors
```

The retest uses temporary files, verifies each pinned package digest, version and name, checks library resolution with the extracted loader and runs six drivers (excluding the Python conversion harness). Set DEB_CACHE to a directory of package-name.deb files for offline use if the mirrors rotate. The pins were selected from Debian trixie main (Nov 21) and trixie-security main (Dec 27), using sqv with the Debian archive keyring on InRelease and SHA-256 verification of the amd64 indexes. Refresh from signed metadata for new assessments. These are historical test inputs, not a deployment lockfile.

## Hosted builds and package checks

The [workflow](../.github/workflows/audit.yml) pins actions and the Debian base image by commit or digest. OS and MSYS2 packages still change over time. Record actual versions from the job logs when comparing runs.

On a Windows x64 MSYS2 UCRT64 shell install curl and the mingw-w64-ucrt-x86_64 packages for gcc, cmake, ninja, openssl, SDL2 and qt6-base. Use the five NIST downloads above. Configure with `cmake -S . -B build-audit -G Ninja -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release -DACVP_DIR="$(cygpath -m "$PWD/build-audit/vectors")"` and run the build and CTest commands above. The Linux-only offscreen driver is excluded on Windows.

Run `sh AuditTests/package.sh` from the root with CMake 3.25+ and Ninja. It exercises Release.cmake in a throwaway copy, including the existing Capture.inc.cpp two-peer test. The driver sends synthetic chat and attachment data and captures screenshots of local test sessions. Logs, screenshots and archives stay in the temporary tree, which the script removes on exit. Windows also checks the platform DLL in the zip. The script does not install or publish a release.

## CycloneDX and advisory review

```sh
python3 AuditTests/sbom.py AuditTests/linux-libraries.csv > build-audit/rebuilt.cdx.json
cmp build-audit/rebuilt.cdx.json AuditTests/linux.cdx.json
curl -fsSL https://raw.githubusercontent.com/CycloneDX/specification/1.6/schema/bom-1.6.schema.json -o build-audit/schema.json
echo '3e92dddbc30cf7f6a02b80f0942b1a4cfd4fb1c26f1dfc4310afa9d613cafb93  build-audit/schema.json' | sha256sum -c -
python3 - <<'PY'
import json
from jsonschema import Draft7Validator
with open("build-audit/schema.json") as f:
    validator = Draft7Validator(json.load(f))
with open("build-audit/rebuilt.cdx.json") as f:
    validator.validate(json.load(f))
PY
```

Validation used jsonschema 4.26.0. Replace the CSV with the trusted build's own inventory to generate a new bill of materials. The file hashes describe individual resolved libraries, not entire Debian packages. No dependency graph is inferred. [DependencyReview.md](DependencyReview.md) records the projected package matches and triage priorities.

## Retry behavior

The audit_checks timer cases are deterministic and require no network or sleeps. Run them with the application crypto checks using `ctest --test-dir build-audit -R '^audit_checks$' -V`. The synthetic STUN clock starts at the first request. Nominal send times in milliseconds are 0, 500, 1500, 3500, 7500, 15500 and 31500. The timeout is 39500. The local socket test in session_limits also checks the transmitted request bytes.

For the transfer scheduler, a 600 ms first RTT produces an 1800 ms retransmission timeout. Forced loss cuts the send window to one and doubles the timeout. A retransmitted frame's ACK must not supply an RTT sample. A clean 1000 ms sample then updates the smoothed RTT to 650 ms and the timeout to 1950 ms. The socket suite separately checks cached ciphertext, duplicate ACKs and the initial four-frame limit.

## Current release checks

After building the trusted Debian executable, run `sh AuditTests/check_debian.sh build`. Supply a second argument to use a saved Debian tracker JSON. This wrapper fails on scanner errors and packages below known fixes. Open and undetermined advisories still require human review even if the wrapper exits successfully. See build/advisories.txt, including the tracker digest and missing source records. CI retains the report with its Linux library list and CycloneDX inventory.

The Windows packaging check records staged files in build/windows.csv with SHA-256 and package version. It compares staged DLLs to installed MSYS2 originals before recording ownership. This excludes operating system DLLs and external FFmpeg. The packaged staging directories are disposable. A local Windows run requires the UCRT64 environment in the audit workflow.

After `bash android/build.sh`, inspect the signed package from the repository root with

```sh
python3 AuditTests/android_package.py "$ANDROID_HOME/build-tools/35.0.0" android/out/Carbonatite.apk android/out/bcprov-jdk18on-1.83.jar > android/out/android.cdx.json
```

The package test checks the signature, application identity, SDK range, declared permissions, expected DEX classes, test exclusions, license and dependency input digest. It emits the signed APK hash and pre-shrink Bouncy Castle JAR hash. Android system providers, build tools and emulator components are outside that inventory.

See [Android setup](../android/README.md). Both `bash android/tests/interop.sh build` and `bash android/tests/device.sh` run SecurityChecks. The former checks the transport against Qt on a JVM. The latter installs the actual APK and separate instrumentation on a disposable emulator, using synthetic clipboard data. Avoid using it on a personal phone. Device checks include a simulated activity pause while viewing a photo, a disconnect while a confirmation dialog is visible and inspection of secure window flags. These checks do not measure whether a particular screen recorder can capture the display.

Run `sh AuditTests/history.sh` in a full Git checkout to check locally reachable refs for common private filenames and textual private-key headers. This deliberately prints counts only. It cannot exclude secrets with other names or encodings, tokens, private data embedded in binaries, inaccessible refs, or files in external storage. A clean result is limited to these two checks.

## Desktop connection paths

On Linux x86-64, configure the normal test build with CMake and build the loopback target. Run these commands from the repository root with a trusted local test executable.

```sh
timeout 45 python3 AuditTests/pair.py build/loopback
bash AuditTests/lan.sh build/loopback
```

The first command starts two different processes. It requires two distinct loopback endpoints and checks that each receives authenticated text and a transport acknowledgement. The second creates a disposable internal Docker bridge and a scratch image with just the peer executable and its runtime libraries. It requires different IPv4 addresses before exchanging keys over local pipes. It publishes no host ports. Run only where Docker is available and permitted.

The disposable packaging smoke driver now opens the production chooser and clicks each local mode in a separate execution. It checks text and ephemeral media exchange with another session on the same machine. The LAN smoke run needs an active IPv4 adapter. The separate Docker test covers distinct network stacks. Neither substitutes for a residential router, Wi-Fi access point or firewall test. Follow [field procedures](field.md) for physical devices and different NATs.
