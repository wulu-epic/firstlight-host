#!/usr/bin/env python
"""Generate tests/fixtures/tiny_splash.h264 - a SYNTHETIC 3-frame H.264
fixture for the media decode tests (no game data).

Frames: 32x32 pure red, green, blue (RGB24), encoded at 10 fps with
libx264 (all-intra, no B-frames) into a raw Annex-B elementary stream -
the same shape as the game's .bsf files.  Generation needs any local
ffmpeg with libx264 (dev-time only; the committed .264 is the fixture).

Usage: python tests/fixtures/make_media_fixture.py
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "tiny_splash.h264")

W = H = 32
COLORS = [(255, 0, 0), (0, 255, 0), (0, 0, 255)]  # red, green, blue


def main() -> int:
    raw = b"".join(bytes(c) * (W * H) for c in COLORS)
    cmd = [
        "ffmpeg", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24",
        "-s", f"{W}x{H}", "-r", "10", "-i", "-",
        "-c:v", "libx264", "-preset", "veryfast", "-pix_fmt", "yuv420p",
        "-bf", "0", "-x264-params", "keyint=3:min-keyint=3:scenecut=0",
        OUT,
    ]
    try:
        subprocess.run(cmd, input=raw, check=True,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    except (OSError, subprocess.CalledProcessError) as e:
        print("ffmpeg/libx264 encode failed:", e)
        return 1
    size = os.path.getsize(OUT)
    print(f"wrote {OUT} ({size} bytes)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
