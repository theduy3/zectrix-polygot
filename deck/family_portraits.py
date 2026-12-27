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
    'sleep-screen': ('victoria', (.285, .640, .430, .773)),
    # Mall Christmas tree photos.
    'FAM01': ('grandpa', (.452, .545, .695, .765)),
    'FAM02': ('grandma', (.478, .640, .665, .805)),
    'victoria-mall': ('grandpa', (.205, .590, .488, .850)),
}
GROUP_CROPS = {
    'FAM03': (.385, .453, .501, .633),
    'FAM04': (.618, .472, .704, .642),
    'FAM05': (.686, .416, .787, .590),
}


def gamma(image, factor):
    lut = [min(255, round((index / 255) ** factor * 255)) for index in range(256)]
    return image.point(lut)


def portrait(image, bounds, size):
    box = tuple(round(fraction * extent) for fraction, extent in zip(bounds, image.size * 2))
    cropped = image.crop(box).convert('L')
    fitted = ImageOps.fit(cropped, size, Image.Resampling.LANCZOS)
    # Slightly deepened midtones keep faces legible after 1-bit dithering.
    return gamma(ImageOps.autocontrast(fitted, cutoff=1), 1.15)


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
    panel = Image.new('L', (WIDTH, HEIGHT), 255)
    panel.paste(portrait(victoria, PORTRAITS['sleep-screen'][1], (151, 245)), (13, 27))
    draw = ImageDraw.Draw(panel)
    draw.text((278, 41), 'Sleeping', font=caption_font(0, 25), fill=0, anchor='mm')
    draw.text((278, 80), '▲ + ▼', font=caption_font(0, 25), fill=0, anchor='mm')
    draw.line((184, 104, 382, 104), fill=0, width=1)
    lines = [
        (1, 131, '위·아래 버튼을'),
        (1, 158, '같이 길게 누르세요'),
        (2, 207, 'Nhấn giữ cùng lúc'),
        (2, 234, 'nút Lên và Xuống'),
    ]
    for language, y, line in lines:
        face = caption_font(language, 21)
        assert draw.textlength(line, font=face) <= 212
        draw.text((278, y), line, font=face, anchor='mm', fill=0)
    return panel.convert('1')


def main():
    parser = argparse.ArgumentParser(description='Create private Note 4 portraits and sleep screen.')
    parser.add_argument('--victoria', type=Path, help='Victoria portrait for the sleep screen')
    parser.add_argument('--grandpa', type=Path, help='Photo containing Grandpa')
    parser.add_argument('--grandma', type=Path, help='Photo containing Grandma')
    parser.add_argument('--group', type=Path, help='Original group photo for FAM03–FAM05')
    args = parser.parse_args()
    if not any((args.victoria, args.grandpa, args.grandma, args.group)):
        parser.error('give at least one photo')
    FAMILY_DIR.mkdir(mode=0o700, parents=True, exist_ok=True)

    if args.grandpa:
        portrait(load_photo(args.grandpa), PORTRAITS['FAM01'][1], (218, 240)).save(FAMILY_DIR / 'FAM01.png')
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
