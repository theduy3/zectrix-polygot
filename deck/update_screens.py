from pathlib import Path

from PIL import Image, ImageDraw

from captions import caption_font
from packbits import packbits
from validate import HEIGHT, WIDTH

GENERATED = Path(__file__).resolve().parent / "generated" / "update-screens"
ROOT = Path(__file__).resolve().parent.parent / 'firmware' / 'main'


def write_screen(name, sections):
    panel = Image.new('L', (WIDTH, HEIGHT), 255)
    draw = ImageDraw.Draw(panel)
    y = 58
    for language, lines, size, gap in sections:
        font = caption_font(language, size)
        for line in lines:
            draw.text((WIDTH // 2, y), line, font=font, fill=0, anchor='mm')
            y += size + 7
        y += gap
    image = panel.convert('1')
    data = image.tobytes()
    assert len(data) == WIDTH * HEIGHT // 8
    GENERATED.mkdir(parents=True, exist_ok=True)
    (GENERATED / f'{name}.bin').write_bytes(data)
    (ROOT / f'{name}.rle').write_bytes(packbits(data))


def main():
    write_screen('update-screen', [
        (0, ['Wi-Fi update', 'Do not power off'], 27, 19),
        (1, ['Wi-Fi 업데이트', '전원을 유지하세요'], 24, 19),
        (2, ['Cập nhật Wi-Fi', 'Giữ nguồn điện'], 24, 0),
    ])
    write_screen('update-failed-screen', [
        (0, ['Update failed', 'Check Wi-Fi and server'], 27, 19),
        (1, ['업데이트 실패', 'Wi-Fi와 서버를 확인하세요'], 23, 19),
        (2, ['Cập nhật thất bại', 'Kiểm tra Wi-Fi và máy chủ'], 22, 0),
    ])


if __name__ == '__main__':
    main()
