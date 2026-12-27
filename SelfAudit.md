# Carbonatite CB1 security self-audit

**2026-12-27 UTC · First-party assessment · 311b7f387458b3dec04954326fafa974411f6774**

Four CTest targets passed on Debian Linux x86-64 with GCC 14.2.0, Qt 6.8.2 and OpenSSL 3.5.7. **No full standard has been established.** Pass below applies only to the named behavior and inputs. This voluntary assessment provides no independent verification, ISO or Common Criteria certification, or FIPS 140-3 validation.

[Reproduction instructions](AuditTests/README.md) · [Audit checks](https://github.com/Lithium357/CarbonatiteVibecoded/blob/311b7f387458b3dec04954326fafa974411f6774/AuditTests/audit.cpp) · [Session checks](https://github.com/Lithium357/CarbonatiteVibecoded/blob/311b7f387458b3dec04954326fafa974411f6774/tests.cpp) · [CTest registration](https://github.com/Lithium357/CarbonatiteVibecoded/blob/311b7f387458b3dec04954326fafa974411f6774/CMakeLists.txt)

Built the Qt app and tests with CMake 3.31.6 and ran CTest with the optional [NIST ACVP driver](https://github.com/Lithium357/CarbonatiteVibecoded/blob/311b7f387458b3dec04954326fafa974411f6774/AuditTests/acvp.cpp) enabled. All four passed. GUI behavior, packaged builds, Windows 11 x64 and public networks were outside this run. A sandbox blocking UDP initially prevented the session test from binding. It passed with local UDP permitted.

## Evidence

| Reference and scope | Result | Production path and observation |
|---|---|---|
| FIPS 180-4 §6.4 SHA-512 | Pass for abc | [hash](https://github.com/Lithium357/CarbonatiteVibecoded/blob/311b7f387458b3dec04954326fafa974411f6774/crypto.cpp) matched all 64 expected bytes. |
| RFC 5869 §§2.2–2.3 HKDF-SHA-512 | Pass for one extract and single-block expand | [derive](https://github.com/Lithium357/CarbonatiteVibecoded/blob/311b7f387458b3dec04954326fafa974411f6774/crypto.cpp) matched 32 independently computed bytes. Changing the direction label changed the output. |
| SP 800-38D (2007) §§7.1–7.2 AES-256-GCM | Pass for one vector and rejection cases | [seal/open](https://github.com/Lithium357/CarbonatiteVibecoded/blob/311b7f387458b3dec04954326fafa974411f6774/crypto.cpp) matched IV, ciphertext and 128-bit tag. Recovered plaintext matched. Rejected wrong key, all 44 strict prefixes, one bit change at each byte position and an 11-byte encryption IV. |
| FIPS 203 (2024) §7 ML-KEM-1024 | Partial | [encapsulate/decapsulate](https://github.com/Lithium357/CarbonatiteVibecoded/blob/311b7f387458b3dec04954326fafa974411f6774/crypto.cpp) agreed on 32 bytes with a 1,568-byte ciphertext. A changed ciphertext produced a different secret. NIST ACVP group 6 cases 96–105 matched all ten expected decapsulation outputs including five implicit rejection secrets. |
| FIPS 204 (2024) §5 ML-DSA-87 | Partial | [sign/verify](https://github.com/Lithium357/CarbonatiteVibecoded/blob/311b7f387458b3dec04954326fafa974411f6774/crypto.cpp) accepted a 4,627-byte signature and rejected a changed message and trailing public-key bytes. Verified NIST sigGen cases 66 and 247 and rejected sigVer case 72. Signing and key generation lack independent known-answer checks. |
| RFC 8489 §§6.3.3, 14.2 | Pass for IPv4 decoding and response discard, partial transaction handling | [mappedAddress](https://github.com/Lithium357/CarbonatiteVibecoded/blob/311b7f387458b3dec04954326fafa974411f6774/session.cpp) decoded 127.0.0.1 port 1, skipped optional attributes, rejected truncations, mismatched transaction ID and unknown required attribute. Discovery still waits for retry or timeout on discard. |
| CB1 local session | Pass for tested exchange | [Session](https://github.com/Lithium357/CarbonatiteVibecoded/blob/311b7f387458b3dec04954326fafa974411f6774/session.cpp) delivered 256 KiB of random file data and reverse text with two acknowledgments. Self and malformed codes failed. A changed peer fingerprint caused authentication failure before connection. |

**Key use policy KEY-01.** [Session boundary checks](https://github.com/Lithium357/CarbonatiteVibecoded/blob/311b7f387458b3dec04954326fafa974411f6774/AuditTests/session_limits.cpp) failed on the previous unbounded sender and passed after adding a local ceiling of 2²⁴ encryptions per transmit key. Packet 16,777,216 succeeds and the next call throws before encryption. This includes control packets. Long sessions must reconnect with new codes. This conservative project choice is not a mandated NIST value or proof of a complete usage budget. The test sets the counter near the boundary and calls stop explicitly.

The same synthetic chat test confirmed duplicate data was delivered once, a duplicate ping did not extend the deadline, a retry preserved the cached packet and counter, and empty, oversized and busy sends failed. Explicit stop zeroed both 32-byte traffic key arrays and cleared the tested queues. This does not measure memory outside those arrays.

**Fixed finding STUN-01.** On [9082395](https://github.com/Lithium357/CarbonatiteVibecoded/blob/9082395c855ba0608915ece44845a612ece183e2/session.cpp), a response containing unknown required attribute 0x20ff returned an endpoint. The new assertion failed. The [fix](https://github.com/Lithium357/CarbonatiteVibecoded/commit/2b60ee62f391c9a28198d553272cc36cfa7a1b77) discards unsupported required attributes and retains the first supported mapping. Both programs passed after rebuilding. Duplicate mapping precedence was reviewed only.

## Protocol and trust boundary

[Session implementation](https://github.com/Lithium357/CarbonatiteVibecoded/blob/311b7f387458b3dec04954326fafa974411f6774/session.cpp) and [state](https://github.com/Lithium357/CarbonatiteVibecoded/blob/311b7f387458b3dec04954326fafa974411f6774/session.h) define CB1. The 98-character address is CB1- plus unpadded base64url of IPv4, big-endian UDP port and SHA-512 of the ephemeral DER public key. Exchange the complete codes over an authenticated channel. Someone able to substitute both codes can substitute identities. The app does not establish a persistent human identity.

The lower binary address sends an ephemeral KEM public key. The other sends the encapsulation ciphertext. Each signs the ordered address context and its body, with the prior flight hash included for the reply. Both flight hashes feed directional key derivation. An authenticated R packet confirms possession before chat. GCM IVs combine CB1, packet kind and a big-endian 64-bit counter. Retries reuse stored data frames. Sequence numbers bound reordering to 32 chunks. Stop releases keys and cleans selected buffers. Ephemeral keys limit retained state subject to successful disposal. Forward secrecy, complete erasure and post-compromise security remain unproven.

Network observers can see endpoints, packet sizes and timing. DNS and Cloudflare STUN expose discovery metadata. STUN is unauthenticated. A false mapping or restrictive NAT can prevent direct UDP pairing. No relay fallback appears in this path. Local mode binds loopback and skips discovery. Encryption provides no anonymity. A peer can save plaintext. [The UI](https://github.com/Lithium357/CarbonatiteVibecoded/blob/311b7f387458b3dec04954326fafa974411f6774/main.cpp) uses the system clipboard and user-selected files. Clipboard history, Qt copies, swap and saved files can persist.

## Remaining work by roadmap phase

These local tracking IDs identify open evidence gaps. Reassess on security changes and each release, pin a fresh commit and record failures before updating claims. Publication transitions and errata have not been exhaustively verified.

* **A1 · Partial.** RFC 3552, 6973 and 9416 informed the threat notes. Complete an identifier and privacy inventory, including packet captures and OS retention. ISO 29100 deferred.
* **A2 · Not assessed independently.** FIPS 197 AES and FIPS 198-1 / SP 800-224 HMAC are exercised indirectly. Check current transition guidance including SP 800-131A, provider provenance and additional independent key generation, encapsulation and signing vectors.
* **A3 · Partial.** SP 800-38D §8 has a tested local transmit cap. Assess aggregate usage, failed decryptions, automatic shutdown, loss and restart behavior. SP 800-227, 800-57 Part 1, 800-133 Rev. 2, 800-90A/B/C and RFC 4086 remain unassessed. RAND_bytes use alone cannot establish entropy quality. ISO 11770 and 9798 deferred.
* **A4 · Not assessed.** Check RFC 8085 congestion behavior, STUN transaction failures, media and size limits, logging, cleanup and resource use. No broad CWE or CERT review. ICE (RFC 8445), MASVS/MASTG and ASVS are N/A to this direct desktop UDP scope.
* **A5 · Not assessed.** CTest registration alone cannot establish SSDF (SP 800-218), Scorecard, SLSA or ISO 29147/30111 coverage. Verify CI enforcement, disclosure channels, dependency scans, SBOM, release signatures and reproducibility.
* **A6 · Deferred.** ISO/IEC 15408, 18045, 19790, 24759, 27001 and 27002 and FIPS 140-3 require separate evaluation scopes.
