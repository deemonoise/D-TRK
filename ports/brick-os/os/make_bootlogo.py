#!/usr/bin/env python3
"""Generate TrimUI Brick U-Boot compatible 1024x768 32-bit BGRA bootlogo.bmp."""
import argparse
import os
import struct
import sys
from PIL import Image, ImageDraw, ImageFont


def write_bmp32_bgra(img: Image.Image, out_path: str) -> None:
    """Write a bottom-up 32-bit BI_BITFIELDS (BGRA) BITMAPV5HEADER BMP matching TrimUI Brick U-Boot."""
    img = img.convert("RGBA")
    w, h = img.size
    px = img.tobytes()

    # Convert RGBA top-down -> BGRA bottom-up
    row_bytes = w * 4
    rows = []
    for y in range(h - 1, -1, -1):
        row = bytearray(px[y * row_bytes : (y + 1) * row_bytes])
        for i in range(0, row_bytes, 4):
            row[i], row[i + 2] = row[i + 2], row[i]
        rows.append(bytes(row))
    raw = b"".join(rows)

    dib_size = 124  # BITMAPV5HEADER
    pixel_offset = 14 + dib_size
    file_size = pixel_offset + len(raw)

    file_hdr = struct.pack("<2sIHHI", b"BM", file_size, 0, 0, pixel_offset)
    dib_hdr = struct.pack(
        "<IiiHHIIiiIIIIII4s36sIIIIIII",
        dib_size,
        w,
        h,
        1,
        32,
        3,  # BI_BITFIELDS
        len(raw),
        2835,
        2835,
        0,
        0,
        0x00FF0000,  # R mask
        0x0000FF00,  # G mask
        0x000000FF,  # B mask
        0xFF000000,  # A mask
        b"sRGB"[::-1],
        b"\x00" * 36,
        0,
        0,
        0,
        4,  # LCS_GM_IMAGES
        0,
        0,
        0,
    )
    assert len(dib_hdr) == 124, len(dib_hdr)
    with open(out_path, "wb") as f:
        f.write(file_hdr)
        f.write(dib_hdr)
        f.write(raw)


def main() -> int:
    p = argparse.ArgumentParser()
    p.add_argument("--logo", default="", help="Optional transparent PNG logo")
    p.add_argument("--out", required=True, help="Output bootlogo.bmp path")
    args = p.parse_args()

    W, H = 1024, 768
    canvas = Image.new("RGBA", (W, H), (8, 12, 18, 255))
    draw = ImageDraw.Draw(canvas)

    # Subtle tracker grid vignette background
    for x in range(32, W - 32, 32):
        draw.line([(x, 48), (x, H - 48)], fill=(14, 21, 32, 255), width=1)
    for y in range(48, H - 48, 32):
        draw.line([(32, y), (W - 32, y)], fill=(14, 21, 32, 255), width=1)

    # Subtle cyan/orange accent bars top and bottom
    draw.rectangle([(180, 190), (W - 180, 193)], fill=(0, 180, 230, 255))
    draw.rectangle([(180, H - 193), (W - 180, H - 190)], fill=(255, 136, 0, 255))

    if args.logo and os.path.isfile(args.logo):
        logo = Image.open(args.logo).convert("RGBA")
        max_w, max_h = 620, 260
        scale = min(max_w / logo.width, max_h / logo.height)
        nw, nh = int(logo.width * scale), int(logo.height * scale)
        logo = logo.resize((nw, nh), Image.Resampling.LANCZOS)
        canvas.alpha_composite(logo, ((W - nw) // 2, (H - nh) // 2 - 28))
    else:
        draw.text((W // 2 - 90, H // 2 - 40), "D-TRK OS", fill=(235, 245, 255, 255))

    # Minimal clean subtitle using default or DejaVu font
    font = None
    for fp in (
        "/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
    ):
        if os.path.isfile(fp):
            font = ImageFont.truetype(fp, 24)
            break
    if font is None:
        font = ImageFont.load_default()

    subtitle = "D-TRK OS  //  TRIMUI BRICK"
    bbox = draw.textbbox((0, 0), subtitle, font=font)
    tw = bbox[2] - bbox[0]
    draw.text(((W - tw) // 2, H - 245), subtitle, fill=(140, 185, 215, 255), font=font)

    # Tiny step-sequencer style 16-bar indicator at bottom
    bar_w, bar_gap = 20, 10
    total_w = 16 * bar_w + 15 * bar_gap
    bx0 = (W - total_w) // 2
    by0 = H - 165
    for i in range(16):
        col = (255, 140, 0, 255) if i == 0 else ((0, 190, 240, 255) if i % 4 == 0 else (30, 50, 72, 255))
        draw.rectangle([(bx0 + i * (bar_w + bar_gap), by0), (bx0 + i * (bar_w + bar_gap) + bar_w, by0 + 10)], fill=col)

    write_bmp32_bgra(canvas, args.out)
    print(f"Wrote {args.out} ({os.path.getsize(args.out)} B)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
