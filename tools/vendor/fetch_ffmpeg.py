#!/usr/bin/env python
"""Fetch the LGPL ffmpeg build used for video decode (Milestone 2).

ADR-004: vendored third-party tooling is hash-pinned here - the SHA-256
below is checked on EVERY fetch, so a mutable upstream URL cannot drift
our provenance.  License report: docs/third-party.md (LGPL-2.1-or-later).

Usage:  python tools/vendor/fetch_ffmpeg.py [--check]
        --check only verifies the extracted vendor tree.

Extracts to vendor/ffmpeg/{include,lib,bin} (gitignored - fetched, never
committed; only this script and the pin are in version control).
"""
import hashlib
import io
import os
import shutil
import sys
import urllib.request
import zipfile

URL = ("https://github.com/FFmpeg-Builds/FFmpeg-Builds/releases/download/"
       "latest/ffmpeg-n8.1-latest-win64-lgpl-shared-8.1.zip")
# PIN (fill in after the first verified fetch; fetch refuses to extract
# until the pin matches - run once, compare the printed hash with the
# upstream release, then pin here).
SHA256 = "7f94eabdb39b346b705bd10a1f72c4327a7c7c026cbd5c20a2b0f019a30b5f59"

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
VENDOR = os.path.join(REPO, "vendor", "ffmpeg")


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def extract(zip_bytes: bytes) -> None:
    zf = zipfile.ZipFile(io.BytesIO(zip_bytes))
    root = zf.namelist()[0].split("/")[0] + "/"
    want = ("/include/", "/lib/avcodec", "/lib/avutil", "/lib/swscale",
            "/bin/")
    if os.path.isdir(VENDOR):
        shutil.rmtree(VENDOR)
    os.makedirs(VENDOR, exist_ok=True)
    for name in zf.namelist():
        if not name.startswith(root) or name.endswith("/"):
            continue
        rel = name[len(root):]
        low = rel.lower()
        if "/" not in rel and ("copying" in low or "license" in low):
            dst = os.path.join(VENDOR, rel.replace("/", os.sep))
            with zf.open(name) as src, open(dst, "wb") as out:
                shutil.copyfileobj(src, out)
            continue
        keep = any(("/" + rel).startswith(w) or rel.startswith(w.strip("/"))
                   for w in ("/include/", "lib/", "bin/"))
        if not keep:
            continue
        if rel.startswith("lib/") and not any(
                rel.startswith("lib/" + l) for l in ("avcodec", "avutil", "swscale")):
            continue
        dst = os.path.join(VENDOR, rel.replace("/", os.sep))
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        with zf.open(name) as src, open(dst, "wb") as out:
            shutil.copyfileobj(src, out)
    print(f"extracted to {VENDOR}")


def main() -> int:
    if "--check" in sys.argv:
        ok = os.path.isdir(os.path.join(VENDOR, "include", "libavcodec"))
        print("vendor tree:", "OK" if ok else "MISSING (run without --check)")
        return 0 if ok else 1
    print("downloading", URL)
    with urllib.request.urlopen(URL, timeout=600) as r:
        data = r.read()
    got = sha256(data)
    print(f"downloaded {len(data)} bytes sha256={got}")
    if SHA256 == "PIN_ME":
        print("PIN MISSING - verify this hash against the upstream release,")
        print("then set SHA256 in tools/vendor/fetch_ffmpeg.py and re-run.")
        return 2
    if got != SHA256:
        print(f"HASH MISMATCH: pinned {SHA256}, got {got}")
        return 1
    extract(data)
    return 0


if __name__ == "__main__":
    sys.exit(main())
