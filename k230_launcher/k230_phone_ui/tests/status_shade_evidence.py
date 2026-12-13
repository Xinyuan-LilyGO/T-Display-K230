#!/usr/bin/env python3
"""Check rendered fill/clip pixels, export PNGs and eight reference pairs.
Run after status_shade_test. Requires ImageMagick, uses no image synthesis.
"""
import argparse
import csv
import hashlib
from pathlib import Path
import subprocess

p = argparse.ArgumentParser()
p.add_argument('--build-dir', type=Path, required=True)
p.add_argument('--output-dir', type=Path, required=True)
p.add_argument('--reference-dir', type=Path, required=True)
a = p.parse_args()
a.output_dir.mkdir(parents=True, exist_ok=True)

def read_ppm(path):
    with path.open('rb') as f:
        assert f.readline() == b'P6\n'
        w, h = map(int, f.readline().split())
        assert f.readline() == b'255\n'
        data = f.read()
    assert len(data) == w*h*3
    return w, h, data

def pixel(image, x, y):
    w, h, data = image
    assert 0 <= x < w and 0 <= y < h
    i = (y*w+x)*3
    return int.from_bytes(data[i:i+3], 'big')

checks = 0
for theme in ['mario', 'minecraft', 'eva', 'christmas']:
    mc = theme == 'minecraft'
    featured = theme in ('eva','christmas')
    eva = theme == 'eva'
    for orientation in ['landscape', 'portrait']:
        landscape = orientation == 'landscape'
        px = (773 if featured else 777 if mc else 772) if landscape else 50
        pw = (409 if featured else 405 if mc else 410) if landscape else 468
        sy = (214 if featured else (169+53) if mc else (154+57)) if landscape else 769
        sw = 82 if featured else 84 if mc else 88
        sh = (252 if featured or mc else 258) if landscape else 280
        track = (0x342840 if eva else 0x163A2D) if featured else 0x222B25 if mc else 0x5B88A8
        for lang in ['zh', 'en', 'ja']:
            prefix = f'{theme}-{orientation}-{lang}'
            for state in ['controls', 'min', 'max']:
                rendered = read_ppm(a.build_dir/f'{prefix}-{state}.ppm')
                for index, brightness in enumerate([True, False]):
                    accent = (0x92B64F if brightness else 0x69A6AE) if mc else (0xF6B536 if brightness else 0x60B366)
                    if featured:
                        accent = (0xCDF86C if brightness else 0xBDA0EF) if eva else (0xF1CD86 if brightness else 0xA4DEB9)
                    sx = px + pw*(35 if brightness else 70)//100 - sw//2
                    cx = sx + sw//2
                    # These positions test the upper/lower halves independently
                    # of the draw implementation, away from icons/highlights.
                    above, below = pixel(rendered,cx,sy+sh//2-15), pixel(rendered,cx,sy+sh//2+15)
                    assert above == (accent if state == 'max' else track), (prefix,state,index,'upper',hex(above))
                    assert below == (track if state == 'min' else accent), (prefix,state,index,'lower',hex(below))
                    assert pixel(rendered,sx+1,sy+1) != accent, (prefix,state,index,'corner leak')
                    # The outline must stay inside the same capsule at 100%.
                    if mc and state == 'max':
                        rim = pixel(rendered,sx+sw//12*2+3,sy+sw//12)
                        assert rim == 0x93A28A, (prefix,'missing horizontal stair rim',hex(rim))
                    checks += 3 + int(mc and state == 'max')

rows = []
for src in sorted(a.build_dir.glob('*.ppm')):
    if not src.name.startswith(('mario-', 'minecraft-', 'eva-', 'christmas-')):
        continue
    dst = a.output_dir/(src.stem+'.png')
    subprocess.run(['magick',str(src),str(dst)],check=True)
    w, h, _ = read_ppm(src)
    rows.append([dst.name,w,h,hashlib.sha256(dst.read_bytes()).hexdigest()])
with (a.output_dir/'screenshots.csv').open('w') as f:
    writer = csv.writer(f)
    writer.writerow(['filename','width','height','sha256'])
    writer.writerows(rows)

pairs=[]
for theme in ['mario','minecraft','eva','christmas']:
    for state,reference in [('controls','control-center'),('notifications','notification-center')]:
        current = a.output_dir/f'{theme}-landscape-zh-{state}.png'
        original = a.reference_dir/f'{theme}-theme-preview/{reference}.png'
        pair = a.output_dir/f'{theme}-{reference}-comparison.png'
        # Each half remains the original 1232 x 568 pixels.
        subprocess.run(['magick',str(original),str(current),'+append',str(pair)],check=True)
        pairs.append(pair)
subprocess.run(['magick',*[str(x) for x in pairs],'-append',str(a.output_dir/'eight-page-reference-comparison.png')],check=True)
print(f'PASS {checks} rendered fill/clip/outline pixel checks; exported {len(rows)} screenshots and 8 reference pairs')
