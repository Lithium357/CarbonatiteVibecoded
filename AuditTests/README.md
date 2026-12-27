# Reproduce the CB1 assessment

In a fresh checkout of a912276c76aeed89de64103bbbe2ca88c76003c0 use CMake 3.21+, C++20, Qt 6.4+ Widgets and Network, and OpenSSL 3.5+ with ML-KEM and ML-DSA enabled. Allow IPv4 loopback UDP. No STUN server or user data is needed.

```sh
cmake -S . -B build-audit -DBUILD_TESTING=ON
cmake --build build-audit --config Release --target audit_checks loopback
ctest --test-dir build-audit -C Release --no-tests=error -V
```

Expect both audit_checks and session to exit 0. The authentication failure printed in the second session is intentional. A bind error invalidates the run. Both tests use fatal checks even in Release.

The recorded run used these equivalent manual steps on Debian amd64 with Qt development packages extracted under ./qt and runtime libraries installed. Run from the root in a clean directory.

```sh
set -eu
q=$PWD/qt/usr/include/x86_64-linux-gnu/qt6
qt/usr/lib/qt6/libexec/moc -I$q -I$q/QtCore session.h -o moc.cpp
g++ -std=c++20 -fPIC -I. -I$q -I$q/QtCore -I$q/QtNetwork -c crypto.cpp session.cpp moc.cpp tests.cpp && g++ crypto.o session.o moc.o tests.o -l:libQt6Network.so.6 -l:libQt6Core.so.6 -lcrypto -o loop
g++ -std=c++20 -fPIC -I. -I$q -I$q/QtCore -I$q/QtNetwork AuditTests/audit.cpp crypto.o session.o moc.o -l:libQt6Network.so.6 -l:libQt6Core.so.6 -lcrypto -o audit && ./audit
timeout 20 ./loop
```

Debian qt6-base-dev and qt6-base-dev-tools version 6.8.2+dfsg-9+deb13u2 had observed SHA-256 digests 63660073c1f113ea2e9370ebf4cb0cbf198195093e4520f958783e20eac163f2 and 7f2b2e72d3f42d08bdc132b53d661ca86723895d797ff9c44c28987e49398f4c respectively. These identify inputs, without attesting provenance.

## Expected values

* SHA-512 uses the [NIST abc example](https://csrc.nist.gov/CSRC/media/Projects/Cryptographic-Standards-and-Guidelines/documents/examples/SHA512.pdf).
* AES-256-GCM uses the zero key, 96-bit zero IV, one zero block, empty AAD and full tag from [OpenSSL 3.5.0 EVP fixtures](https://github.com/openssl/openssl/blob/openssl-3.5.0/test/recipes/30-test_evp_data/evpciph_aes_common.txt). Fixed IVs are fixtures only.
* Recompute the application-specific RFC 5869 vector independently of Carbonatite with Python 3.8+.

```python
import hashlib, hmac
salt = hashlib.sha512(b"context").digest()
prk = hmac.digest(salt, bytes(32), "sha512")
print(hmac.digest(prk, b"CB1 A to B\x01", "sha512")[:32].hex())
```

For the STUN regression, compile the same audit driver with session.cpp from 9082395. Only the final mandatory attribute assertion should fail. Restore the pinned version and rebuild. Never ship the old object.
