import argparse
import subprocess
from pathlib import Path
from tempfile import TemporaryDirectory

from PIL import Image

from family_portraits import FAMILY_DIR

CALM_CARDS = {
    'CALM01': (('I’m mad', '화났어', 'Con giận'), (79, 147, 204, 271)),
    'CALM02': (('Take a deep breath', '깊게 숨 쉬기', 'Hít thở sâu'), (246, 147, 370, 271)),
    'CALM03': (('Drink water', '물 마시기', 'Uống nước'), (411, 147, 536, 271)),
    'CALM04': (('Count to ten', '열까지 세기', 'Đếm đến mười'), (578, 147, 703, 271)),
    'CALM05': (('Go to the calm corner', '쉬는 곳에 가기', 'Đến góc thư giãn'), (744, 147, 870, 271)),
    'CALM06': (('Build something', '뭔가 만들기', 'Làm một món đồ'), (162, 321, 288, 446)),
    'CALM07': (('Play with dough', '점토로 놀기', 'Chơi đất nặn'), (329, 321, 454, 446)),
    'CALM08': (('Go for a walk', '산책하기', 'Đi dạo'), (495, 321, 620, 446)),
    'CALM09': (('Color a picture', '색칠하기', 'Tô màu'), (661, 321, 786, 446)),
}
CALM_LABELS = {code: labels for code, (labels, _) in CALM_CARDS.items()}
CALM_SETS = (('CALM01', 'CALM02', 'CALM03'), ('CALM04', 'CALM05', 'CALM06'),
             ('CALM07', 'CALM08', 'CALM09'))


def crop_worksheet(pdf, reference_size, cards):
    width, height = reference_size
    scale = 2
    with TemporaryDirectory() as directory:
        page = Path(directory) / 'page'
        subprocess.run(['pdftoppm', '-f', '1', '-l', '1', '-scale-to', str(max(reference_size) * scale),
                        '-singlefile', '-png', str(pdf), str(page)], check=True)
        with Image.open(page.with_suffix('.png')) as image:
            if abs(image.width - width * scale) > 4 or abs(image.height - height * scale) > 4:
                raise ValueError(f'Unexpected worksheet dimensions: {image.size}')
            FAMILY_DIR.mkdir(mode=0o700, parents=True, exist_ok=True)
            for code, (_, box) in cards.items():
                image.crop(tuple(value * scale for value in box)).save(FAMILY_DIR / f'{code}.png')


def main():
    parser = argparse.ArgumentParser(description='Crop the supplied When I’m Mad I Can worksheet.')
    parser.add_argument('pdf', type=Path)
    args = parser.parse_args()
    crop_worksheet(args.pdf, (950, 535), CALM_CARDS)


if __name__ == '__main__':
    main()
