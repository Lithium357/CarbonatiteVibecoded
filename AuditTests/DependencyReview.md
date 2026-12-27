# Debian package review · 2026-12-27 UTC

This is a triage list for the ten-package update projection in [SelfAudit](../SelfAudit.md). Original library identities are in [linux-libraries.csv](linux-libraries.csv). Projected versions are in [debian-updates.txt](debian-updates.txt). The original host has additional findings. No listed advisory has been dismissed, confirmed exploitable or counted as a Carbonatite defect merely because of a package match.

## Review order

1. Review the 36 records in five source packages behind direct ELF dependencies first. `readelf -d build-audit/Carbonatite` showed Qt Core, GUI, Widgets and Network, libcrypto, libGL, SDL2, libstdc++, libgcc_s and libc. A source package may also build unrelated components. Recheck the actual distributed libraries with Debian security updates before release.
2. Review the 157 records from 25 other loader dependencies with the distribution and Qt plugin owners. Of those, two rtmpdump records are undetermined. All other listed records were open. The inventory misses libraries loaded later by desktop, image and network plugins. Restrict conclusions to this build.
3. Track the 13 source packages without tracker entries separately. Absence of tracker records is not security evidence.

### Application-level scope

* OpenSSL's three records concern certificate-chain validation, EVP_EncodeBlock and DTLS. The reviewed CB1 path uses DER public keys, Qt base64url and an application protocol over QUdpSocket. No direct use of those three features was observed. The process can still load libraries using other OpenSSL features.
* Qt's records include GUI platform integration, graphics, CBOR, XML and HTTP. The receiver presents fixed-size RGB and PCM buffers. No incoming file is passed to an external decoder. The sender runs FFmpeg separately, so its executable, plugins and libraries require independent provenance and update checks. Review native desktop plugins and dialogs separately before deciding applicability. The offscreen run cannot clear X11-specific concerns.
* Keep glibc and C++ runtime updates in scope even where the application does not name an affected API. Public discovery uses OS name resolution through Qt. Keep graphics updates in scope for native window rendering. No transitive call graph was verified.

* SDL2 supplies audio output. The media build adds 28 loader-resolved files and 30 unresolved advisory records to the earlier Debian projection. Review audio and graphics backends, including libraries opened after startup.

## Snapshot

Recreate with the projected scan in [README](README.md). The Debian feed is mutable. Record the feed digest and source versions alongside new results. For each match review affected binary packages, configuration, vendor status and shipped versions, then document mitigation and retest. The identifiers below preserve the original comparison even after the feed changes.

| Debian source | Linkage | Count | Tracker identifiers |
|---|---|---:|---|
| [alsa-lib](https://security-tracker.debian.org/tracker/source-package/alsa-lib) | Indirect | 4 | CVE-2026-56109, CVE-2026-90781, CVE-2026-96674, CVE-2026-96675 |
| [bzip2](https://security-tracker.debian.org/tracker/source-package/bzip2) | Indirect | 1 | CVE-2026-42250 |
| [curl](https://security-tracker.debian.org/tracker/source-package/curl) | Indirect | 52 | CVE-2025-10966, CVE-2025-14017, CVE-2025-15079, CVE-2025-15224, CVE-2026-10536, CVE-2026-107928, CVE-2026-107929, CVE-2026-111480, CVE-2026-111481, CVE-2026-111482, CVE-2026-111878, CVE-2026-111950, CVE-2026-111951, CVE-2026-111952, CVE-2026-111954, CVE-2026-115528, CVE-2026-11856, CVE-2026-12064, CVE-2026-124333, CVE-2026-124334, CVE-2026-124335, CVE-2026-125700, CVE-2026-13608, CVE-2026-18924, CVE-2026-19931, CVE-2026-80229, CVE-2026-80230, CVE-2026-80255, CVE-2026-82208, CVE-2026-82209, CVE-2026-8458, CVE-2026-86409, CVE-2026-86410, CVE-2026-86414, CVE-2026-87862, CVE-2026-87863, CVE-2026-87864, CVE-2026-87865, CVE-2026-87866, CVE-2026-8926, CVE-2026-8932, CVE-2026-9079, CVE-2026-9080, CVE-2026-92386, CVE-2026-92387, CVE-2026-92388, CVE-2026-92389, CVE-2026-92390, CVE-2026-92391, CVE-2026-94266, CVE-2026-9545, CVE-2026-9547 |
| [cyrus-sasl2](https://security-tracker.debian.org/tracker/source-package/cyrus-sasl2) | Indirect | 2 | CVE-2026-107161, CVE-2026-129483 |
| [dbus](https://security-tracker.debian.org/tracker/source-package/dbus) | Indirect | 1 | TEMP-1153844-83400A |
| [duktape](https://security-tracker.debian.org/tracker/source-package/duktape) | Indirect | 1 | CVE-2026-12216 |
| [expat](https://security-tracker.debian.org/tracker/source-package/expat) | Indirect | 13 | CVE-2025-66382, CVE-2026-113351, CVE-2026-115506, CVE-2026-117610, CVE-2026-118370, CVE-2026-124317, CVE-2026-128241, CVE-2026-134703, CVE-2026-137951, CVE-2026-137992, CVE-2026-139881, CVE-2026-141595, CVE-2026-141596 |
| [flac](https://security-tracker.debian.org/tracker/source-package/flac) | Indirect | 3 | CVE-2026-132199, CVE-2026-132857, CVE-2026-137081 |
| [gcc-14](https://security-tracker.debian.org/tracker/source-package/gcc-14) | Direct | 7 | CVE-2026-102010, CVE-2026-114690, CVE-2026-114691, CVE-2026-115455, CVE-2026-115456, CVE-2026-125709, CVE-2026-95619 |
| [glib2.0](https://security-tracker.debian.org/tracker/source-package/glib2.0) | Indirect | 6 | CVE-2012-0039, CVE-2026-113626, CVE-2026-139844, CVE-2026-140063, CVE-2026-140124, CVE-2026-86469 |
| [glibc](https://security-tracker.debian.org/tracker/source-package/glibc) | Direct | 11 | CVE-2010-4756, CVE-2018-20796, CVE-2019-1010022, CVE-2019-1010023, CVE-2019-1010024, CVE-2019-1010025, CVE-2019-9192, CVE-2026-145112, CVE-2026-146837, CVE-2026-146838, CVE-2026-148716 |
| [gnutls28](https://security-tracker.debian.org/tracker/source-package/gnutls28) | Indirect | 9 | CVE-2011-3389, CVE-2026-127039, CVE-2026-127040, CVE-2026-127231, CVE-2026-67693, CVE-2026-88647, CVE-2026-88648, CVE-2026-95184, CVE-2026-95210 |
| [icu](https://security-tracker.debian.org/tracker/source-package/icu) | Indirect | 1 | CVE-2026-137326 |
| [krb5](https://security-tracker.debian.org/tracker/source-package/krb5) | Indirect | 13 | CVE-2018-5709, CVE-2024-26458, CVE-2024-26461, CVE-2026-107708, CVE-2026-107778, CVE-2026-131917, CVE-2026-131918, CVE-2026-137717, CVE-2026-138338, CVE-2026-144713, CVE-2026-144714, CVE-2026-144715, CVE-2026-144716 |
| [libglvnd](https://security-tracker.debian.org/tracker/source-package/libglvnd) | Direct | 1 | CVE-2023-45924 |
| [libpng1.6](https://security-tracker.debian.org/tracker/source-package/libpng1.6) | Indirect | 2 | CVE-2021-4214, CVE-2026-3713 |
| [libproxy](https://security-tracker.debian.org/tracker/source-package/libproxy) | Indirect | 1 | CVE-2026-140039 |
| [libsndfile](https://security-tracker.debian.org/tracker/source-package/libsndfile) | Indirect | 7 | CVE-2024-50613, CVE-2026-109828, CVE-2026-159355, CVE-2026-159356, CVE-2026-37555, CVE-2026-88372, CVE-2026-88386 |
| [libvorbis](https://security-tracker.debian.org/tracker/source-package/libvorbis) | Indirect | 2 | CVE-2026-137078, CVE-2026-137079 |
| [libx11](https://security-tracker.debian.org/tracker/source-package/libx11) | Indirect | 4 | CVE-2026-88806, CVE-2026-94283, CVE-2026-94284, CVE-2026-94285 |
| [libxi](https://security-tracker.debian.org/tracker/source-package/libxi) | Indirect | 9 | CVE-2026-109089, CVE-2026-109090, CVE-2026-93541, CVE-2026-93542, CVE-2026-93543, CVE-2026-93544, CVE-2026-93545, CVE-2026-94281, CVE-2026-94282 |
| [libxrender](https://security-tracker.debian.org/tracker/source-package/libxrender) | Indirect | 1 | CVE-2026-88807 |
| [mesa](https://security-tracker.debian.org/tracker/source-package/mesa) | Indirect | 4 | CVE-2023-45913, CVE-2023-45919, CVE-2023-45922, CVE-2023-45931 |
| [openldap](https://security-tracker.debian.org/tracker/source-package/openldap) | Indirect | 5 | CVE-2015-3276, CVE-2017-14159, CVE-2017-17740, CVE-2020-15719, CVE-2026-22185 |
| [openssl](https://security-tracker.debian.org/tracker/source-package/openssl) | Direct | 3 | CVE-2026-120664, CVE-2026-121481, CVE-2026-95690 |
| [p11-kit](https://security-tracker.debian.org/tracker/source-package/p11-kit) | Indirect | 2 | CVE-2026-13757, CVE-2026-18938 |
| [qt6-base](https://security-tracker.debian.org/tracker/source-package/qt6-base) | Direct | 14 | CVE-2023-45935, CVE-2026-105923, CVE-2026-105924, CVE-2026-105946, CVE-2026-107157, CVE-2026-116337, CVE-2026-131915, CVE-2026-15037, CVE-2026-16762, CVE-2026-19248, CVE-2026-76151, CVE-2026-78253, CVE-2026-82292, CVE-2026-96432 |
| [rtmpdump](https://security-tracker.debian.org/tracker/source-package/rtmpdump) | Indirect | 2 | CVE-2026-112060, CVE-2026-112061 |
| [systemd](https://security-tracker.debian.org/tracker/source-package/systemd) | Indirect | 6 | CVE-2013-4392, CVE-2023-31437, CVE-2023-31438, CVE-2023-31439, CVE-2026-15059, CVE-2026-16742 |
| [util-linux](https://security-tracker.debian.org/tracker/source-package/util-linux) | Indirect | 6 | CVE-2022-0563, CVE-2026-3184, CVE-2026-76642, CVE-2026-78408, CVE-2026-78409, CVE-2026-78410 |

No tracker entries for double-conversion, keyutils, libasyncns, libb2, libdecor-0, libdrm, libogg, libpsl, libselinux, libunistring, libxau, libxss, nghttp3.
