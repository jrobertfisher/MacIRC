#!/usr/bin/env python3
"""Draws MacIRC's icon (an original design: a classic compact Mac with a chat
bubble) and writes Rez resources:

  ICN# ics# icl8 ics8 ICON  128   the application icon
  SICN 128                        the notification icon (a small bubble)
  PICT 128                        the About box picture (the icon at 4x)

Usage: make_icons.py <output icons.r> <output preview.png>
"""
import subprocess, sys, tempfile, os
from PIL import Image, ImageDraw


def mac_palette():
    """The standard Macintosh 8-bit color table (clut 8)."""
    pal = []
    for i in range(215):
        pal.append((255 - 51 * (i // 36), 255 - 51 * ((i // 6) % 6), 255 - 51 * (i % 6)))
    ramp = [0xEE, 0xDD, 0xBB, 0xAA, 0x88, 0x77, 0x55, 0x44, 0x22, 0x11]
    pal += [(v, 0, 0) for v in ramp] + [(0, v, 0) for v in ramp] + [(0, 0, v) for v in ramp]
    pal += [(v, v, v) for v in ramp]
    pal.append((0, 0, 0))
    return pal


PAL = mac_palette()


def nearest(rgb):
    best, bi = None, 0
    for i, p in enumerate(PAL):
        d = sum((a - b) ** 2 for a, b in zip(rgb, p))
        if best is None or d < best:
            best, bi = d, i
    return bi


BLACK, WHITE = (0, 0, 0, 255), (255, 255, 255, 255)
BEIGE, BEIGE_DK = (238, 238, 204, 255), (170, 170, 136, 255)
SCREEN, TEXT = (51, 51, 102, 255), (153, 255, 153, 255)
BUBBLE, DOTS = (255, 255, 255, 255), (0, 0, 204, 255)


def draw(size, color):
    """The icon at size (32 or 16), drawn pixel by pixel; RGBA."""
    img = Image.new('RGBA', (size, size), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    beige = BEIGE if color else WHITE
    shade = BEIGE_DK if color else WHITE
    screen = SCREEN if color else BLACK
    text = TEXT if color else WHITE
    dots = DOTS if color else BLACK

    if size == 32:
        # the Mac: body, a darker right edge, screen, floppy slot, foot
        d.rectangle([2, 8, 21, 28], fill=beige, outline=BLACK)
        if color:
            d.line([20, 9, 20, 27], fill=shade)
        d.rectangle([5, 11, 18, 21], fill=screen, outline=BLACK)
        d.line([7, 14, 14, 14], fill=text)          # two lines of "chat"
        d.line([7, 17, 12, 17], fill=text)
        d.line([12, 25, 17, 25], fill=BLACK)        # floppy slot
        d.rectangle([4, 28, 19, 30], fill=beige, outline=BLACK)
        # the bubble, above right, with a tail toward the screen
        d.rounded_rectangle([15, 1, 30, 11], radius=4, fill=BUBBLE, outline=BLACK)
        d.polygon([(18, 11), (21, 11), (17, 15)], fill=BUBBLE)
        d.line([18, 11, 17, 15], fill=BLACK)
        d.line([21, 11, 17, 15], fill=BLACK)
        for x in (19, 22, 25):
            d.rectangle([x, 5, x + 1, 6], fill=dots)
    else:
        d.rectangle([1, 5, 10, 14], fill=beige, outline=BLACK)
        d.rectangle([3, 7, 8, 10], fill=screen)
        d.line([6, 12, 8, 12], fill=BLACK)
        d.rectangle([2, 14, 9, 15], fill=beige, outline=BLACK)
        d.rounded_rectangle([8, 0, 15, 5], radius=2, fill=BUBBLE, outline=BLACK)
        d.line([9, 6, 9, 6], fill=BLACK)
        for x in (10, 12):
            d.point((x, 2), fill=dots)
    return img


def bubble16():
    """The notification icon (SICN): a small chat bubble."""
    img = Image.new('RGBA', (16, 16), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.rounded_rectangle([1, 2, 14, 11], radius=3, fill=WHITE, outline=BLACK)
    d.polygon([(4, 11), (7, 11), (3, 14)], fill=WHITE)
    d.line([4, 11, 3, 14], fill=BLACK)
    d.line([7, 11, 3, 14], fill=BLACK)
    for x in (4, 7, 10):
        d.point((x, 6), fill=BLACK)
        d.point((x + 1, 6), fill=BLACK)
    return img


def to_bw(img):
    w, h = img.size
    icon = [[0] * w for _ in range(h)]
    mask = [[0] * w for _ in range(h)]
    for y in range(h):
        for x in range(w):
            r, g, b, a = img.getpixel((x, y))
            mask[y][x] = 1 if a >= 128 else 0
            icon[y][x] = 1 if mask[y][x] and (0.3 * r + 0.59 * g + 0.11 * b) < 128 else 0
    return icon, mask


def to_8bit(img):
    w, h = img.size
    return [[nearest(img.getpixel((x, y))[:3]) if img.getpixel((x, y))[3] >= 128 else 0
             for x in range(w)] for y in range(h)]


def hexrows(rows):
    out = []
    for row in rows:
        v = 0
        for b in row:
            v = (v << 1) | b
        out.append(f'{v:0{len(row) // 4}X}')
    return ''.join(out)


def rez(rtype, rid, hexdata, name=None):
    lines = [hexdata[i:i + 64] for i in range(0, len(hexdata), 64)]
    body = '\n'.join(f'    $"{l}"' for l in lines)
    nm = f', "{name}"' if name else ''
    return f"data '{rtype}' ({rid}{nm}, purgeable) {{\n{body}\n}};\n\n"


def about_pict(idx32, mask32):
    """The 32-pixel color icon at 4x (hard pixel edges), as a version 2 PICT
    written by ImageMagick (System 7's QuickDraw rejects the minimal
    version 1 form)."""
    big = Image.new('RGB', (32, 32), (255, 255, 255))
    for y in range(32):
        for x in range(32):
            if mask32[y][x]:
                big.putpixel((x, y), PAL[idx32[y][x]])
    big = big.resize((128, 128), Image.NEAREST)
    with tempfile.TemporaryDirectory() as t:
        png, pct = os.path.join(t, 'a.png'), os.path.join(t, 'a.pict')
        big.save(png)
        subprocess.check_call(['magick', png, '-colors', '256', 'PICT:' + pct])
        data = open(pct, 'rb').read()[512:]
    data = (len(data) & 0xFFFF).to_bytes(2, 'big') + data[2:]
    return data.hex().upper(), big


def main(out_r, out_png):
    c32, c16, b32, b16 = draw(32, True), draw(16, True), draw(32, False), draw(16, False)
    icn, icn_m = to_bw(b32)
    ics, ics_m = to_bw(b16)
    i8, s8 = to_8bit(c32), to_8bit(c16)
    sicn, _ = to_bw(bubble16())
    pict, big = about_pict(i8, icn_m)
    out = ['/* MacIRC icons: an original design (a compact Mac with a chat bubble),\n'
           '   generated by tools/make_icons.py. Edit the script, not this file. */\n\n']
    out.append(rez('ICN#', 128, hexrows(icn) + hexrows(icn_m)))
    out.append(rez('ics#', 128, hexrows(ics) + hexrows(ics_m)))
    out.append(rez('ICON', 128, hexrows(icn)))
    out.append(rez('icl8', 128, ''.join(f'{v:02X}' for r in i8 for v in r)))
    out.append(rez('ics8', 128, ''.join(f'{v:02X}' for r in s8 for v in r)))
    out.append(rez('SICN', 128, hexrows(sicn), 'NOTIFICATION_ICON'))
    out.append(rez('PICT', 128, pict, 'ABOUT'))
    open(out_r, 'w').write(''.join(out))

    # preview: color 32/16, B&W 32/16, notification icon, at 8x; and the About picture
    s, pad = 8, 16
    tiles = []
    for idx, mask, n in ((i8, icn_m, 32), (s8, ics_m, 16)):
        t = Image.new('RGB', (n, n), (170, 170, 204))
        for y in range(n):
            for x in range(n):
                if mask[y][x]:
                    t.putpixel((x, y), PAL[idx[y][x]])
        tiles.append(t)
    for ic, mask, n in ((icn, icn_m, 32), (ics, ics_m, 16), (sicn, sicn, 16)):
        t = Image.new('RGB', (n, n), (170, 170, 204))
        for y in range(n):
            for x in range(n):
                if mask[y][x] or ic[y][x]:
                    t.putpixel((x, y), (0, 0, 0) if ic[y][x] else (255, 255, 255))
        tiles.append(t)
    W = pad + sum(t.size[0] * s + pad for t in tiles) + 128 + pad
    prev = Image.new('RGB', (W, 32 * s + 2 * pad), (170, 170, 204))
    x = pad
    for t in tiles:
        prev.paste(t.resize((t.size[0] * s,) * 2, Image.NEAREST), (x, pad))
        x += t.size[0] * s + pad
    prev.paste(big, (x, pad))
    prev.save(out_png)


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
