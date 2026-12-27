# Private media in CB1

**Experimental. No independent audit.** View-once is a rule for cooperating apps. Anyone who can see or hear the content can record it. Verify both address codes over a trusted channel before sending anything sensitive.

## Using it

Both people need a build with this feature. Pick **View once**, **10 seconds**, or **30 seconds** in chat, then **Send media**. The sender reads the original without modifying it. Conversion removes container metadata automatically. The receiver gets a single **Open** button. Opening starts the clock and consumes the opportunity, including when playback fails. Closing, hiding or minimizing the viewer, reaching the time limit, finishing playback, receiving a valid replacement, or ending the session discards the current item. Unopened media stays available until replacement or session end. An untimed still can stay visible indefinitely during that session.

The recipient has no media save, export, copy, drag or replay control. Neither app sends an open receipt. A delivery ACK means the transport accepted data. It does not prove that the recipient supports this feature or viewed or deleted the content. Older builds cannot render the envelope. The new UI rejects legacy file attachments. Text and the CB1 handshake are unchanged.

### Supported inputs and costs

The sender needs a trusted **FFmpeg 7+** build on PATH with the fd input protocol and the required codecs. The release archives do not bundle FFmpeg. The receiver does not use FFmpeg. Builds link SDL2 for audio output. Limit each source file to 32 MiB.

| Sender input | Converted content | Limit |
|---|---|---|
| PNG or JPEG | 1024 × 768 RGB image, fitted with padding | One still |
| MP4, MOV or WebM | 320 × 180 RGB at 10 frames/s, optionally with audio | 180 frames, about 18 s |
| WAV, MP3, FLAC or Ogg | Mono 24 kHz signed 16-bit little-endian PCM | 180 s |

The sender decodes to pixels and PCM, discarding filenames, EXIF, GPS tags, device identifiers, container tags and secondary streams. Text visible in an image, voices, watermarks and other content can still identify people. Audio is padded to 100 ms boundaries. A clip's sound is trimmed or padded to the video length. Clips with no decoded audio may arrive silent. Unsupported codecs and files exceeding conversion limits may fail. Raw frames can cost much more bandwidth than the original. A full 18-second clip with sound takes about 30.5 MiB. Playback starts after the complete encrypted transfer. Audio requires a working output device. Timing can vary under load.

## Protocol and lifecycle

* The existing signed ML-DSA-87 handshake and ML-KEM-1024 shared secret are unchanged. HKDF-SHA-512 derives distinct directional media roots under labels `CB1 media A to B` and `CB1 media B to A`. These are separate from the CB1 AES-256-GCM packet keys. The parameter sets have NIST security category 5. The overall protocol has no such validation.
* The CB1 file payload starts with a 48-byte header. It contains the 16 ASCII bytes `CB1-EPHEMERAL-01`, a big-endian 64-bit increasing item ID, four bytes for kind (1 image, 2 clip, 3 sound), seconds (0, 10 or 30), audio flag and reserved zero, a big-endian 32-bit chunk count and 16 random bytes. HKDF derives the item key from the directional root with SHA-512 of the entire header as salt and `CB1 ephemeral media v1` as info. Changing any field changes the key.
* Each inner AES-256-GCM record has a 12-byte IV (item ID and big-endian 32-bit record index), ciphertext and a full 16-byte tag. The first record, index zero, encrypts the SHA-512 digest of all following records in wire order. Data indices begin at one. Each data record contains the specified raw pixels, then 4,800 PCM bytes if audio is present. A still has one record. Clip and audio records cover 100 ms each. No media key is transmitted. Retries resend the stored encrypted packets.
* The receiver checks header bounds, exact lengths, increasing IDs, the manifest and expected IVs before replacing the current item. Playback authenticates each data record before presenting it. The session stores received media ciphertext in memory. The viewer decrypts one record at a time. No peer-provided codec or filename reaches a file or media loader. The original CB1 file API remains available to protocol tests and is not a UI export path.
* The viewer clears its own frame and audio queue on teardown, and releases the dedicated item key page. Secrets are explicitly cleansed. Windows uses VirtualLock and Unix uses mlock. Failure is logged without the content and shown in the viewer. Linux also attempts MADV_DONTDUMP on the page and lowers the application core limit. The other session secrets are not on these locked pages. An item root remains until session end. A compromised client that retains the root and envelope can rederive the key.

## Decoder and platform review

Only the sender opens a selected file. A separate FFmpeg process receives its input through a read-only descriptor. The app specifies the demuxer, restricts input protocols to fd, omits metadata and subtitle tracks, and bounds output, dimensions, allocation requests, threads and elapsed conversion time. The source pixel limit is 16,777,216 per image or video frame. A 64 MiB single-allocation limit is not a total memory limit. Linux additionally disables privilege gain and regular file growth in the converter, caps its address space at 1.5 GiB and CPU time at 20 seconds, and suppresses core files. On Unix with Qt 6.6+ the child closes extra descriptors. The converter receives no application keys in arguments or input. This is process separation under the user's account, **not a complete sandbox**. A restricted Windows AppContainer or Linux sandbox with an allowlisted runtime and no network would require separate packaging, permissions and codec compatibility work. Use trusted, updated binaries and trusted local source files.

The app requests [Windows display affinity](https://learn.microsoft.com/windows/win32/api/winuser/nf-winuser-setwindowdisplayaffinity) on its owned main and viewer windows on Windows 10 build 19041 or later. It checks the setter and reads back the flag. A failed or unsupported request leaves viewing available with a warning. It cannot block every capture path. Linux has no equivalent enabled here. Native file pickers, desktop previews, accessibility tools and other processes are outside this control.

Qt draws a CPU-backed image into a normal window. [Direct3D content protection](https://learn.microsoft.com/windows/win32/api/d3d11/nf-d3d11-id3d11videodevice-getcontentprotectioncaps) would require capability checks for the adapter and decoder profile, protected resources, and a compatible presentation path end to end. An ordinary QWidget backing store does not provide that path. No protected GPU or custom GPU encryption is claimed. Integrated graphics does not change that limitation.

There is no Android or iOS target in this repository. An Android port should apply [FLAG_SECURE](https://developer.android.com/security/fraud-prevention/activities) before displaying sensitive surfaces and test recent-app thumbnails, screenshots, recording and casting on each supported OS/device. An iOS port should cover content before background snapshots and react to scene capture-state changes. iOS has no general screenshot prevention API. Neither mobile behavior was implemented or tested.

## Residual risks and manual verification

CB1 authenticated encryption protects network content under its handshake and code-verification assumptions. Peer IPs, lengths and timing remain observable. The app creates no received-media file or thumbnail cache. File pickers may remember sender paths. The sender holds decoded buffers during conversion. Qt, SDL, FFmpeg, kernel pipes, drivers, audio devices, graphics surfaces, the compositor, paging, hibernation, crash reporters and system dumps can retain copies. Linux piped crash reporting may ignore core limits. Windows Error Reporting and administrative dumps are not disabled. No guarantee of RAM-only residency or forensic erasure is made. Modified clients, external cameras, privileged readers and compromised devices remain out of scope.

For a manual Windows check use only synthetic media. Test both visible windows with Snipping Tool, Windows Graphics Capture and the supported recording tools on the target Windows build. Record the OS build, GPU, driver, affinity status, actual output and recent-app previews. Check close, minimize, replacement, timeout and disconnect. Repeat with a real audio device and verify playback stops. These physical-device and capture results remain unverified. See [AuditTests](AuditTests/README.md) for automated evidence.
