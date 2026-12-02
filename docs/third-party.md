# Third-party components

The repository ships NO third-party binaries or sources - only hash-pinned
fetch tooling (ADR-004). Components the build uses are fetched at dev time
into `vendor/` (gitignored) and never committed or redistributed.

## ffmpeg (LGPL-2.1-or-later build) - video decode (Milestone 2)

- **Component:** ffmpeg 8.1 (`n8.1` branch), Windows x64 shared build,
  the **LGPL** configuration from the FFmpeg-Builds project
  (https://github.com/FFmpeg-Builds/FFmpeg-Builds).
- **License:** LGPL-2.1-or-later (the shared-library configuration: no
  GPL-only components such as libx264 are enabled). Upstream license
  texts (`COPYING.LGPLv2.1` etc.) are kept in `vendor/ffmpeg/` by the
  fetch script.
- **Provenance / pinning:** `tools/vendor/fetch_ffmpeg.py` downloads the
  exact asset `ffmpeg-n8.1-latest-win64-lgpl-shared-8.1.zip` and refuses
  to extract unless its SHA-256 equals
  `7f94eabdb39b346b705bd10a1f72c4327a7c7c026cbd5c20a2b0f019a30b5f59`
  (pinned 2026-12-02). The mutable upstream "latest" tag cannot change
  our provenance because the hash check fails on any byte drift.
- **Use:** H.264 decode of the game's `.bsf` elementary streams
  (`libavcodec` parser + send/receive API, `libavutil` frames, `swscale`
  for pixel-format adaptation into the internal I420 seam). Linked
  against the vendored import libraries; the DLLs live in
  `vendor/ffmpeg/bin`.
- **Fallback:** the pure parts of `fl::media` (Annex-B splitting, I420 ->
  BGRA, the splash player) build and test without the vendor tree; the
  ffmpeg-backed tests are compiled only when `vendor/ffmpeg` is present.

## License gate status

PASS - LGPL-2.1-or-later is GPL-3.0-compatible for linking; the fetch is
hash-pinned; nothing is redistributed by this repository; the license
texts travel with the fetched artifacts.
