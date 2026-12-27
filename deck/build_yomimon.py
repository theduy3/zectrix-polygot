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

from bedtime_cards import BEDTIME_LABELS, BEDTIME_SETS
from build import GENERATED, decode_speech, make_speech, pack, trim_edges, write_deck
from calming_cards import CALM_LABELS, CALM_SETS
from captions import HOP_HEADROOM, PICTURE_HEIGHT, caption_payloads
from custom_cards import CUSTOM_LABELS
from family_portraits import FAMILY_DIR, FAMILY_LABELS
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


def family_curriculum(private_labels=FAMILY_LABELS):
    calm_sets = CALM_SETS if CALM_LABELS.keys() <= private_labels.keys() else ((),)
    bedtime_sets = BEDTIME_SETS if BEDTIME_LABELS.keys() <= private_labels.keys() else ((),)
    first = [[[*FAMILY_LABELS, *calm_sets[index % len(calm_sets)], *day[0]],
              *day[1:-1], [*day[-1], *bedtime_sets[index % len(bedtime_sets)]]]
             for index, day in enumerate(MONTHS[0])]
    return [first, *MONTHS[1:]]


def load_catalog(curriculum=MONTHS, private_labels=FAMILY_LABELS):
    published = [entry for group in json.loads((DECK / 'yomimon.json').read_text(encoding='utf-8'))
                 for entry in group['cards']]
    published = {code: (korean, english) for code, korean, english in published}
    vietnamese = json.loads((DECK / 'yomimon-vietnamese.json').read_text(encoding='utf-8'))
    cards = []
    for month in curriculum:
        for day in month:
            for lesson in day:
                for code in lesson:
                    if code in private_labels:
                        english, korean, vietnamese_label = private_labels[code]
                    elif code in CUSTOM_LABELS:
                        english, korean, vietnamese_label = CUSTOM_LABELS[code]
                    else:
                        korean, english = published[code]
                        vietnamese_label = vietnamese[code]
                    cards.append(Card(code, '', (english, korean, vietnamese_label)))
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


def render_photo(card, *, captioned=False, family=False):
    if family and card.word == 'TALK017':
        path = FAMILY_DIR / 'TALK017.png'
        require(path.is_file(), 'Generate Victoria’s family-deck baby portrait first')
        with Image.open(path) as source:
            photo = source.convert('L')
    elif card.word.startswith(('TALK', 'SHAPE')):
        return render_custom(card)
    elif card.word in FAMILY_LABELS or card.word in CALM_LABELS or card.word in BEDTIME_LABELS:
        with Image.open(FAMILY_DIR / f'{card.word}.png') as source:
            photo = source.convert('L')
    else:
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
    local_labels = CUSTOM_LABELS | FAMILY_LABELS | CALM_LABELS | BEDTIME_LABELS
    publisher_cards = [card for card in cards if card.word not in local_labels]
    keys = [(language, card.word) for card in publisher_cards for language in (0, 1)]
    with ThreadPoolExecutor(max_workers=5) as workers:
        speech = dict(zip(keys, workers.map(publisher_clip, keys)))
    vietnamese, _ = make_speech(publisher_cards, languages=(2,))
    speech.update(vietnamese)
    # Custom Talk/Shapes cards have no publisher recordings, so all three languages are generated.
    custom_cards = [card for card in cards if card.word in local_labels]
    custom, _ = make_speech(custom_cards)
    for card in custom_cards:
        for language, label in enumerate(card.speech):
            clip = custom[language, label]
            if card.word in BEDTIME_LABELS or card.word in CALM_LABELS:
                clip = trim_edges(clip, leading_ms=10, trailing_ms=15)
            speech[language, card.word if language < 2 else label] = clip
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
    parser.add_argument('--family', action='store_true', help='Use the local portraits and private schedule.')
    parser.add_argument('--calming', action='store_true', help='Include the local calming cards in the family deck.')
    parser.add_argument('--bedtime', action='store_true', help='Include the local bedtime cards in the family deck.')
    args = parser.parse_args()
    if (args.calming or args.bedtime) and not args.family:
        parser.error('--calming and --bedtime require --family')
    output = FAMILY_DIR if args.family else GENERATED
    labels = dict(FAMILY_LABELS)
    if args.calming:
        labels.update(CALM_LABELS)
    if args.bedtime:
        labels.update(BEDTIME_LABELS)
    curriculum = family_curriculum(labels) if args.family else MONTHS
    if args.family:
        require((FAMILY_DIR / 'sleep-screen.bin').is_file(), 'Generate private portraits first')
        generate_schedule(FAMILY_DIR / 'family_schedule.inc', curriculum=curriculum)
    else:
        generate_schedule()
    cards = load_catalog(curriculum, labels)
    if args.validate:
        blob = (output / 'deck.bin').read_bytes()
    else:
        PHOTOS.mkdir(parents=True, exist_ok=True)
        with ThreadPoolExecutor(max_workers=5) as workers:
            images = list(workers.map(lambda card: render_photo(card, captioned=not args.photos_only, family=args.family), cards))
        if args.photos_only:
            previews = output / PREVIEWS.name
            previews.mkdir(exist_ok=True)
            for card, image in zip(cards, images):
                image.save(previews / f'{card.word}.png')
            print(f'{len(images)} monochrome cards in {previews}')
            return

        frames = {card.art_key: image.tobytes() for card, image in zip(cards, images)}
        captions = caption_payloads(cards)
        speech = catalog_speech(cards)
        header = b'MON4' + struct.pack('<I', len(cards))
        blob = pack(cards, encode_speech(speech), frames, header=header, captions=captions)

    frames, clips, _ = validate_blob(blob, cards)
    if not args.validate:
        write_deck(blob, output)
    print(f'{frames} photos, {clips} clips, {len(blob):,} bytes ({BUDGET - len(blob):,} free of 14 MiB)')


if __name__ == '__main__':
    main()
