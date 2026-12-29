# Carbonatite desktop 0.2.0 alpha 1

**Windows x64** — Download Carbonatite-Windows11-x64.zip and use Extract All. Open Carbonatite.exe inside the extracted folder. Keep the DLLs and platforms folder alongside it. Run the same executable twice for two windows. The Windows build is unsigned.

**Debian 13 x86-64** — Install the Qt 6 Widgets and Network runtime, Qt platform plugins, SDL2 and OpenSSL 3.5. Extract Carbonatite-Linux-x64.tar.gz and run ./Carbonatite-Linux-x64/Carbonatite. This is a dynamically linked build.

Both platforms use FFmpeg 7 or newer on PATH to send media. Plain text works without FFmpeg.

## Pairing

1. Start both copies. Choose the same option on both before copying keys.
   * **This computer** pairs two windows on one machine. Each uses a different port on 127.0.0.1. No Wi-Fi is needed. You can also launch both copies with --local.
   * **Same Wi-Fi / LAN** pairs devices on the same IPv4 subnet. Select the adapter attached to the shared network on each machine. Ethernet and Wi-Fi work together on a shared LAN. Avoid virtual or VPN adapters unless they are the intended network. On Android enable Same Wi-Fi only before creating a key.
   * **Internet** uses Cloudflare STUN to discover the public IPv4 address. You can also launch with --internet. Direct UDP is required. Some routers and mobile carriers block this. There is no relay.
2. Exchange the two fresh CB1 keys privately through a trusted channel. Paste the other person's key in each window. Click Connect directly in **both** windows within 30 seconds.
3. Leave both open. Changing modes, ending the chat or starting again requires new keys. The session clears its chat on disconnect. A key reveals your selected endpoint to its recipient.

If LAN times out, verify the adapter choices and use a trusted network that permits devices to communicate. Guest Wi-Fi can isolate clients. On Windows check that Carbonatite is allowed on the trusted private network. Leave the firewall enabled. No port forwarding is needed for local pairing.

## Scope

This prerelease changes address selection and preserves the CB1 handshake. It has no independent security review. Release SHA256SUMS checks file integrity. These files have no permanent publisher signature. Keep OS dependencies updated. See SelfAudit.md for limits of earlier security checks.
