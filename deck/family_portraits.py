import argparse
from pathlib import Path

from PIL import Image, ImageDraw, ImageOps

from captions import caption_font
from packbits import packbits
from validate import DECK, HEIGHT, WIDTH

FAMILY_DIR = DECK / 'generated' / 'family'
FAMILY_LABELS = {
    'FAM01': ('Grandpa', '친할아버지', 'Ông Nội'),
    'FAM02': ('Grandma', '친할머니', 'Bà Nội'),
    'FAM03': ('Uncle Vũ', '부 삼촌', 'Chú Vũ'),
    'FAM04': ('Kem', '켐', 'Kem'),
    'FAM05': ('Aunt Hương', '흐엉 고모', 'Cô Hương'),
}


def portrait(image, bounds, size):
    box = tuple(round(fraction * extent) for fraction, extent in zip(bounds, image.size * 2))
    cropped = image.crop(box).convert('L')
    return ImageOps.autocontrast(ImageOps.fit(cropped, size, Image.Resampling.LANCZOS), cutoff=1)


def load_photo(path):
    with Image.open(path) as source:
        return ImageOps.exif_transpose(source).convert('RGB')


def sleep_screen(victoria):
    panel = Image.new('L', (WIDTH, HEIGHT), 255)
    panel.paste(portrait(victoria, (.27, .304, .83, .693), (151, 245)), (13, 27))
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
    parser.add_argument('victoria', type=Path)
    parser.add_argument('grandpa', type=Path)
    parser.add_argument('group', type=Path)
    args = parser.parse_args()
    victoria, grandpa, group = map(load_photo, (args.victoria, args.grandpa, args.group))
    crops = {
        'FAM01': (grandpa, (.178, .395, .405, .784)),
        'FAM02': (group, (.490, .451, .600, .628)),
        'FAM03': (group, (.385, .453, .501, .633)),
        'FAM04': (group, (.618, .472, .704, .642)),
        'FAM05': (group, (.686, .416, .787, .590)),
    }
    FAMILY_DIR.mkdir(mode=0o700, parents=True, exist_ok=True)
    for code, (image, bounds) in crops.items():
        portrait(image, bounds, (218, 240)).save(FAMILY_DIR / f'{code}.png')
    screen = sleep_screen(victoria)
    screen.save(FAMILY_DIR / 'sleep-screen.png')
    const_sleep = screen.tobytes()
    (FAMILY_DIR / 'sleep-screen.bin').write_bytes(const_sleep)
    (FAMILY_DIR / 'sleep-screen.rle').write_bytes(packbits(const_sleep))


if __name__ == '__main__':
    main()
