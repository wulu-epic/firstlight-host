#!/usr/bin/env python3
"""Window-owned capture of the flboot present window (dev tool, ADR-004).

Captures the app's OWN window surface via PrintWindow(PW_RENDERFULLCONTENT)
- never a screen/desktop grab - so the evidence shows the app alone and the
capture works while the window is occluded or off-screen.

Usage:
  python tools/dev/capture_window.py <seconds> [everySeconds] [outDir]

Writes outDir/flcap_NNNNN.png. Windows-only; stdlib + PIL (Pillow).
"""
import ctypes
import ctypes.wintypes as wt
import os
import sys
import time

user32 = ctypes.windll.user32
gdi32 = ctypes.windll.gdi32

PW_RENDERFULLCONTENT = 0x00000002  # Win 8.1+: DWM-composed surface
BI_RGB = 0
DIB_RGB_COLORS = 0

WindowTitle = "inFamous First Light"


class BmpInfoHeader(ctypes.Structure):
    _fields_ = [
        ("biSize", wt.DWORD),
        ("biWidth", wt.LONG),
        ("biHeight", wt.LONG),
        ("biPlanes", wt.WORD),
        ("biBitCount", wt.WORD),
        ("biCompression", wt.DWORD),
        ("biSizeImage", wt.DWORD),
        ("biXPelsPerMeter", wt.LONG),
        ("biYPelsPerMeter", wt.LONG),
        ("biClrUsed", wt.DWORD),
        ("biClrImportant", wt.DWORD),
    ]


class RgbQuad(ctypes.Structure):
    _fields_ = [("b", ctypes.c_ubyte), ("g", ctypes.c_ubyte),
                ("r", ctypes.c_ubyte), ("reserved", ctypes.c_ubyte)]


class BmpInfo(ctypes.Structure):
    _fields_ = [("bmiHeader", BmpInfoHeader), ("bmiColors", RgbQuad * 1)]


def find_window():
    """Return the flboot present window handle, or None."""
    found = []

    @ctypes.WINFUNCTYPE(ctypes.c_bool, wt.HWND, wt.LPARAM)
    def cb(hwnd, _lp):
        buf = ctypes.create_unicode_buffer(256)
        user32.GetWindowTextW(hwnd, buf, 256)
        if buf.value.startswith(WindowTitle) and user32.IsWindowVisible(hwnd):
            found.append(hwnd)
        return True

    user32.EnumWindows(cb, 0)
    return found[0] if found else None


def capture(hwnd, path):
    """PrintWindow the window into a top-down DIB and save it as a PNG."""
    from PIL import Image

    rect = wt.RECT()
    if not user32.GetWindowRect(hwnd, ctypes.byref(rect)):
        return False
    width = rect.right - rect.left
    height = rect.bottom - rect.top
    if width <= 0 or height <= 0:
        return False

    hdc_window = user32.GetWindowDC(hwnd)
    hdc_mem = gdi32.CreateCompatibleDC(hdc_window)
    bmi = BmpInfo()
    bmi.bmiHeader.biSize = ctypes.sizeof(BmpInfoHeader)
    bmi.bmiHeader.biWidth = width
    bmi.bmiHeader.biHeight = -height  # top-down
    bmi.bmiHeader.biPlanes = 1
    bmi.bmiHeader.biBitCount = 32
    bmi.bmiHeader.biCompression = BI_RGB
    bmi.bmiHeader.biSizeImage = width * height * 4

    bits = ctypes.c_void_p()
    section = gdi32.CreateDIBSection(hdc_mem, ctypes.byref(bmi), DIB_RGB_COLORS,
                                     ctypes.byref(bits), None, 0)
    ok = False
    if section and bits:
        old = gdi32.SelectObject(hdc_mem, section)
        # PW_RENDERFULLCONTENT: the DWM surface, not GDI's idea of the window.
        if user32.PrintWindow(hwnd, hdc_mem, PW_RENDERFULLCONTENT):
            img = Image.frombuffer(
                "RGBA", (width, height),
                ctypes.string_at(bits, width * height * 4), "raw", "BGRA", 0, 1)
            img.save(path)
            ok = True
        gdi32.SelectObject(hdc_mem, old)
    if section:
        gdi32.DeleteObject(section)
    gdi32.DeleteDC(hdc_mem)
    user32.ReleaseDC(hwnd, hdc_window)
    return ok


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    duration = int(sys.argv[1])
    every = int(sys.argv[2]) if len(sys.argv) > 2 else 15
    out_dir = sys.argv[3] if len(sys.argv) > 3 else os.environ.get("TEMP", ".")
    deadline = time.time() + duration
    count = 0
    while time.time() < deadline:
        hwnd = find_window()
        if hwnd:
            path = os.path.join(out_dir, "flcap_%05d.png" % count)
            if capture(hwnd, path):
                print("cap %d: %s" % (count, path), flush=True)
                count += 1
        time.sleep(every)
    print("total", count)
    return 0


if __name__ == "__main__":
    sys.exit(main())
