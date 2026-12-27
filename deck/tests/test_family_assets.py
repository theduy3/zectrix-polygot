import sys
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest import mock

from PIL import Image

import build_yomimon
import family_portraits
from bedtime_cards import BEDTIME_LABELS
from build_yomimon import family_curriculum
from calming_cards import CALM_LABELS
from family_portraits import FAMILY_LABELS, PORTRAITS
from generate_yomimon_schedule import main as generate_schedule
from validate import Card


class FamilyAssetTests(unittest.TestCase):
    def test_maternal_grandparent_labels(self):
        self.assertEqual(FAMILY_LABELS['FAM01'], ('Grandpa', '외할아버지', 'Ông Ngoại'))
        self.assertEqual(FAMILY_LABELS['FAM02'], ('Grandma', '외할머니', 'Bà Ngoại'))

    def test_grandpa_photo_generates_victoria_baby_portrait(self):
        with TemporaryDirectory() as temporary:
            root = Path(temporary)
            photo = root / 'grandpa.jpg'
            Image.new('RGB', (1000, 800), (240, 240, 240)).save(photo)
            with mock.patch.object(family_portraits, 'FAMILY_DIR', root / 'out'), \
                    mock.patch.object(sys, 'argv', ['family_portraits.py', '--grandpa', str(photo)]):
                family_portraits.main()
            for name in ('FAM01.png', 'TALK017.png'):
                with Image.open(root / 'out' / name) as generated:
                    self.assertEqual(generated.size, (218, 240))

    def test_committed_family_schedule_matches_generator(self):
        labels = dict(FAMILY_LABELS)
        labels.update(CALM_LABELS)
        labels.update(BEDTIME_LABELS)
        with TemporaryDirectory() as temporary:
            generated = Path(temporary) / 'family_schedule.inc'
            generate_schedule(generated, curriculum=family_curriculum(labels))
            committed = Path(__file__).resolve().parents[2] / 'firmware/main/family_schedule.inc'
            self.assertEqual(committed.read_bytes(), generated.read_bytes())

    def test_family_baby_card_requires_and_uses_victoria_portrait(self):
        card = Card('TALK017', '', ('Baby', '아가', 'em bé'))
        with TemporaryDirectory() as temporary:
            root = Path(temporary)
            with mock.patch.object(build_yomimon, 'FAMILY_DIR', root):
                with self.assertRaisesRegex(ValueError, 'baby portrait'):
                    build_yomimon.render_photo(card, family=True)
                Image.new('L', (218, 240), 0).save(root / 'TALK017.png')
                image = build_yomimon.render_photo(card, family=True)
            self.assertEqual(image.getpixel((5, 5)), 255)
            self.assertEqual(image.getpixel((200, 150)), 0)
            self.assertNotEqual(image.tobytes(), build_yomimon.render_photo(card).tobytes())


if __name__ == '__main__':
    unittest.main()
