"""Make the program's icon from the owner's artwork.

  python tools/make_icon.py ARTWORK.png assets

The artwork (2048x2048) has a badge on a blurred backdrop. The backdrop is cut away: what stays is the
ring, the part of the car's bumper in front of it and the name plate. Writes nfspu.png (512x512) and
nfspu.ico (16 to 256 pixels). Coordinates below are the artwork's pixels.
"""
import os
import sys

from PIL import Image, ImageDraw, ImageFilter

CENTRE, RADIUS = (1024.5, 1024.5), 972
PLATE = [(241, 1800), (364, 1540), (1796, 1540), (1803, 1551), (1801, 1572), (1718, 1782), (1700, 1800)]
BUMPER = [(1960, 1060), (1978, 1100), (1991, 1136), (1999, 1160), (2004, 1180), (2005, 1200), (2001, 1219), (1991, 1245),
          (1978, 1277), (1965, 1308), (1953, 1334), (1952, 1343), (1944, 1366), (1938, 1386), (1944, 1396), (1946, 1410),
          (1940, 1419), (1926, 1425), (1911, 1426), (1700, 1426), (1700, 1060)]
SIZES = [16, 20, 24, 32, 40, 48, 64, 96, 128, 256]


def main():
    art = Image.open(sys.argv[1]).convert('RGB')
    if art.size != (2048, 2048):
        sys.exit('expected the 2048x2048 artwork, got %dx%d' % art.size)
    k = 2
    mask = Image.new('L', (2048 * k, 2048 * k), 0)
    d = ImageDraw.Draw(mask)
    d.ellipse([(c + s * RADIUS) * k for s in (-1, 1) for c in CENTRE], fill=255)
    for poly in (PLATE, BUMPER):
        d.polygon([(x * k, y * k) for x, y in poly], fill=255)
    art.putalpha(mask.resize(art.size, Image.LANCZOS))
    art = art.crop((24, 24, 2024, 2024))
    os.makedirs(sys.argv[2], exist_ok=True)
    art.resize((512, 512), Image.LANCZOS).save(os.path.join(sys.argv[2], 'nfspu.png'), optimize=True)
    images = []
    for s in SIZES:
        im = art.resize((s, s), Image.LANCZOS)
        if s <= 48:
            im = im.filter(ImageFilter.UnsharpMask(0.6, 60, 0))
        images.append(im)
    images[-1].save(os.path.join(sys.argv[2], 'nfspu.ico'), sizes=[(s, s) for s in SIZES], append_images=images[:-1])


if __name__ == '__main__':
    main()
