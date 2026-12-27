import argparse
from pathlib import Path

from calming_cards import crop_worksheet

BEDTIME_CARDS = {
    'BED01': (('Put toys away', '장난감 정리하기', 'Dọn đồ chơi'), (58, 260, 255, 415)),
    'BED02': (('Take a bath', '목욕하기', 'Đi tắm'), (290, 258, 488, 416)),
    'BED03': (('Put on pajamas', '잠옷 입기', 'Mặc đồ ngủ'), (530, 260, 701, 416)),
    'BED04': (('Brush teeth', '이 닦기', 'Đánh răng'), (76, 500, 228, 647)),
    'BED05': (('Brush hair', '머리 빗기', 'Chải tóc'), (298, 496, 480, 645)),
    'BED06': (('Go potty', '화장실 가기', 'Đi vệ sinh'), (528, 490, 701, 647)),
    'BED07': (('Read a story', '책 읽기', 'Đọc truyện'), (59, 729, 255, 880)),
    'BED08': (('Sing a lullaby', '자장가 부르기', 'Hát ru'), (290, 735, 484, 876)),
    'BED09': (('Goodnight hug', '잘 자라고 안아 주기', 'Ôm chúc ngủ ngon'), (538, 722, 695, 886)),
}
BEDTIME_LABELS = {code: labels for code, (labels, _) in BEDTIME_CARDS.items()}
BEDTIME_SETS = (('BED01', 'BED02', 'BED03'), ('BED04', 'BED05', 'BED06'),
                ('BED07', 'BED08', 'BED09'))


def main():
    parser = argparse.ArgumentParser(description='Crop the supplied Ms. Rachel bedtime checklist.')
    parser.add_argument('pdf', type=Path)
    args = parser.parse_args()
    crop_worksheet(args.pdf, (773, 1000), BEDTIME_CARDS)


if __name__ == '__main__':
    main()
