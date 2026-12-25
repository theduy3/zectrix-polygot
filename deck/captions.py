import os
from functools import lru_cache

from PIL import Image, ImageDraw, ImageFont, ImageOps

from validate import CAPTION_COLUMNS, CAPTION_HEIGHT, HEIGHT, WIDTH, require

PICTURE_HEIGHT = HEIGHT - CAPTION_HEIGHT
HOP_HEADROOM = 12
FONT_PATHS = ('Arial Bold.ttf', '/System/Library/Fonts/AppleSDGothicNeo.ttc', 'Arial Bold.ttf')


@lru_cache(maxsize=None)
def caption_font(language, size):
    path = os.environ.get('MONICA_CAPTION_FONT') or FONT_PATHS[language]
    return ImageFont.truetype(path, size)


def fit_caption(draw, language, label, width):
    words = label.split()
    layouts = [(label,)] + [(' '.join(words[:i]), ' '.join(words[i:])) for i in range(1, len(words))]
    for size in range(24, 13, -1):
        font = caption_font(language, size)
        for lines in layouts:
            boxes = [draw.textbbox((0, 0), line, font=font) for line in lines]
            height = sum(bottom - top for _, top, _, bottom in boxes) + 3 * (len(lines) - 1)
            if height <= CAPTION_HEIGHT - 8 and all(right - left <= width for left, _, right, _ in boxes):
                return font, lines, boxes, height
    raise ValueError(f'Caption does not fit on the NOTE4: {label}')


def render_caption(language, label):
    start, end = CAPTION_COLUMNS[language]
    center = (start + end) * 4
    strip = Image.new('1', (WIDTH, CAPTION_HEIGHT), 1)
    draw = ImageDraw.Draw(strip)
    font, lines, boxes, height = fit_caption(draw, language, label, (end - start) * 8 - 8)
    y = (CAPTION_HEIGHT - height) // 2
    for line, (left, top, right, bottom) in zip(lines, boxes):
        draw.text((center - (right - left) // 2 - left, y - top), line, fill=0, font=font)
        y += bottom - top + 3
    ink = ImageOps.invert(strip.convert('L')).getbbox()
    require(ink, f'Empty caption: {label}')
    left, top, right, bottom = ink
    left = left // 8 * 8
    right = (right + 7) // 8 * 8
    pixels = strip.crop((left, top, right, bottom))
    return bytes((left // 8, top, pixels.width // 8, pixels.height)) + pixels.tobytes()


def caption_payloads(cards):
    keys = dict.fromkeys(key for card in cards for key in enumerate(card.speech))
    return {key: render_caption(*key) for key in keys}
