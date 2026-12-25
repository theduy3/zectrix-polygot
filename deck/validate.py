import json
import string
import struct
from dataclasses import dataclass
from pathlib import Path

DECK = Path(__file__).resolve().parent
WEEKDAYS = ('Monday', 'Tuesday', 'Wednesday', 'Thursday', 'Friday', 'Saturday', 'Sunday')
TOPICS = ('Animals', 'Fruit', 'ABC', 'Toys', 'Body Parts', 'Food & Drinks', 'Everyday Objects')
ABC = ('ABCD', 'EFGH', 'IJKL', 'MNOP', 'QRST', 'UVWX', 'YZET')
STARTER = (
    ('dog', 'cat', 'duck', 'bird'),
    ('banana', 'apple', 'orange', 'grapes'),
    ('A:apple', 'B:ball', 'C:cat', 'D:duck'),
    ('ball', 'bear', 'blocks', 'toy car'),
    ('nose', 'eyes', 'hand', 'foot'),
    ('water', 'milk', 'rice', 'bread'),
    ('book', 'spoon', 'shoe', 'cup'),
)
AUDIO = {'format': 's16le', 'sample_rate_hz': 16000, 'channels': 1,
         'passes': 1, 'between_languages_ms': 750, 'voice_rate_wpm': 115}
RECORD = struct.Struct('<4I')
LENGTH = struct.Struct('<I')
SLOTS = 196
HEADER_BYTES = 4 + SLOTS * RECORD.size
WIDTH, HEIGHT = 400, 300
CAPTION_HEIGHT = 48
CAPTION_HEADER_BYTES = 4
# Byte-aligned column bounds in English, Korean, Vietnamese order.
CAPTION_COLUMNS = ((16, 34), (0, 16), (34, 50))
FRAME_BYTES = WIDTH * HEIGHT // 8
BUDGET = 0xE00000


@dataclass(frozen=True)
class Card:
    word: str
    letter: str
    speech: tuple[str, str, str]

    @property
    def art_key(self):
        return f'{self.letter}:{self.word}' if self.letter else self.word


def require(condition, message):
    if not condition:
        raise ValueError(message)


def load_manifest(path=DECK / 'manifest.json'):
    manifest = json.loads(path.read_text(encoding='utf-8'))
    require(manifest['weekdays'] == list(WEEKDAYS), 'Week must start on Monday')
    require(manifest['topics'] == list(TOPICS), 'Invalid topic names or order')
    require(manifest['audio'] == AUDIO, 'Invalid PCM format or playback timing')
    week, words = manifest['week'], manifest['words']
    require(len(week) == len(WEEKDAYS), 'Expected seven days')
    require(week[0] == [list(group) for group in STARTER], 'Monday must preserve the approved starter')
    cards = []
    for day, groups in zip(WEEKDAYS, week):
        require(len(groups) == len(TOPICS), f'{day}: expected seven topics')
        for topic, group in zip(TOPICS, groups):
            require(len(group) == 4 and len(set(group)) == 4, f'{day} {topic}: expected four distinct cards')
            for key in group:
                letter, _, word = key.rpartition(':')
                require(word in words, f'{day} {topic}: no labels for {word}')
                translations = words[word]
                require(isinstance(translations, list) and len(translations) == 2
                        and all(isinstance(label, str) and label.strip() == label and label for label in translations),
                        f'{word}: expected Korean and Vietnamese labels')
                if topic == 'ABC':
                    require(len(letter) == 1 and letter in string.ascii_uppercase and word.startswith(letter.lower()),
                            f'{day}: {key} must pair a letter with a matching English word')
                else:
                    require(not letter, f'{day} {topic}: unexpected letter on {key}')
                cards.append(Card(word, letter, (word, *translations)))
    for topic_index, topic in enumerate(TOPICS):
        groups = [frozenset(day[topic_index]) for day in week]
        require(len(set(groups)) == len(WEEKDAYS), f'{topic}: repeated weekday set')
        abc_index = TOPICS.index('ABC')
        if topic_index != abc_index:
            require(len(set.union(*(set(group) for group in groups))) == 28, f'{topic}: repeated weekday card')
    abc = [card for card in cards if card.letter]
    require(''.join(card.letter for card in abc) == ''.join(ABC), 'Expected A–Z followed by E and T review')
    require(abc[-2:] == [abc[4], abc[19]], 'Sunday E and T must reuse the original cards')
    require(set(words) == {card.word for card in cards}, 'Unused vocabulary in manifest')
    return cards


def clip_key(card, language, *, publisher_speech=False):
    return language, card.word if publisher_speech and language < 2 else card.speech[language]


def validate_blob(blob, cards, *, category_sizes=()):
    publisher_speech = blob[:4] == b'MON4'
    captioned = blob[:4] in (b'MON3', b'MON4')
    if category_sizes:
        header = (b'MON4' if captioned else b'MON2') + struct.pack(f'<{len(category_sizes)}I', *category_sizes)
        slots = sum(category_sizes)
        sample_bytes, silence = 1, (0x7f, 0xff)
    else:
        header = b'MON3' if captioned else b'MON1'
        slots = SLOTS
        sample_bytes, silence = 2, (0,)
    header_bytes = len(header) + slots * RECORD.size
    require(len(cards) == slots, f'Expected {slots} manifest slots')
    require(len(blob) >= header_bytes and blob[:len(header)] == header, 'Invalid deck header')
    frames = {}
    clips = {}
    ranges = {}
    durations = [[], [], []]

    def register(assets, key, offset, size):
        if key in assets:
            require(assets[key] == offset, f'{key}: repeated reference must reuse its offset')
            return
        require(offset not in ranges, f'{key}: unexpected shared offset {offset}')
        assets[key] = offset
        ranges[offset] = offset + size

    for index, card in enumerate(cards):
        frame, *speech = RECORD.unpack_from(blob, len(header) + index * RECORD.size)
        require(header_bytes <= frame <= len(blob) - FRAME_BYTES, f'Slot {index}: frame out of bounds')
        if card.art_key not in frames:
            pixels = blob[frame:frame + FRAME_BYTES]
            require(any(pixels) and pixels != b'\xff' * FRAME_BYTES, f'Slot {index}: blank frame')
        register(frames, card.art_key, frame, FRAME_BYTES)
        for language, (offset, label) in enumerate(zip(speech, card.speech)):
            key = clip_key(card, language, publisher_speech=publisher_speech)
            require(header_bytes <= offset <= len(blob) - LENGTH.size, f'Slot {index}: clip out of bounds')
            size = LENGTH.unpack_from(blob, offset)[0]
            audio_at = offset + LENGTH.size
            if captioned:
                pixels_at = audio_at + CAPTION_HEADER_BYTES
                require(pixels_at <= len(blob), f'Slot {index}: truncated caption header')
                left, top, width, height = blob[audio_at:pixels_at]
                start, end = CAPTION_COLUMNS[language]
                require(width and height and start <= left and left + width <= end and top + height <= CAPTION_HEIGHT,
                        f'Slot {index}: invalid caption bounds')
                audio_at = pixels_at + width * height
                require(audio_at <= len(blob) and any(byte != 0xff for byte in blob[pixels_at:audio_at]),
                        f'Slot {index}: invalid caption pixels')
            require(size > 0 and size % sample_bytes == 0 and audio_at + size <= len(blob),
                    f'Slot {index}: invalid clip byte length {size}')
            if key not in clips:
                pcm = memoryview(blob)[audio_at:audio_at + size]
                require(any(byte not in silence for byte in pcm), f'Slot {index}: silent clip for {label}')
                durations[language].append(size / (sample_bytes * AUDIO['sample_rate_hz']))
            register(clips, key, offset, audio_at + size - offset)

    end = header_bytes
    for start, stop in sorted(ranges.items()):
        require(start == end, f'Gap or overlap at byte {start} (expected {end})')
        end = stop
    require(end == len(blob), 'Unreferenced bytes after final asset')
    require(len(blob) <= BUDGET, f'Deck exceeds the 14 MiB budget by {len(blob) - BUDGET:,} bytes')
    return len(frames), len(clips), durations


def main():
    cards = load_manifest()
    blob = (DECK / 'generated/deck.bin').read_bytes()
    frames, clips, durations = validate_blob(blob, cards)
    print(f'{len(cards)} slots (7 days × 7 topics × 4 cards), A–Z + E/T review')
    print(f'{frames} frames × {FRAME_BYTES:,} bytes, {clips} clips (mono 16 kHz s16le)')
    for name, times in zip(('English', 'Korean', 'Vietnamese'), durations):
        print(f'{name}: {len(times)} clips; {min(times):.3f}–{max(times):.3f} s each')
    print(f'{len(blob):,} bytes ({len(blob) / 2**20:.2f} MiB), {BUDGET - len(blob):,} bytes free of 14 MiB')


if __name__ == '__main__':
    main()
