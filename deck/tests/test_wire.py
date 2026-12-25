import struct
import unittest

from validate import Card, validate_blob


class DeckWireFormatTests(unittest.TestCase):
    def setUp(self):
        self.cards = [Card('cat', '', ('cat', '고양이', 'mèo'))] * 196
        frame_at = 4 + 196 * 16
        english_at = frame_at + 15_000
        offsets = struct.pack('<IIII', frame_at, english_at, english_at + 8, english_at + 16)
        frame = b'\x7f' + b'\xff' * 14_999
        clip = b'\x04\x00\x00\x00\x57\x03\xaf\xfa'
        self.blob = bytearray(b'MON1' + offsets * 196 + frame + clip * 3)
        self.english_at = english_at

    def test_accepts_valid_offsets_and_reused_assets(self):
        frames, clips, _ = validate_blob(self.blob, self.cards)
        self.assertEqual((frames, clips), (1, 3))

    def test_rejects_frame_offset_into_header(self):
        struct.pack_into('<I', self.blob, 4, 100)
        with self.assertRaises(ValueError):
            validate_blob(self.blob, self.cards)

    def test_rejects_truncated_last_clip(self):
        with self.assertRaises(ValueError):
            validate_blob(self.blob[:-1], self.cards)

    def test_rejects_odd_length_pcm(self):
        struct.pack_into('<I', self.blob, self.english_at, 3)
        with self.assertRaises(ValueError):
            validate_blob(self.blob, self.cards)

    def test_rejects_language_swap_on_a_reused_word(self):
        struct.pack_into('<II', self.blob, 24, self.english_at + 8, self.english_at)
        with self.assertRaises(ValueError):
            validate_blob(self.blob, self.cards)

    def test_rejects_overlapping_clip_data(self):
        struct.pack_into('<I', self.blob, self.english_at, 8)
        with self.assertRaises(ValueError):
            validate_blob(self.blob, self.cards)

    def test_rejects_unreferenced_bytes(self):
        with self.assertRaises(ValueError):
            validate_blob(self.blob + b'\x00', self.cards)


if __name__ == '__main__':
    unittest.main()
