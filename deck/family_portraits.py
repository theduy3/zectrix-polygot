import argparse
from pathlib import Path

from PIL import Image, ImageDraw, ImageOps

from captions import caption_font
from packbits import packbits
from validate import DECK, HEIGHT, WIDTH

FAMILY_DIR = DECK / 'generated' / 'family'
FAMILY_LABELS = {
    'FAM01': ('Grandpa', '외할아버지', 'Ông Ngoại'),
    'FAM02': ('Grandma', '외할머니', 'Bà Ngoại'),
    'FAM03': ('Uncle Vũ', '부 삼촌', 'Chú Vũ'),
    'FAM04': ('Kem', '켐', 'Kem'),
    'FAM05': ('Aunt Hương', '흐엉 고모', 'Cô Hương'),
}

# Crop boxes as fractions of each source photo: (left, top, right, bottom).
# PORTRAITS entries regenerate one card from one whole photo. GROUP_CROPS cuts
# several people out of a single group photo; those coordinates are specific to
# the original family group composition.
PORTRAITS = {
    # Victoria laughing with Grandpa in front of the mall Christmas tree.
    'sleep-screen': ('victoria', (.310, .120, .680, .600)),
    # Mall Christmas tree photos.
    'FAM01': ('grandpa', (.452, .545, .695, .765)),
    'FAM02': ('grandma', (.478, .640, .665, .805)),
    'victoria-mall': ('grandpa', (.200, .580, .470, .750)),
}
GROUP_CROPS = {
    'FAM03': (.385, .453, .501, .633),
    'FAM04': (.618, .472, .704, .642),
    'FAM05': (.686, .416, .787, .590),
}


def gamma(image, factor):
    lut = [min(255, round((index / 255) ** factor * 255)) for index in range(256)]
    return image.point(lut)


def portrait(image, bounds, size, gamma_factor=1.15):
    box = tuple(round(fraction * extent) for fraction, extent in zip(bounds, image.size * 2))
    cropped = image.crop(box).convert('L')
    fitted = ImageOps.fit(cropped, size, Image.Resampling.LANCZOS)
    # Slightly deepened midtones keep faces legible after 1-bit dithering.
    return gamma(ImageOps.autocontrast(fitted, cutoff=1), gamma_factor)


def load_photo(path):
    with Image.open(path) as source:
        image = ImageOps.exif_transpose(source)
        if image.mode == 'RGBA':
            # Transparent cutouts composite onto white before grayscale conversion.
            background = Image.new('RGB', image.size, (255, 255, 255))
            background.paste(image, (0, 0), image)
            return background
        return image.convert('RGB')


def sleep_screen(victoria):
    panel = Image.new('RGB', (WIDTH, HEIGHT), (255, 255, 255))

    # Victoria's cutout keeps its transparent silhouette; transparent pixels
    # composite onto the white panel, never onto a black background.
    box = tuple(round(fraction * extent) for fraction, extent in zip(PORTRAITS['sleep-screen'][1], victoria.size * 2))
    cutout = victoria.crop(box) if victoria.mode == 'RGBA' else None
    if cutout is None:
        fitted = portrait(victoria, PORTRAITS['sleep-screen'][1], (128, 168))
        panel.paste(fitted.convert('RGB'), (16, 42))
    else:
        max_height, max_width = 168, 140
        scale = min(max_width / cutout.width, max_height / cutout.height)
        size = (round(cutout.width * scale), round(cutout.height * scale))
        cutout = cutout.resize(size, Image.Resampling.LANCZOS)
        # Composite the cutout over white, then deepen midtones for 1-bit dithering.
        white = Image.new('RGB', size, (255, 255, 255))
        white.paste(cutout, (0, 0), cutout)
        grayscale = gamma(ImageOps.autocontrast(white.convert('L'), cutoff=1), 1.15)
        panel.paste(grayscale.convert('RGB'), (16 + (140 - size[0]) // 2, 42))

    draw = ImageDraw.Draw(panel)
    draw.text((200, 20), 'Sleeping', font=caption_font(0, 25), fill=0, anchor='mm')

    # Device diagram: the side buttons sit on the right edge, marked ▲ and ▼.
    left, top = 232, 46
    body_w, body_h = 118, 150
    draw.rounded_rectangle([left, top, left + body_w, top + body_h], radius=10, outline=0, width=2)
    screen_inset = 12
    sx0, sy0 = left + screen_inset, top + screen_inset + 4
    sx1, sy1 = left + body_w - screen_inset, top + body_h - screen_inset - 4
    draw.rectangle([sx0, sy0, sx1, sy1], outline=0, width=1)
    # Sleeping moon in the device screen.
    mcx, mcy, mr = (sx0 + sx1) // 2, (sy0 + sy1) // 2 - 8, 20
    draw.ellipse([mcx - mr, mcy - mr, mcx + mr, mcy + mr], fill=0)
    draw.ellipse([mcx - mr + 10, mcy - mr - 6, mcx + mr + 10, mcy + mr - 6], fill=255)
    for star_x, star_y in ((sx0 + 14, sy0 + 14), (sx1 - 18, sy0 + 22), (sx0 + 20, sy1 - 30)):
        draw.line([(star_x - 4, star_y), (star_x + 4, star_y)], fill=0, width=2)
        draw.line([(star_x, star_y - 4), (star_x, star_y + 4)], fill=0, width=2)
    button_w, button_h, button_gap = 12, 30, 12
    bx0 = left + body_w - 2
    for index, triangle in enumerate((-1, 1)):
        by0 = top + 44 + index * (button_h + button_gap)
        draw.rounded_rectangle([bx0, by0, bx0 + button_w, by0 + button_h], radius=3, fill=0)
        cx, cy = bx0 + button_w // 2, by0 + button_h // 2
        half, height = 4, 4
        if triangle < 0:
            draw.polygon([(cx - half, cy + 3), (cx + half, cy + 3), (cx, cy - height)], fill=255)
        else:
            draw.polygon([(cx - half, cy - 3), (cx + half, cy - 3), (cx, cy + height)], fill=255)
    arrow_y = top + 44 + button_h + button_gap // 2
    draw.text((left + body_w // 2, top + body_h + 16), 'hold', font=caption_font(0, 15), fill=0, anchor='mm')

    # Wake instructions in all three languages, one line each.
    lines = [
        (0, 230, 'Hold ▲ + ▼ together to wake'),
        (1, 257, '▲와 ▼를 같이 길게 누르세요'),
        (2, 284, 'Nhấn giữ ▲ và ▼ cùng lúc'),
    ]
    for language, y, line in lines:
        face = caption_font(language, 21)
        assert draw.textlength(line, font=face) <= 392, line
        draw.text((200, y), line, font=face, anchor='mm', fill=0)
    return panel.convert('1')

def main():
    parser = argparse.ArgumentParser(description='Create private Note 4 portraits and sleep screen.')
    parser.add_argument('--victoria', type=Path, help='Victoria portrait for the sleep screen')
    parser.add_argument('--grandpa', type=Path, help='Mall photo containing Grandpa and Victoria')
    parser.add_argument('--grandma', type=Path, help='Photo containing Grandma')
    parser.add_argument('--group', type=Path, help='Original group photo for FAM03–FAM05')
    args = parser.parse_args()
    if not any((args.victoria, args.grandpa, args.grandma, args.group)):
        parser.error('give at least one photo')
    FAMILY_DIR.mkdir(mode=0o700, parents=True, exist_ok=True)

    if args.grandpa:
        grandpa = load_photo(args.grandpa)
        portrait(grandpa, PORTRAITS['FAM01'][1], (218, 240)).save(FAMILY_DIR / 'FAM01.png')
        portrait(grandpa, PORTRAITS['victoria-mall'][1], (218, 240), gamma_factor=1.35).save(FAMILY_DIR / 'TALK017.png')
    if args.grandma:
        portrait(load_photo(args.grandma), PORTRAITS['FAM02'][1], (218, 240)).save(FAMILY_DIR / 'FAM02.png')
    if args.group:
        group = load_photo(args.group)
        for code, bounds in GROUP_CROPS.items():
            portrait(group, bounds, (218, 240)).save(FAMILY_DIR / f'{code}.png')
    if args.victoria:
        screen = sleep_screen(load_photo(args.victoria))
        screen.save(FAMILY_DIR / 'sleep-screen.png')
        const_sleep = screen.tobytes()
        (FAMILY_DIR / 'sleep-screen.bin').write_bytes(const_sleep)
        (FAMILY_DIR / 'sleep-screen.rle').write_bytes(packbits(const_sleep))


if __name__ == '__main__':
    main()
