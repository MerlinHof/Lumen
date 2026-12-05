#!/usr/bin/env python3
"""Regenerate assets/world-overview.pgm from Natural Earth 1:110m Land (public domain)."""
from hashlib import sha256
from pathlib import Path
import struct
import sys
import zipfile

from PIL import Image, ImageDraw

URL = 'https://naturalearth.s3.amazonaws.com/110m_physical/ne_110m_land.zip'
DIGEST = '1926c621afd6ac67c3f36639bb1236134a48d82226dc675d3e3df53d02d2a3de'
if len(sys.argv) != 2:
    raise SystemExit(f'Usage: {sys.argv[0]} <Natural Earth archive from {URL}>')
archive = Path(sys.argv[1])
if sha256(archive.read_bytes()).hexdigest() != DIGEST:
    raise SystemExit('Incorrect Natural Earth source archive digest')
with zipfile.ZipFile(archive) as source:
    shp = source.read('ne_110m_land.shp')
w, h, k = 600, 800, 3
x0, y0, plot_w, plot_h = 28, 245, 544, 272
image = Image.new('L', (w*k, h*k), 255)
d = ImageDraw.Draw(image)


def proj(lon, lat):
    return round(k*(x0+(lon+180)/360*plot_w)), round(k*(y0+(90-lat)/180*plot_h))


d.rectangle((proj(-180, 90), proj(180, -90)), fill=249)
for lon in range(-150, 151, 30):
    d.line((proj(lon, 90), proj(lon, -90)), fill=226, width=k)
for lat in range(-60, 61, 30):
    d.line((proj(-180, lat), proj(180, lat)), fill=211 if lat == 0 else 226, width=k)
at = 100
while at < len(shp):
    _, words = struct.unpack_from('>2i', shp, at)
    shape = shp[at+8:at+8+words*2]
    at += 8+words*2
    if struct.unpack_from('<i', shape)[0] != 5:
        raise SystemExit('Expected Natural Earth polygon shape')
    parts, count = struct.unpack_from('<2I', shape, 36)
    indices = list(struct.unpack_from(f'<{parts}I', shape, 44)) + [count]
    coords = list(struct.iter_unpack('<2d', shape[44+4*parts:44+4*parts+16*count]))
    for first, last in zip(indices, indices[1:]):
        ring = coords[first:last]
        area = sum(x*y2 - x2*y for (x,y),(x2,y2) in zip(ring, ring[1:]))
        line = [proj(x,y) for x,y in ring]
        d.polygon(line, fill=184 if area<0 else 249)
        d.line(line, fill=96, width=k)
d.rectangle((proj(-180, 90), proj(180, -90)), outline=170, width=k)
image.resize((w,h), Image.Resampling.LANCZOS).save(
    Path(__file__).with_name('assets')/'world-overview.pgm')
