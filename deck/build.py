import argparse
import io
import subprocess
import sys
from array import array
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from tempfile import TemporaryDirectory
from xml.etree import ElementTree as ET

from PIL import Image, ImageDraw, ImageFilter, ImageFont, ImageOps

from captions import HOP_HEADROOM, PICTURE_HEIGHT, caption_payloads
from validate import AUDIO, BUDGET, DECK, FRAME_BYTES, HEADER_BYTES, HEIGHT, LENGTH, RECORD, WIDTH
from validate import clip_key, load_manifest, require, validate_blob

VOICES = ('Samantha', 'Yuna', 'Linh')
RATE = AUDIO['voice_rate_wpm']
SAMPLE_RATE = AUDIO['sample_rate_hz']
ASSETS = DECK / 'assets'
GENERATED = DECK / 'generated'


def trim_edges(pcm, *, leading_ms=25, trailing_ms=45):
    samples = array('h', pcm)
    if sys.byteorder != 'little':
        samples.byteswap()
    window = SAMPLE_RATE // 200
    active = []
    for start in range(0, len(samples), window):
        block = samples[start:start + window]
        if sum(sample * sample for sample in block) >= len(block) * 60**2:
            active.append(start)
    require(active, 'Synthesized speech has no audible samples')
    start = max(0, active[0] - SAMPLE_RATE * leading_ms // 1000)
    stop = min(len(samples), active[-1] + window + SAMPLE_RATE * trailing_ms // 1000)
    return pcm[start * 2:stop * 2]


def synthesize(language, label, path):
    subprocess.run(['say', '-v', VOICES[language], '-r', str(RATE), '-o', str(path), label],
                   check=True, timeout=30)
    return decode_speech(path)


def decode_speech(path):
    pcm = subprocess.run(['ffmpeg', '-nostdin', '-v', 'error', '-threads', '1', '-i', str(path),
                          '-ac', '1', '-ar', str(SAMPLE_RATE), '-c:a', 'pcm_s16le', '-f', 's16le', 'pipe:1'],
                         check=True, capture_output=True, timeout=30).stdout
    return len(pcm), trim_edges(pcm)


def make_speech(cards, languages=range(len(VOICES))):
    keys = list(dict.fromkeys((language, card.speech[language]) for card in cards for language in languages))
    print(f'Synthesizing {len(keys)} unique clips at rate {RATE}', flush=True)
    with TemporaryDirectory(dir=GENERATED) as temporary, ThreadPoolExecutor(max_workers=6) as workers:
        jobs = {key: workers.submit(synthesize, *key, Path(temporary) / f'{index}.aiff')
                for index, key in enumerate(keys)}
        results = {key: job.result() for key, job in jobs.items()}
    untrimmed_bytes = sum(size for size, _ in results.values())
    return {key: clip for key, (_, clip) in results.items()}, untrimmed_bytes


def planned_size(cards, speech, untrimmed_bytes, captions):
    frames = len({card.art_key for card in cards})
    pcm_bytes = sum(map(len, speech.values()))
    overhead = HEADER_BYTES + frames * FRAME_BYTES + len(speech) * LENGTH.size
    size = overhead + pcm_bytes + sum(map(len, captions.values()))
    print(f'{frames} frames; {len(speech)} clips; {pcm_bytes:,} PCM bytes after edge trimming '
          f'({untrimmed_bytes:,} before)', flush=True)
    print(f'Packed deck: {size:,} bytes ({size / 2**20:.2f} MiB) of {BUDGET:,} bytes', flush=True)
    require(size <= BUDGET, f'Raw PCM deck exceeds its flash partition by {size - BUDGET:,} bytes')
    return size


def render_drawings():
    namespace = 'http://www.w3.org/2000/svg'
    ET.register_namespace('', namespace)
    tag = lambda name: f'{{{namespace}}}{name}'
    drawings = {path.stem: path.read_bytes() for path in (ASSETS / 'openmoji').glob('*.svg')}
    for path in sorted(ASSETS.glob('*.svg')):
        sheet = ET.parse(path).getroot()
        definitions = sheet.find(tag('defs'))
        for group in sheet.findall(tag('g')):
            name = group.attrib['id']
            require(name not in drawings, f'Duplicate picture source for {name}')
            art = ET.Element(tag('svg'), sheet.attrib)
            ET.SubElement(art, tag('style')).text = (
                'g { fill: white; stroke: black; stroke-width: 3; '
                'stroke-linecap: round; stroke-linejoin: round } .dots { stroke-width: 5 }'
            )
            if definitions is not None:
                art.append(definitions)
            art.append(group)
            drawings[name] = ET.tostring(art)
    return drawings


def render_line_card(card, drawings):
    key = card.art_key.replace(':', '-').replace(' ', '-')
    starter = ASSETS / 'starter' / f'{key}.png'
    if starter.exists():
        with Image.open(starter) as original:
            require(original.size == (WIDTH, HEIGHT) and original.mode == '1', f'Invalid starter frame {starter}')
            return original.tobytes()

    word = card.word.replace(' ', '-')
    source = ASSETS / 'starter' / f'{word}.png'
    if source.exists():
        with Image.open(source) as original:
            art = original.convert('L')
    else:
        require(word in drawings, f'Missing illustration for {card.word}')
        png = subprocess.run(['rsvg-convert', '-w', '480', '-b', 'white'], input=drawings[word],
                             check=True, capture_output=True, timeout=10).stdout
        with Image.open(io.BytesIO(png)) as original:
            art = original.convert('L')
    bounds = ImageOps.invert(art).point(lambda pixel: 255 if pixel >= 100 else 0).getbbox()
    require(bounds, f'Blank illustration for {card.word}')
    area_left = 150 if card.letter else 25
    area_width = WIDTH - area_left - 25
    art = ImageOps.contain(art.crop(bounds), (area_width, 222), Image.Resampling.LANCZOS)
    frame = Image.new('L', (WIDTH, HEIGHT), 255)
    frame.paste(art, (area_left + (area_width - art.width) // 2, (HEIGHT - art.height) // 2))
    if card.letter:
        font = ImageFont.truetype('Arial Bold.ttf', 128)
        ImageDraw.Draw(frame).text((78, HEIGHT // 2), card.letter, font=font, fill=0, anchor='mm')
    return frame.point(lambda pixel: 255 if pixel >= 160 else 0, mode='1').tobytes()


def render_card(card, drawings):
    source = ASSETS / 'refined' / f"{card.word.replace(' ', '-')}.svg"
    frame = Image.new('L', (WIDTH, HEIGHT), 255)
    if source.exists():
        png = subprocess.run(['rsvg-convert', str(source)], check=True, capture_output=True, timeout=10).stdout
        with Image.open(io.BytesIO(png)) as original:
            art = original.convert('L')
        if card.letter:
            art.thumbnail((245, 206), Image.Resampling.LANCZOS)
            frame.paste(art, (151, (HEIGHT - art.height) // 2))
            font = ImageFont.truetype('Arial Bold.ttf', 128)
            ImageDraw.Draw(frame).text((78, 150), card.letter, font=font, fill=0, anchor='mm')
        else:
            frame.paste(art.resize((364, 273), Image.Resampling.LANCZOS), (18, 13))
    else:
        base = Image.frombytes('1', (WIDTH, HEIGHT), render_line_card(card, drawings))
        frame = base.convert('L').filter(ImageFilter.MinFilter(3))
    return frame.point(lambda pixel: 255 if pixel >= 160 else 0, mode='1').tobytes()


def picture_with_caption_space(card, drawings):
    original = Image.frombytes('1', (WIDTH, HEIGHT), render_card(card, drawings))
    area_height = PICTURE_HEIGHT - HOP_HEADROOM
    picture = ImageOps.contain(original.convert('L'), (WIDTH, area_height), Image.Resampling.LANCZOS)
    frame = Image.new('1', (WIDTH, HEIGHT), 1)
    frame.paste(picture.point(lambda pixel: 255 if pixel >= 160 else 0, mode='1'),
                ((WIDTH - picture.width) // 2, HOP_HEADROOM + (area_height - picture.height) // 2))
    return frame.tobytes()


def pack(cards, speech, drawings, *, header=b'MON1', captions=None):
    record_start = len(header)
    blob = bytearray(header + bytes(len(cards) * RECORD.size))
    frames, clips = {}, {}
    for index, card in enumerate(cards):
        if card.art_key not in frames:
            frames[card.art_key] = len(blob)
            blob.extend(drawings[card.art_key])
        offsets = [frames[card.art_key]]
        for language, label in enumerate(card.speech):
            key = clip_key(card, language, publisher_speech=header[:4] == b'MON4')
            if key not in clips:
                clips[key] = len(blob)
                pcm = speech[key]
                blob.extend(LENGTH.pack(len(pcm)))
                if captions is not None:
                    blob.extend(captions[language, label])
                blob.extend(pcm)
            offsets.append(clips[key])
        RECORD.pack_into(blob, record_start + index * RECORD.size, *offsets)
    return blob


def main():
    parser = argparse.ArgumentParser(description='Build the weekly picture, speech and caption deck.')
    parser.add_argument('--measure', action='store_true', help='Synthesize and measure PCM before rendering pictures.')
    args = parser.parse_args()
    cards = load_manifest()
    GENERATED.mkdir(exist_ok=True)
    drawings = render_drawings() if not args.measure else {}
    frames = {} if args.measure else {card.art_key: picture_with_caption_space(card, drawings)
                                      for card in dict.fromkeys(cards)}
    captions = caption_payloads(cards)
    speech, untrimmed_bytes = make_speech(cards)
    expected_size = planned_size(cards, speech, untrimmed_bytes, captions)
    if not args.measure:
        blob = pack(cards, speech, frames, header=b'MON3', captions=captions)
        require(len(blob) == expected_size, 'Packed size differs from measured size')
        validate_blob(blob, cards)
        write_deck(blob)


def write_deck(blob, output=GENERATED):
    with TemporaryDirectory(dir=output) as temporary:
        packed = Path(temporary) / 'deck.bin'
        packed.write_bytes(blob)
        packed.replace(output / 'deck.bin')


if __name__ == '__main__':
    main()
