# Carbonatite for Android

Download **Carbonatite.apk** from [GitHub Releases](https://github.com/Lithium357/CarbonatiteVibecoded/releases). Android 9 or newer is required. Open the APK and approve installation for the app you opened it from. You can turn that permission back off afterward. The alpha uses a temporary signing key, so a later build may require uninstalling this one first.

## Start a chat

1. Open Carbonatite on both devices. If both phones are on the same Wi-Fi, enable **Same Wi-Fi only** on both before creating keys. Otherwise leave it off, including when connecting to the Qt desktop app in Internet mode.
2. Both people tap **Create my key**, then **Copy my key**. Exchange the two keys privately through a channel where you already know each other's identity. Each key includes an IP address and UDP port.
3. Paste the other person's key and tap **Connect** on both devices. Keep the app open. You can send text and use **+** to send a photo. Android can also play incoming audio and video from the desktop client.
4. Use the back arrow to end the conversation. Both peers lose their chat history on disconnect. Start again with new keys.

There is no SMS, account, offline inbox, or relay. Internet mode uses Cloudflare STUN for IPv4 address discovery. Some mobile networks, routers and guest Wi-Fi networks block direct UDP. Try a shared Wi-Fi network without client isolation if setup times out.

## Limits and privacy

This is an experimental port. The desktop self-audit does not establish Android assurance. Delivery indicates receipt by the peer transport. The app keeps up to 200 chat bubbles in memory. Only the latest unopened attachment remains available. Opening starts the viewing timer. Leaving the viewer or backgrounding the app closes open media. Incoming media uses the fixed RGB and PCM formats documented in [EphemeralMedia.md](../EphemeralMedia.md). Outbound photos are decoded locally and fitted to a 1024 × 768 canvas. The sender's original remains in place.

The app requests secure display surfaces, excludes the chat from autofill and requests no personalized keyboard learning. System keyboards, clipboard managers, cloud document providers, operating system memory, external cameras and modified recipients are outside its control. Memory cleanup is best effort. Do not rely on guaranteed deletion or capture prevention.

## Build and reproduce checks

Use Linux with JDK 21, curl, zip, the Android SDK platform 35 and Build Tools 35.0.0. Set ANDROID_HOME to the SDK root. From the repository root run

```sh
bash android/build.sh
```

This checks the pinned Bouncy Castle 1.83 digest, builds and signs android/out/Carbonatite.apk, verifies the signature and prints its SHA-256. Keep android/out/test.p12 private and local. This test keystore is unsuitable for production.

* On a clean Android 15 emulator with adb on PATH, run `bash android/tests/device.sh`. This installs the APK and a separate instrumentation package. It checks packaged app flags, draft and clipboard cleanup, dialog protection and photo disposal on pause. It exercises the chat UI with a loopback session, checks the secure window flag, receives text, sends a reply, waits for acknowledgement and checks disconnect cleanup.
* On Linux with the Qt and OpenSSL 3.5 development packages and pkg-config, run `cmake -S . -B build && cmake --build build --target protocol`, then `bash android/tests/interop.sh build`. This uses the same Java transport on the JVM with a real Qt peer in both roles, checking STUN parsing, Unicode text and encrypted audio.
* Neither test exercises carrier NAT traversal. Before wider deployment test real phones, background changes, audio output, display capture behavior and photo selection across supported versions.

## Check a download

Download Carbonatite.apk, android.cdx.json and SHA256SUMS from the same alpha 2 release. On Linux with the Android SDK, run these commands in that directory.

```sh
sha256sum -c SHA256SUMS
"$ANDROID_HOME/build-tools/35.0.0/apksigner" verify --verbose --print-certs Carbonatite.apk
```

This checks the file hashes and Android signature. Compare the reported certificate SHA-256 against an independently trusted fingerprint if available. The test certificate changes between CI jobs. Rebuilding twice in the same checkout with the same local test key checks local repeatability only.
