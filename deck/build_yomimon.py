import argparse
import io
import json
import struct
import sys
from array import array
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from tempfile import TemporaryDirectory
from urllib.request import Request, urlopen

from PIL import Image, ImageDraw, ImageFont, ImageOps

from build import GENERATED, decode_speech, make_speech, pack, write_deck
from captions import HOP_HEADROOM, PICTURE_HEIGHT, caption_payloads
from custom_cards import CUSTOM_LABELS
from generate_yomimon_schedule import main as generate_schedule
from validate import BUDGET, DECK, HEIGHT, WIDTH, Card, require, validate_blob
from yomimon_curriculum import MONTHS

PHOTO_URL = 'https://www.yomimon.net/card/pics/'
SPEECH_URL = 'https://www.yomimon.net/card/sound/'
RECORDINGS = GENERATED / 'yomimon-recordings'
PHOTOS = GENERATED / 'yomimon-photos'
PREVIEWS = GENERATED / 'yomimon-previews'


def fetch_media(url):
    request = Request(url, headers={'User-Agent': 'Monica-NOTE4/1.0'})
    with urlopen(request, timeout=25) as response:
        return response.read()


def load_catalog():
    published = [entry for group in json.loads((DECK / 'yomimon.json').read_text(encoding='utf-8'))
                 for entry in group['cards']]
    published = {code: (korean, english) for code, korean, english in published}
    vietnamese = json.loads((DECK / 'yomimon-vietnamese.json').read_text(encoding='utf-8'))
    cards = []
    for month in MONTHS:
        for day in month:
            for lesson in day:
                for code in lesson:
                    if code.startswith(('TALK', 'SHAPE')):
                        english, korean, vietnamese_label = CUSTOM_LABELS[code]
                    else:
                        korean, english = published[code]
                        vietnamese_label = vietnamese[code]
                    cards.append(Card(code, '', (english, korean, vietnamese_label)))
    require(len(cards) == 273, 'Unexpected monthly curriculum size')
    require(all(label and label.strip() == label for card in cards for label in card.speech),
            'Missing or malformed Yomimon label')
    return cards

def load_photo(code):
    path = PHOTOS / f'{code}.jpg'
    if path.exists():
        with Image.open(path, formats=['JPEG']) as source:
            return ImageOps.exif_transpose(source)
    content = fetch_media(PHOTO_URL + path.name)
    with Image.open(io.BytesIO(content), formats=['JPEG']) as source:
        photo = ImageOps.exif_transpose(source)
    path.write_bytes(content)
    return photo


def render_custom(card):
    path = DECK / 'assets/custom' / f'{card.word}.png'
    require(path.exists(), f'Missing custom artwork {path}')
    with Image.open(path) as source:
        art = source.convert('L')
    require(art.size == (WIDTH, HEIGHT), f'Invalid custom artwork size {path}')
    bounds = ImageOps.invert(art).point(lambda pixel: 255 if pixel >= 100 else 0).getbbox()
    require(bounds, f'Blank custom artwork {path}')
    area_height = PICTURE_HEIGHT - HOP_HEADROOM
    art = ImageOps.contain(art.crop(bounds), (WIDTH - 40, area_height), Image.Resampling.LANCZOS)
    frame = Image.new('L', (WIDTH, HEIGHT), 255)
    frame.paste(art, ((WIDTH - art.width) // 2, HOP_HEADROOM + (area_height - art.height) // 2))
    return frame.point(lambda pixel: 255 if pixel >= 160 else 0, mode='1')


def render_photo(card, *, captioned=False):
    if card.word.startswith(('TALK', 'SHAPE')):
        return render_custom(card)
    photo = load_photo(card.word).convert('L')
    top = HOP_HEADROOM if captioned else 0
    area_height = PICTURE_HEIGHT - top if captioned else HEIGHT
    photo = ImageOps.contain(photo, (WIDTH, area_height), Image.Resampling.LANCZOS)
    frame = Image.new('L', (WIDTH, HEIGHT), 255)
    frame.paste(photo, ((WIDTH - photo.width) // 2, top + (area_height - photo.height) // 2))
    return frame.convert('1')


def publisher_clip(key):
    language, code = key
    # The companion player uses 11 for Korean words and 13 for English words.
    filename = f'{code}_{(13, 11)[language]}.mp3'
    path = RECORDINGS / filename
    if path.exists():
        return decode_speech(path)[1]
    with TemporaryDirectory(dir=RECORDINGS) as temporary:
        downloaded = Path(temporary) / filename
        downloaded.write_bytes(fetch_media(SPEECH_URL + filename))
        _, pcm = decode_speech(downloaded)
        downloaded.replace(path)
    return pcm


def catalog_speech(cards):
    RECORDINGS.mkdir(parents=True, exist_ok=True)
    publisher_cards = [card for card in cards if not card.word.startswith(('TALK', 'SHAPE'))]
    keys = [(language, card.word) for card in publisher_cards for language in (0, 1)]
    with ThreadPoolExecutor(max_workers=5) as workers:
        speech = dict(zip(keys, workers.map(publisher_clip, keys)))
    vietnamese, _ = make_speech(publisher_cards, languages=(2,))
    speech.update(vietnamese)
    # Custom Talk/Shapes cards have no publisher recordings, so all three languages are generated.
    custom_cards = [card for card in cards if card.word.startswith(('TALK', 'SHAPE'))]
    custom, _ = make_speech(custom_cards)
    for card in custom_cards:
        for language in range(2):
            speech[language, card.word] = custom[language, card.speech[language]]
        speech[2, card.speech[2]] = custom[2, card.speech[2]]
    return speech


def encode_sample(sample):
    magnitude = min(abs(sample), 32635) + 132
    exponent = magnitude.bit_length() - 8
    mantissa = (magnitude >> (exponent + 3)) & 15
    sign = 128 if sample < 0 else 0
    return (sign | (exponent << 4) | mantissa) ^ 255


def encode_speech(speech):
    lookup = bytes(encode_sample(sample) for sample in range(-32768, 32768))
    encoded = {}
    for key, pcm in speech.items():
        samples = array('h', pcm)
        if sys.byteorder != 'little':
            samples.byteswap()
        encoded[key] = bytes(lookup[sample + 32768] for sample in samples)
    return encoded


def main():
    parser = argparse.ArgumentParser(description='Build the monthly Yomimon NOTE4 photo deck.')
    actions = parser.add_mutually_exclusive_group()
    actions.add_argument('--photos-only', action='store_true', help='Export all monochrome cards as PNGs.')
    actions.add_argument('--validate', action='store_true', help='Validate the generated Yomimon deck.')
    args = parser.parse_args()
    # The deck and firmware consume the same generated month/count/offset tables.
    generate_schedule()
    cards = load_catalog()
    if args.validate:
        blob = (GENERATED / 'deck.bin').read_bytes()
    else:
        PHOTOS.mkdir(parents=True, exist_ok=True)
        with ThreadPoolExecutor(max_workers=5) as workers:
            images = list(workers.map(lambda card: render_photo(card, captioned=not args.photos_only), cards))
        if args.photos_only:
            PREVIEWS.mkdir(exist_ok=True)
            for card, image in zip(cards, images):
                image.save(PREVIEWS / f'{card.word}.png')
            print(f'{len(images)} monochrome cards in {PREVIEWS}')
            return

        frames = {card.art_key: image.tobytes() for card, image in zip(cards, images)}
        captions = caption_payloads(cards)
        speech = catalog_speech(cards)
        header = b'MON4' + struct.pack('<I', len(cards))
        blob = pack(cards, encode_speech(speech), frames, header=header, captions=captions)

    frames, clips, _ = validate_blob(blob, cards)
    if not args.validate:
        write_deck(blob)
    print(f'{frames} photos, {clips} clips, {len(blob):,} bytes ({BUDGET - len(blob):,} free of 14 MiB)')


if __name__ == '__main__':
    main()
