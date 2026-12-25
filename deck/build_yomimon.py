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
from validate import BUDGET, DECK, HEIGHT, WIDTH, Card, require, validate_blob

PHOTO_URL = 'https://www.yomimon.net/card/pics/'
SPEECH_URL = 'https://www.yomimon.net/card/sound/'
RECORDINGS = GENERATED / 'yomimon-recordings'
PHOTOS = GENERATED / 'yomimon-photos'
PREVIEWS = GENERATED / 'yomimon-previews'
CATEGORY_SIZES = (50, 16, 40, 30, 18, 12, 40, 10, 16, 8)


def fetch_media(url):
    request = Request(url, headers={'User-Agent': 'Monica-NOTE4/1.0'})
    with urlopen(request, timeout=25) as response:
        return response.read()


def load_catalog():
    catalog = json.loads((DECK / 'yomimon.json').read_text(encoding='utf-8'))
    vietnamese = json.loads((DECK / 'yomimon-vietnamese.json').read_text(encoding='utf-8'))
    require(tuple(len(group['cards']) for group in catalog) == CATEGORY_SIZES,
            'Unexpected Yomimon category sizes')
    entries = [entry for group in catalog for entry in group['cards']]
    ids = {f'{number:04d}' for number in range(1, sum(CATEGORY_SIZES) + 1)}
    require({code for code, _, _ in entries} == ids == vietnamese.keys(), 'Expected Yomimon cards 0001–0240')
    cards = [Card(code, '', (english, korean, vietnamese[code])) for code, korean, english in entries]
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


def render_photo(card, *, color=False, captioned=False):
    photo = load_photo(card.word).convert('L')
    top = HOP_HEADROOM if captioned else 0
    area_height = PICTURE_HEIGHT - top if captioned else HEIGHT - (52 if color else 0)
    photo = ImageOps.contain(photo, (WIDTH, area_height), Image.Resampling.LANCZOS)
    frame = Image.new('L', (WIDTH, HEIGHT), 255)
    frame.paste(photo, ((WIDTH - photo.width) // 2, top + (area_height - photo.height) // 2))
    if color and not captioned:
        ImageDraw.Draw(frame).text((WIDTH // 2, HEIGHT - 26), card.speech[0], fill=0,
                                   font=ImageFont.load_default(size=26), anchor='mm')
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
    keys = [(language, card.word) for card in cards for language in (0, 1)]
    with ThreadPoolExecutor(max_workers=5) as workers:
        speech = dict(zip(keys, workers.map(publisher_clip, keys)))
    vietnamese, _ = make_speech(cards, languages=(2,))
    speech.update(vietnamese)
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
    parser = argparse.ArgumentParser(description='Build the Yomimon 240-card NOTE4 photo deck.')
    actions = parser.add_mutually_exclusive_group()
    actions.add_argument('--photos-only', action='store_true', help='Export all monochrome cards as PNGs.')
    actions.add_argument('--validate', action='store_true', help='Validate the generated Yomimon deck.')
    args = parser.parse_args()
    cards = load_catalog()
    if args.validate:
        blob = (GENERATED / 'deck.bin').read_bytes()
    else:
        PHOTOS.mkdir(parents=True, exist_ok=True)
        color_ids = {card.word for card in cards[-CATEGORY_SIZES[-1]:]}
        with ThreadPoolExecutor(max_workers=5) as workers:
            images = list(workers.map(lambda card: render_photo(card, color=card.word in color_ids,
                                                                 captioned=not args.photos_only), cards))
        if args.photos_only:
            PREVIEWS.mkdir(exist_ok=True)
            for card, image in zip(cards, images):
                image.save(PREVIEWS / f'{card.word}.png')
            print(f'{len(images)} monochrome cards in {PREVIEWS}')
            return

        frames = {card.art_key: image.tobytes() for card, image in zip(cards, images)}
        captions = caption_payloads(cards)
        speech = catalog_speech(cards)
        header = b'MON4' + struct.pack('<10I', *CATEGORY_SIZES)
        blob = pack(cards, encode_speech(speech), frames, header=header, captions=captions)

    frames, clips, _ = validate_blob(blob, cards, category_sizes=CATEGORY_SIZES)
    if not args.validate:
        write_deck(blob)
    print(f'{frames} photos, {clips} clips, {len(blob):,} bytes ({BUDGET - len(blob):,} free of 14 MiB)')


if __name__ == '__main__':
    main()
