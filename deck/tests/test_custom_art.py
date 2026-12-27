import subprocess
import sys
import unittest
from pathlib import Path

DECK = Path(__file__).resolve().parents[1]


class CustomArtTests(unittest.TestCase):
    def test_openmoji_talk_cards_validate(self):
        result = subprocess.run(
            [sys.executable, str(DECK / 'build_talk_openmoji.py'), '--check'],
            capture_output=True, text=True, cwd=DECK.parent,
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn('all 22 openmoji talk cards pass', result.stdout)


    def test_custom_art_validates(self):
        result = subprocess.run(
            [sys.executable, str(DECK / 'build_custom_art.py'), '--check'],
            capture_output=True, text=True, cwd=DECK.parent,
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn('all 20 custom cards pass', result.stdout)


if __name__ == '__main__':
    unittest.main()
