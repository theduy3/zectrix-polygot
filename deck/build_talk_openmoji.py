#!/usr/bin/env python3
"""Compose the TALK word cards from OpenMoji black-line artwork.

Ms.-Rachel-style clean line art replaces the old silhouette pictograms for the
gesture and word cards. Family faces (TALK013-TALK016) stay hand-drawn in
build_custom_art.py. Every glyph here comes from OpenMoji's black-line set,
https://openmoji.org/, licensed CC BY-SA 4.0 — see deck/assets/openmoji/LICENSE.txt.
The vendored PNGs are untouched copies of black/618x618; this module pastes them
on a white 400x300 frame so the finished card is grayscale and converts to 1-bit
cleanly in build_yomimon.render_custom.

Usage:
    python deck/build_talk_openmoji.py          # write the composed cards
    python deck/build_talk_openmoji.py --check  # validate the composed cards
"""
import argparse
import io
from pathlib import Path

import urllib.request

try:
    from PIL import Image, ImageDraw, ImageOps
except ImportError:  # pragma: no cover - host tooling only
    Image = None

DECK = Path(__file__).resolve().parents[0]
OUTDIR = DECK / 'assets' / 'custom'
GLYPH_DIR = DECK / 'assets' / 'openmoji' / 'black618'
WIDTH, HEIGHT = 400, 300
HOP_HEADROOM = 12
FRAME_BYTES = WIDTH * HEIGHT // 8

GLYPH_URL = 'https://github.com/hfg-gmuend/openmoji/raw/master/black/618x618/{}.png'

# cards that stay hand-drawn silhouettes in build_custom_art.py
FAMILY_IDS = {'TALK013', 'TALK014', 'TALK015', 'TALK016'}

# glyph placements per card: (unicode codepoint, center x, center y, size, mirror)
# center y is inside the picture area between HOP_HEADROOM and the caption strip
# (top 12px..252px), so compositors stay clear of both no-go zones.
CARDS = {
    'TALK001': [  # hello: waving hand plus a warm smiley so it reads as a greeting
        ('1F44B', 248, 118, 168, False),
        ('1F60A', 136, 128, 120, False),
    ],
    'TALK002': [  # bye-bye: figure walking away plus a small wave
        ('1F6B6', 150, 138, 190, True),
        ('1F44B', 278, 104, 118, False),
    ],
    'TALK003': [('1F44D', 200, 134, 200, False)],       # yes: thumbs up
    'TALK004': [('1F645', 200, 132, 196, False)],       # no: person gesturing NO
    'TALK005': [('1F64F', 200, 132, 190, False)],       # thank you: folded hands
    'TALK006': [('1F932', 200, 132, 190, False)],       # please: palms-up ask
    'TALK007': [  # more: two pinched fingertips meeting (baby sign)
        ('1F90F', 140, 134, 168, False),
        ('1F90F', 260, 134, 168, True),
    ],
    'TALK008': [('1F450', 200, 132, 190, False)],       # all done: open hands
    'TALK009': [('1F64B', 200, 132, 190, False)],       # help: person raising hand
    'TALK010': [  # mine: fist pressed to the chest of the bust (self sign)
        ('1F464', 200, 136, 186, False),
        ('270A', 200, 152, 96, False),
    ],
    'TALK011': [('1F504', 200, 132, 190, False)],       # again: repeat arrows
    'TALK012': [('1F64C', 200, 132, 190, False)],       # pick me up: raising hands
    'TALK017': [('1F476', 200, 134, 178, False)],       # baby
    'TALK018': [('1F970', 200, 132, 186, False)],       # love: smiling face with hearts
    'TALK019': [('1F44B', 200, 132, 200, False)],       # wave: big close-up hand
    'TALK020': [('1F44F', 200, 132, 200, False)],       # clap
    'TALK021': [('1F618', 200, 132, 186, False)],       # kiss: face blowing a kiss
    'TALK022': [('1FAC2', 200, 132, 196, False)],       # hug: people hugging
    'TALK023': [  # stop: octagonal sign with a bold palm centered in it
        ('1F6D1', 200, 132, 200, False),
        ('270B', 200, 162, 104, False),
    ],
    'TALK024': [  # wait: raised index plus a small clock face
        ('261D', 178, 146, 170, False),
        ('231B', 306, 92, 72, False),
    ],
    'TALK025': [  # come here: palm-up beckoning hand with a motion hint
        ('1FAF3', 200, 136, 190, False),
    ],
    'TALK026': [  # go: walking person heading right with motion lines
        ('1F3C3', 200, 132, 190, False),
    ],
}

SPECIALS = {}


def glyph_path(code):
    return GLYPH_DIR / f'{code}.png'


def fetch_glyph(code):
    path = glyph_path(code)
    if path.exists():
        return path
    GLYPH_DIR.mkdir(parents=True, exist_ok=True)
    request = urllib.request.Request(GLYPH_URL.format(code), headers={'User-Agent': 'monica-deck'})
    data = urllib.request.urlopen(request, timeout=30).read()
    im = Image.open(io.BytesIO(data))
    if im.size != (618, 618):
        raise ValueError(f'{code}: unexpected glyph size {im.size}')
    path.write_bytes(data)
    return path


def load_glyph(code, size, mirror=False):
    im = Image.open(fetch_glyph(code)).convert('RGBA')
    white = Image.new('RGBA', im.size, (255, 255, 255, 255))
    white.alpha_composite(im)
    gray = white.convert('L')
    # crop to the ink so thin content like the walking person fills its box
    mask = gray.point(lambda p: 255 if p < 250 else 0)
    bbox = mask.getbbox()
    if bbox:
        pad = 14
        bbox = (max(0, bbox[0] - pad), max(0, bbox[1] - pad),
                min(gray.width, bbox[2] + pad), min(gray.height, bbox[3] + pad))
        gray = gray.crop(bbox)
    if mirror:
        gray = ImageOps.mirror(gray)
    # fit inside a square of `size` keeping the aspect ratio
    scale = size / max(gray.width, gray.height)
    target = (max(1, round(gray.width * scale)), max(1, round(gray.height * scale)))
    return gray.resize(target, Image.Resampling.LANCZOS)


def beckon_arcs(card):
    """Small inward-curling arcs at the fingertips, like the beckoning curl."""
    d = ImageDraw.Draw(card)
    for cx, cy, a0 in ((168, 88, -110), (196, 78, -80)):
        r = 18
        box = [cx - r, cy - r, cx + r, cy + r]
        d.arc(box, a0, a0 + 100, fill=0, width=6)
    return card


POSTPROCESS = {}


def compose(card_id, placements):
    card = Image.new('L', (WIDTH, HEIGHT), 255)
    for code, cx, cy, size, mirror in placements:
        glyph = load_glyph(code, size, mirror)
        card.paste(glyph, (round(cx - glyph.width / 2), round(cy - glyph.height / 2)))
    hook = POSTPROCESS.get(card_id)
    if hook:
        hook(card)
    return card


def save_all(outdir):
    outdir.mkdir(parents=True, exist_ok=True)
    for card_id, placements in sorted(CARDS.items()):
        compose(card_id, placements).save(outdir / f'{card_id}.png')
    return len(CARDS)


def check(outdir):
    failures, rows = [], []
    for card_id in sorted(CARDS):
        path = outdir / f'{card_id}.png'
        if not path.exists():
            failures.append(f'{card_id}: missing')
            continue
        im = Image.open(path).convert('L')
        if im.size != (WIDTH, HEIGHT):
            failures.append(f'{card_id}: size {im.size} != {(WIDTH, HEIGHT)}')
            continue
        inv = ImageOps.invert(im).point(lambda p: 255 if p >= 100 else 0)
        bbox = inv.getbbox()
        if bbox is None:
            failures.append(f'{card_id}: blank image')
            continue
        left, top, right, bottom = bbox
        if left <= 1 or right >= WIDTH - 1:
            failures.append(f'{card_id}: ink touches the side edges x[{left},{right})')
        if top <= HOP_HEADROOM:
            failures.append(f'{card_id}: ink reaches the hop headroom y[{top},{bottom})')
        if bottom >= HEIGHT - 48:
            failures.append(f'{card_id}: ink reaches the caption strip y[{top},{bottom})')
        ratio = sum(1 for p in im.getdata() if p < 128) / (WIDTH * HEIGHT)
        rows.append(f'{card_id}: bbox {right - left}x{bottom - top} ink {ratio * 100:.1f}%')
    for row in rows:
        print(row)
    for failure in failures:
        print(f'FAIL {failure}')
    if failures:
        raise SystemExit(1)
    print(f'\nall {len(CARDS)} openmoji talk cards pass')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true', help='validate without writing')
    args = parser.parse_args()
    if args.check:
        check(OUTDIR)
        return
    count = save_all(OUTDIR)
    print(f'wrote {count} openmoji talk cards to {OUTDIR}')


if __name__ == '__main__':
    main()
