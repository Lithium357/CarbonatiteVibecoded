"""Only the test harness creates disposable, synthetic sender files."""
import ctypes
import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tempfile

driver = Path(sys.argv[1]).resolve(strict=True)
with tempfile.TemporaryDirectory() as folder:
    root = Path(folder)
    def fixture(output, *args):
        subprocess.run(["ffmpeg", "-v", "error", "-nostdin", *args,
                        "-metadata", "title=TEST-PRIVATE-METADATA", "-threads", "1",
                        str(root / output)], check=True)
    fixture("photo.png", "-f", "lavfi", "-i", "color=blue:s=128x72", "-frames:v", "1")
    fixture("sound.wav", "-f", "lavfi", "-i", "anullsrc=r=24000:cl=mono", "-t", "0.4")
    fixture("long.wav", "-f", "lavfi", "-i", "anullsrc=r=24000:cl=mono", "-t", "181")
    fixture("clip.mp4", "-f", "lavfi", "-i", "testsrc2=size=128x72:rate=10",
            "-f", "lavfi", "-i", "anullsrc=r=24000:cl=mono", "-t", "0.4",
            "-c:v", "mpeg4", "-c:a", "aac")
    (root / "bad.png").write_bytes(b"not a picture")
    with (root / "large.wav").open("wb") as f:
        f.truncate(32 * 1024 * 1024 + 1)
    assert b"TEST-PRIVATE-METADATA" in (root / "sound.wav").read_bytes()
    def snapshot():
        return {p.relative_to(root): hashlib.sha256(p.read_bytes()).digest()
                for p in root.rglob("*") if p.is_file()}

    env = dict(os.environ, QT_QPA_PLATFORM="offscreen", SDL_AUDIODRIVER="dummy",
               TMPDIR=folder, XDG_CACHE_HOME=folder, HOME=folder, XDG_RUNTIME_DIR=folder,
               XDG_CONFIG_HOME=folder, XDG_DATA_HOME=folder)
    subprocess.run([str(driver), "--baseline"], check=True, env=env, cwd=folder, timeout=10)
    before = snapshot()
    # Detect even transient creations or renames in these directories.
    libc = ctypes.CDLL(None, use_errno=True)
    fd = libc.inotify_init1(os.O_NONBLOCK | os.O_CLOEXEC)
    if fd < 0:
        raise OSError(ctypes.get_errno(), "inotify_init1")
    for directory in [root, *(p for p in root.rglob("*") if p.is_dir())]:
        if libc.inotify_add_watch(fd, os.fsencode(directory), 0x100 | 0x80 | 0x2) < 0:
            raise OSError(ctypes.get_errno(), "inotify_add_watch")
    subprocess.run([str(driver)], check=True, env=env, cwd=folder, timeout=60)
    try:
        events = os.read(fd, 65536)
    except BlockingIOError:
        events = b""
    finally:
        os.close(fd)
    if events:
        raise SystemExit("File creation, move or modification during media playback")
    after = snapshot()
    if after != before:
        raise SystemExit(f"Unexpected changes: {[str(p) for p in before.keys() | after.keys() if before.get(p) != after.get(p)]}")
    print("No persistent files added or changed in monitored directories")
