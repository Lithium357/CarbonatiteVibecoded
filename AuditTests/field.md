# Physical device and network evidence

Status is **not run** until a dated result is recorded. Use consenting test participants, dedicated devices you control, synthetic media and disposable chats. Never paste pairing keys, a capture, clipboard contents, IP addresses or transcripts into the public report. Stop if another user's traffic would enter the recording.

Record the candidate SHA, package digest, OS and device model, network type, test ID, observed outcome and outstanding issue. Distinguish a blocked network from an authentication failure. A successful emulator run cannot close these items.

| ID | Procedure | Expected observation |
|---|---|---|
| NET-F1 | On two phones on one isolated Wi-Fi network select same-Wi-Fi mode. Exchange fresh codes through a trusted channel and send unique synthetic text and photos both ways. Inspect only the test app's traffic on the controlled network. | Peer traffic stays local. No application STUN, relay or telemetry. No plaintext message or photo marker in traffic. |
| NET-F2 | Repeat in Internet mode with a desktop peer behind a different residential NAT. Repeat on a phone using cellular data. Record connection outcome, delay, packet loss and endpoint categories without addresses. | Discovery can expose an address to DNS and STUN infrastructure. Conversation packets go directly to the selected peer. A restrictive network may produce a clear failure. |
| NET-F3 | While transferring a photo, switch the phone between test networks, then repeat with the Wi-Fi disconnected. Reopen after timeout. | No silent switch to another peer, stale chat restoration or automatic replay. Record whether messaging continues or a new pairing is required. |
| APP-F1 | On Android 9 and a current device use synthetic text and a timed photo. Try the OS screenshot, screen recorder, app switcher, lock screen and casting. Navigate away during viewing. Repeat with Windows display protection and Linux where available. | Record actual pixels exposed by each surface and whether the viewer closes. Document unsupported capture protection. Do not claim universal prevention. |
| APP-F2 | Check app-specific files, system clipboard history and permitted logs after normal exit, force-stop, restart and reboot. Repeat with a copied key replaced by unrelated text. | Report any retained canary separately by owner, including keyboard or OS. No restored message history or second opening. App cleanup must preserve unrelated text. |
| APP-F3 | Test 10- and 30-second views, replacement of unopened media, screen lock and audio stop with headphones. Confirm that local source photos remain intact. | Record elapsed time, audio tail and any replay. Distinguish source files from receiver state. |
| REL-F1 | On a clean phone verify a candidate signed with the maintainer's stable key, then upgrade in place to the next candidate. | Independently verified fingerprint remains unchanged. Installation succeeds without uninstalling. Temporary alpha keys cannot pass this requirement. |

Any failure stays open until a reproducible retest passes on the affected platform. An inaccessible surface remains unassessed. External cameras and compromised recipients cannot be controlled by the sender.
