import json
import unittest
from pathlib import Path

from generate_yomimon_schedule import main as generate_schedule
from yomimon_curriculum import MONTHS

DECK = Path(__file__).resolve().parents[1]


class MonthlyCurriculumTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        published = json.loads((DECK / 'yomimon.json').read_text(encoding='utf-8'))
        cls.published = {code: (korean, english)
                         for group in published for code, korean, english in group['cards']}
        cls.vietnamese = json.loads((DECK / 'yomimon-vietnamese.json').read_text(encoding='utf-8'))

    def test_approved_month_one_starters(self):
        names = lambda ids: [self.published[code][1] for code in ids]
        monday = MONTHS[0][0]
        self.assertEqual(names(monday[0][:5]),
                         ['Dog', 'Cat', 'Rabbit', 'Parrot', 'Duck'])
        self.assertEqual(names(monday[1][:2]), ['Ball', 'Shoes'])
        self.assertEqual(names(monday[2][:5]),
                         ['Banana', 'Apple', 'Orange', 'Strawberry', 'Watermelon'])

        self.assertEqual(names(MONTHS[0][1][0]),
                         ['Eye', 'Nose', 'Mouth', 'Ear', 'Hand', 'Foot'])
        self.assertEqual(names(MONTHS[0][1][1]), ['Pig', 'Sheep', 'Mouse'])
        self.assertEqual(names(MONTHS[0][1][2]), ['Bus', 'Train', 'Bicycle'])

        self.assertEqual(names(MONTHS[0][3][0]), ['Flower', 'Tree', 'Sun', 'Moon', 'Star'])
        self.assertEqual(names(MONTHS[0][4][0]),
                         ['Umbrella', 'Chair', 'Bed', 'Cup', 'Tissue'])
        self.assertEqual(names(MONTHS[0][5][0]),
                         ['Rice', 'Sausage', 'Ice cream', 'Yogurt', 'Milk', 'Cake'])
        self.assertEqual(names(MONTHS[0][6][2]), ['Kick scooter'])

    def test_cards_are_unique_published_and_labeled(self):
        ids = [code for month in MONTHS for day in month for lesson in day for code in lesson]
        self.assertEqual(len(ids), len(set(ids)))
        self.assertTrue(all(code in self.published for code in ids))
        self.assertTrue(all(self.vietnamese[code].strip() for code in ids))

    def test_monthly_sizes_and_exclusions(self):
        sizes = [sum(len(lesson) for day in month for lesson in day) for month in MONTHS]
        self.assertEqual(sizes, [86, 46, 38, 33])
        ids = {code for month in MONTHS for day in month for lesson in day for code in lesson}
        for color in range(233, 241):
            self.assertNotIn(f'{color:04d}', ids)

    def test_generated_schedule_matches_curriculum(self):
        include = DECK.parent / 'firmware/main/yomimon_schedule.inc'
        before = include.read_bytes() if include.exists() else None
        generate_schedule(include)
        self.assertEqual(include.read_bytes(), before if before is not None else include.read_bytes())
        counts = [
            [[len(lesson) for lesson in day] for day in month]
            for month in MONTHS
        ]
        text = include.read_text()
        for row in counts[0]:
            self.assertIn('{' + ', '.join(map(str, row)) + '},', text)
        self.assertIn('constexpr unsigned kTotalCards = 203;', text)


if __name__ == '__main__':
    unittest.main()
