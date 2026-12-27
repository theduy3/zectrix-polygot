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


def load_photo(path, preserve_alpha=False):
    with Image.open(path) as source:
        image = ImageOps.exif_transpose(source)
        if image.mode == 'RGBA':
            if preserve_alpha:
                return image
            # Transparent cutouts composite onto white before grayscale conversion.
            background = Image.new('RGB', image.size, (255, 255, 255))
            background.paste(image, (0, 0), image)
            return background
        return image.convert('RGB')


def sleep_screen(victoria):
    panel = Image.new('RGB', (WIDTH, HEIGHT), (255, 255, 255))

    # Use the complete Christmas artwork without cropping. Transparent pixels
    # composite onto the white panel, never onto a black background.
    max_width, max_height = 232, 252
    scale = min(max_width / victoria.width, max_height / victoria.height)
    size = (round(victoria.width * scale), round(victoria.height * scale))
    artwork = victoria.resize(size, Image.Resampling.LANCZOS)
    if artwork.mode == 'RGBA':
        white = Image.new('RGB', size, (255, 255, 255))
        white.paste(artwork, (0, 0), artwork)
        artwork = white
    grayscale = gamma(ImageOps.autocontrast(artwork.convert('L'), cutoff=1), 1.15)
    panel.paste(grayscale.convert('RGB'), (8, (HEIGHT - size[1]) // 2))

    draw = ImageDraw.Draw(panel)
    right = WIDTH - 8
    draw.text((right, 8), 'Sleeping', font=caption_font(0, 21), fill=0, anchor='ra')
    lines = [
        (0, 42, 'Hold ▲ + ▼'),
        (0, 64, 'together to wake'),
        (1, 92, '▲와 ▼를 같이'),
        (1, 114, '길게 누르세요'),
        (2, 142, 'Nhấn giữ ▲ và ▼'),
        (2, 164, 'cùng lúc'),
    ]
    for language, y, line in lines:
        face = caption_font(language, 16)
        assert draw.textlength(line, font=face) <= 142, line
        draw.text((right, y), line, font=face, anchor='ra', fill=0)

    # Motion streaks lead into a bold arrow aimed at the physical side buttons.
    for x, y in ((252, 176), (264, 164), (272, 186)):
        draw.line([(x, y), (x + 18, y + 18)], fill=0, width=2)
    draw.line([(286, 198), (368, 264)], fill=0, width=5)
    draw.polygon([(386, 280), (360, 272), (374, 256)], fill=0)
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
        screen = sleep_screen(load_photo(args.victoria, preserve_alpha=True))
        screen.save(FAMILY_DIR / 'sleep-screen.png')
        const_sleep = screen.tobytes()
        (FAMILY_DIR / 'sleep-screen.bin').write_bytes(const_sleep)
        (FAMILY_DIR / 'sleep-screen.rle').write_bytes(packbits(const_sleep))


if __name__ == '__main__':
    main()
