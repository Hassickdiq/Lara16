import argparse
import ctypes
from ctypes import wintypes
import os
import struct


def read_ttf_family_name(ttf_path: str) -> str:
    with open(ttf_path, "rb") as f:
        data = f.read()

    num_tables = struct.unpack(">H", data[4:6])[0]
    for i in range(num_tables):
        off = 12 + i * 16
        tag = data[off : off + 4]
        if tag == b"name":
            table_off = struct.unpack(">I", data[off + 8 : off + 12])[0]
            count, storage_off = struct.unpack(">HH", data[table_off + 2 : table_off + 6])
            fallback = None
            for j in range(count):
                rec = table_off + 6 + j * 12
                plat_id, _, _, name_id, length, str_off = struct.unpack(
                    ">HHHHHH", data[rec : rec + 12]
                )
                if name_id == 1:
                    start = table_off + storage_off + str_off
                    raw = data[start : start + length]
                    if plat_id in (0, 3):
                        return raw.decode("utf-16-be", errors="ignore")
                    fallback = raw.decode("latin-1", errors="ignore")
            if fallback:
                return fallback
    return os.path.splitext(os.path.basename(ttf_path))[0]


class TEXTMETRICW(ctypes.Structure):
    _fields_ = [
        ("tmHeight", wintypes.LONG),
        ("tmAscent", wintypes.LONG),
        ("tmDescent", wintypes.LONG),
        ("tmInternalLeading", wintypes.LONG),
        ("tmExternalLeading", wintypes.LONG),
        ("tmAveCharWidth", wintypes.LONG),
        ("tmMaxCharWidth", wintypes.LONG),
        ("tmWeight", wintypes.LONG),
        ("tmOverhang", wintypes.LONG),
        ("tmDigitizedAspectX", wintypes.LONG),
        ("tmDigitizedAspectY", wintypes.LONG),
        ("tmFirstChar", wintypes.WCHAR),
        ("tmLastChar", wintypes.WCHAR),
        ("tmDefaultChar", wintypes.WCHAR),
        ("tmBreakChar", wintypes.WCHAR),
        ("tmItalic", wintypes.BYTE),
        ("tmUnderlined", wintypes.BYTE),
        ("tmStruckOut", wintypes.BYTE),
        ("tmPitchAndFamily", wintypes.BYTE),
        ("tmCharSet", wintypes.BYTE),
    ]


class BITMAPINFOHEADER(ctypes.Structure):
    _fields_ = [
        ("biSize", wintypes.DWORD),
        ("biWidth", wintypes.LONG),
        ("biHeight", wintypes.LONG),
        ("biPlanes", wintypes.WORD),
        ("biBitCount", wintypes.WORD),
        ("biCompression", wintypes.DWORD),
        ("biSizeImage", wintypes.DWORD),
        ("biXPelsPerMeter", wintypes.LONG),
        ("biYPelsPerMeter", wintypes.LONG),
        ("biClrUsed", wintypes.DWORD),
        ("biClrImportant", wintypes.DWORD),
    ]


def convert_ttf_to_fnt(
    ttf_path: str,
    out_path: str,
    pixel_size: int = 12,
    first_char: int = 32,
    char_count: int = 96,
    monospace: bool = False,
    sharp: bool = True,
):
    gdi32 = ctypes.WinDLL("gdi32", use_last_error=True)

    gdi32.AddFontResourceExW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.LPVOID]
    gdi32.AddFontResourceExW.restype = ctypes.c_int
    gdi32.RemoveFontResourceExW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.LPVOID]
    gdi32.RemoveFontResourceExW.restype = wintypes.BOOL
    gdi32.CreateCompatibleDC.argtypes = [wintypes.HDC]
    gdi32.CreateCompatibleDC.restype = wintypes.HDC
    gdi32.DeleteDC.argtypes = [wintypes.HDC]
    gdi32.CreateFontW.argtypes = [
        ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int,
        wintypes.DWORD, wintypes.DWORD, wintypes.DWORD, wintypes.DWORD,
        wintypes.DWORD, wintypes.DWORD, wintypes.DWORD, wintypes.DWORD,
        wintypes.LPCWSTR,
    ]
    gdi32.CreateFontW.restype = wintypes.HFONT
    gdi32.SelectObject.argtypes = [wintypes.HDC, wintypes.HGDIOBJ]
    gdi32.SelectObject.restype = wintypes.HGDIOBJ
    gdi32.DeleteObject.argtypes = [wintypes.HGDIOBJ]
    gdi32.GetTextMetricsW.argtypes = [wintypes.HDC, ctypes.POINTER(TEXTMETRICW)]
    gdi32.GetTextExtentPoint32W.argtypes = [
        wintypes.HDC, wintypes.LPCWSTR, ctypes.c_int, ctypes.POINTER(wintypes.SIZE)
    ]
    gdi32.CreateDIBSection.argtypes = [
        wintypes.HDC, ctypes.POINTER(BITMAPINFOHEADER), wintypes.UINT,
        ctypes.POINTER(ctypes.c_void_p), wintypes.HANDLE, wintypes.DWORD,
    ]
    gdi32.CreateDIBSection.restype = wintypes.HBITMAP
    gdi32.SetBkMode.argtypes = [wintypes.HDC, ctypes.c_int]
    gdi32.SetTextColor.argtypes = [wintypes.HDC, wintypes.COLORREF]
    gdi32.TextOutW.argtypes = [wintypes.HDC, ctypes.c_int, ctypes.c_int, wintypes.LPCWSTR, ctypes.c_int]

    FR_PRIVATE = 0x10
    NONANTIALIASED_QUALITY = 3
    ANTIALIASED_QUALITY = 4

    abs_ttf = os.path.abspath(ttf_path)
    font_name = read_ttf_family_name(abs_ttf)
    if gdi32.AddFontResourceExW(abs_ttf, FR_PRIVATE, None) == 0:
        raise RuntimeError(f"Font yuklenemedi: {abs_ttf}")

    hdc = gdi32.CreateCompatibleDC(None)
    quality = NONANTIALIASED_QUALITY if sharp else ANTIALIASED_QUALITY
    hfont = gdi32.CreateFontW(
        -pixel_size, 0, 0, 0, 400, 0, 0, 0, 1, 0, 0, quality, 0, font_name
    )
    old_font = gdi32.SelectObject(hdc, hfont)

    tm = TEXTMETRICW()
    gdi32.GetTextMetricsW(hdc, ctypes.byref(tm))
    line_height = tm.tmHeight
    baseline = tm.tmAscent

    pad = max(8, pixel_size)
    canvas_w = pixel_size * 3 + pad * 2
    canvas_h = line_height

    bmi = BITMAPINFOHEADER()
    bmi.biSize = ctypes.sizeof(BITMAPINFOHEADER)
    bmi.biWidth = canvas_w
    bmi.biHeight = -canvas_h  # Top-down DIB
    bmi.biPlanes = 1
    bmi.biBitCount = 32
    bmi.biCompression = 0  # BI_RGB

    bits_ptr = ctypes.c_void_p()
    hbmp = gdi32.CreateDIBSection(hdc, ctypes.byref(bmi), 0, ctypes.byref(bits_ptr), None, 0)
    old_bmp = gdi32.SelectObject(hdc, hbmp)

    gdi32.SetBkMode(hdc, 1)  # TRANSPARENT
    gdi32.SetTextColor(hdc, 0x00FFFFFF)

    buf_type = ctypes.c_uint32 * (canvas_w * canvas_h)
    pixels = ctypes.cast(bits_ptr, ctypes.POINTER(buf_type)).contents

    metrics = []
    bitmap_blob = bytearray()
    max_width = 0

    try:
        for i in range(char_count):
            ch = chr(first_char + i)
            ctypes.memset(bits_ptr, 0, canvas_w * canvas_h * 4)
            gdi32.TextOutW(hdc, pad, 0, ch, 1)

            sz = wintypes.SIZE()
            gdi32.GetTextExtentPoint32W(hdc, ch, 1, ctypes.byref(sz))
            advance = sz.cx if sz.cx > 0 else max(1, pixel_size // 3)

            x0, x1 = canvas_w, 0
            for y in range(canvas_h):
                row_off = y * canvas_w
                for x in range(canvas_w):
                    if (pixels[row_off + x] & 0xFF) >= 128:
                        if x < x0:
                            x0 = x
                        if x + 1 > x1:
                            x1 = x + 1

            data_offset = len(bitmap_blob)
            if x1 <= x0:
                width = 0
                height = line_height
                x_offset = 0
                x_advance = min(255, max(1, advance))
            else:
                width = x1 - x0
                height = line_height
                x_offset = max(-128, min(127, x0 - pad))
                x_advance = min(255, max(width, advance))
                bytes_per_row = (width + 7) // 8

                for y in range(height):
                    row_off = y * canvas_w
                    for byte_idx in range(bytes_per_row):
                        packed = 0
                        for bit in range(8):
                            px = x0 + byte_idx * 8 + bit
                            if px < x1 and (pixels[row_off + px] & 0xFF) >= 128:
                                packed |= 1 << (7 - bit)
                        bitmap_blob.append(packed)

            max_width = max(max_width, width, x_advance)
            metrics.append((data_offset, width, height, x_offset, x_advance))
    finally:
        gdi32.SelectObject(hdc, old_bmp)
        gdi32.DeleteObject(hbmp)
        gdi32.SelectObject(hdc, old_font)
        gdi32.DeleteObject(hfont)
        gdi32.DeleteDC(hdc)
        gdi32.RemoveFontResourceExW(abs_ttf, FR_PRIVATE, None)

    if monospace:
        metrics = [
            (off, w, h, max(0, (max_width - w) // 2), max_width)
            for (off, w, h, _, _) in metrics
        ]

    flags = 0x00 if monospace else 0x01
    table_offset = 16
    bitmap_offset = table_offset + (char_count * 6)
    bitmap_size = len(bitmap_blob)

    header = struct.pack(
        ">4sBBBBBBHHH",
        b"FNT\x01",
        flags,
        min(255, max_width),
        min(255, line_height),
        min(255, baseline),
        first_char,
        char_count,
        table_offset,
        bitmap_offset,
        bitmap_size,
    )

    table_blob = bytearray()
    for data_offset, width, height, x_offset, x_advance in metrics:
        table_blob.extend(
            struct.pack(">HBBbB", data_offset, width, height, x_offset, x_advance)
        )

    with open(out_path, "wb") as f:
        f.write(header)
        f.write(table_blob)
        f.write(bitmap_blob)

    print(f"Font: {font_name} -> {out_path} ({len(header) + len(table_blob) + len(bitmap_blob)} bayt)")
    print(f"Satir: {line_height}px | Max Genislik: {max_width}px | Karakter: {char_count}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description="Harici paket kurmadan TTF -> .FNT donusturur.")
    parser.add_argument("ttf", help="Kaynak .ttf dosyasi (orn: C:\\Windows\\Fonts\\arial.ttf)")
    parser.add_argument("out", help="Cikti .FNT dosyasi (orn: SYS12.FNT)")
    parser.add_argument("-s", "--size", type=int, default=12, help="Piksel boyutu (varsayilan: 12)")
    parser.add_argument("-m", "--mono", action="store_true", help="Sabit genislikli (monospace) uret")
    parser.add_argument("--smooth", action="store_true", help="Anti-alias esikleme kullan")
    args = parser.parse_args()

    convert_ttf_to_fnt(
        ttf_path=args.ttf,
        out_path=args.out,
        pixel_size=args.size,
        monospace=args.mono,
        sharp=not args.smooth,
    )