import hashlib
import hmac
import unittest

from make_update_manifest import canonical, valid_device_url
from packbits import packbits, unpackbits


class UpdateManifestTests(unittest.TestCase):
    def test_canonical_text_matches_device_format(self):
        firmware = {
            'url': 'http://server/monica.bin',
            'size': 1234,
            'sha256': 'ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad',
        }
        deck = {
            'url': 'http://server/deck.bin',
            'size': 4567,
            'sha256': 'e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855',
        }
        screen = {
            'url': 'http://server/sleep-screen.rle',
            'size': 890,
            'sha256': '11' * 32,
        }
        text = canonical(7, firmware, deck, screen)
        self.assertEqual(
            text,
            b'monica-update-v1\n'
            b'version=7\n'
            b'firmware.url=http://server/monica.bin\n'
            b'firmware.size=1234\n'
            b'firmware.sha256=ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad\n'
            b'deck.url=http://server/deck.bin\n'
            b'deck.size=4567\n'
            b'deck.sha256=e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855\n'
            b'screen.url=http://server/sleep-screen.rle\n'
            b'screen.size=890\n'
            b'screen.sha256=1111111111111111111111111111111111111111111111111111111111111111\n')
        key = bytes(range(1, 33))
        self.assertEqual(
            hmac.new(key, text, hashlib.sha256).hexdigest(),
            'be8cf8120767f1558767dded47d0c07a78aaeb08c4142981be8d0e37b6de8a4f')


    def test_packbits_round_trip(self):
        data = bytes((index * 37 + index // 29) & 0xff for index in range(400 * 300 // 8))
        self.assertEqual(unpackbits(packbits(data), len(data)), data)
        with self.assertRaises(ValueError):
            unpackbits(b'\x02abc', len(data))
        with self.assertRaises(ValueError):
            unpackbits(b'\x82a', 2)

    def test_device_urls(self):
        self.assertTrue(valid_device_url('http://192.168.1.20/manifest.json'))
        self.assertTrue(valid_device_url('http://dell.local:8000/a/b/manifest.json?x=1'))
        self.assertFalse(valid_device_url('https://dell.local/manifest.json'))
        self.assertFalse(valid_device_url('http:///manifest.json'))
        self.assertFalse(valid_device_url('http://dell.local:/manifest.json'))
        self.assertFalse(valid_device_url('http://dell.local:0/manifest.json'))
        self.assertFalse(valid_device_url('http://dell.local:65536/manifest.json'))
        self.assertFalse(valid_device_url('http://dell.local:abc/manifest.json'))
        self.assertFalse(valid_device_url('http://user@dell.local/manifest.json'))
        self.assertFalse(valid_device_url('http://' + 'a' * 96 + '/manifest.json'))


if __name__ == '__main__':
    unittest.main()
