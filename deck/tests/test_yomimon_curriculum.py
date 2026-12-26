import json
import unittest
from pathlib import Path

from custom_cards import CUSTOM_LABELS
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
        self.assertEqual([CUSTOM_LABELS[x][0] for x in monday[0]],
                         ['Hello', 'Bye-bye', 'Yes', 'No', 'Thank you', 'Please'])
        self.assertEqual(names(monday[1][:5]),
                         ['Dog', 'Cat', 'Rabbit', 'Parrot', 'Duck'])
        self.assertEqual(names(monday[2][:2]), ['Ball', 'Shoes'])
        self.assertEqual(names(monday[3][:5]),
                         ['Banana', 'Apple', 'Orange', 'Strawberry', 'Watermelon'])

        self.assertEqual([CUSTOM_LABELS[x][0] for x in MONTHS[0][1][0]],
                         ['Hello', 'Bye-bye', 'Yes', 'No', 'More', 'All done'])
        self.assertEqual(names(MONTHS[0][1][1]),
                         ['Eye', 'Nose', 'Mouth', 'Ear', 'Hand', 'Foot'])
        self.assertEqual(names(MONTHS[0][1][2]), ['Pig', 'Sheep', 'Mouse'])
        self.assertEqual(names(MONTHS[0][1][3]), ['Bus', 'Train', 'Bicycle'])

        self.assertEqual([CUSTOM_LABELS[x][0] for x in MONTHS[0][2][4]],
                         ['Circle', 'Square', 'Triangle'])
        self.assertEqual(names(MONTHS[0][3][1]), ['Flower', 'Tree', 'Sun', 'Moon', 'Star'])
        self.assertEqual([CUSTOM_LABELS[x][0] for x in MONTHS[0][4][0]],
                         ['Hello', 'Bye-bye', 'Yes', 'No', 'Mommy', 'Daddy'])
        self.assertEqual(names(MONTHS[0][4][1]),
                         ['Umbrella', 'Chair', 'Bed', 'Cup', 'Tissue'])
        self.assertEqual([CUSTOM_LABELS[x][0] for x in MONTHS[0][5][0]],
                         ['Hello', 'Bye-bye', 'Yes', 'No', 'Grandma', 'Grandpa'])
        self.assertEqual(names(MONTHS[0][5][1]),
                         ['Rice', 'Sausage', 'Ice cream', 'Yogurt', 'Milk', 'Cake'])
        self.assertEqual([CUSTOM_LABELS[x][0] for x in MONTHS[0][6][4]],
                         ['Star', 'Diamond', 'Oval'])
        self.assertEqual(names(MONTHS[0][6][3]), ['Kick scooter'])

    def test_family_and_communication_are_prioritized(self):
        shape_days = [2, 3, 6]
        for day in range(7):
            self.assertTrue(MONTHS[0][day][0][0].startswith('TALK'))
        for day in shape_days:
            self.assertTrue(MONTHS[0][day][4][0].startswith('SHAPE'))
        self.assertEqual([MONTHS[0][day][0][:4] for day in range(1, 7)],
                         [MONTHS[0][0][0][:4]] * 6)
        family = {'TALK013', 'TALK014', 'TALK015', 'TALK016'}
        month_one = {card for day in MONTHS[0] for lesson in day for card in lesson}
        self.assertTrue(family <= month_one)

    def test_cards_are_unique_published_and_labeled(self):
        ids = [code for month in MONTHS for day in month for lesson in day for code in lesson]
        self.assertGreater(len(ids), len(set(ids)))
        non_talk = [code for code in ids if not code.startswith('TALK')]
        self.assertEqual(len(non_talk), len(set(non_talk)))
        self.assertTrue(all(code in self.published or code in CUSTOM_LABELS for code in ids))
        self.assertTrue(all((code in CUSTOM_LABELS and CUSTOM_LABELS[code][2].strip()) or
                            (code not in CUSTOM_LABELS and self.vietnamese[code].strip())
                            for code in ids))

    def test_monthly_sizes_and_exclusions(self):
        sizes = [sum(len(lesson) for day in month for lesson in day) for month in MONTHS]
        self.assertEqual(sizes, [144, 50, 46, 33])
        ids = {code for month in MONTHS for day in month for lesson in day for code in lesson}
        for color in range(233, 241):
            self.assertNotIn(f'{color:04d}', ids)

    def test_generated_schedule_matches_curriculum(self):
        include = DECK.parent / 'firmware/main/yomimon_schedule.inc'
        temporary = DECK / 'generated/test-yomimon-schedule.inc'
        temporary.parent.mkdir(exist_ok=True)
        generate_schedule(temporary)
        self.assertEqual(temporary.read_bytes(), include.read_bytes())
        counts = [
            [[len(lesson) for lesson in day] for day in month]
            for month in MONTHS
        ]
        text = include.read_text()
        for row in counts[0]:
            self.assertIn('{' + ', '.join(map(str, row)) + '},', text)
        self.assertIn('constexpr unsigned kTotalCards = 273;', text)


if __name__ == '__main__':
    unittest.main()
