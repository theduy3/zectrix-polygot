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


def validate_blob(blob, cards):
    require(len(cards) == SLOTS, f'Expected {SLOTS} manifest slots')
    require(len(blob) >= HEADER_BYTES and blob[:4] == b'MON1', 'Invalid MON1 header')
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
        frame, *speech = RECORD.unpack_from(blob, 4 + index * RECORD.size)
        require(HEADER_BYTES <= frame <= len(blob) - FRAME_BYTES, f'Slot {index}: frame out of bounds')
        if card.art_key not in frames:
            pixels = blob[frame:frame + FRAME_BYTES]
            require(any(pixels) and pixels != b'\xff' * FRAME_BYTES, f'Slot {index}: blank frame')
        register(frames, card.art_key, frame, FRAME_BYTES)
        for language, (offset, label) in enumerate(zip(speech, card.speech)):
            key = language, label
            require(HEADER_BYTES <= offset <= len(blob) - LENGTH.size, f'Slot {index}: clip out of bounds')
            size = LENGTH.unpack_from(blob, offset)[0]
            require(size > 0 and size % 2 == 0 and offset + LENGTH.size + size <= len(blob),
                    f'Slot {index}: invalid int16 PCM byte length {size}')
            if key not in clips:
                pcm = memoryview(blob)[offset + LENGTH.size:offset + LENGTH.size + size]
                require(any(pcm), f'Slot {index}: silent clip for {label}')
                durations[language].append(size / (2 * AUDIO['sample_rate_hz']))
            register(clips, key, offset, LENGTH.size + size)

    end = HEADER_BYTES
    for start, stop in sorted(ranges.items()):
        require(start == end, f'Gap or overlap at byte {start} (expected {end})')
        end = stop
    require(end == len(blob), 'Unreferenced bytes after final asset')
    require(len(blob) <= BUDGET, f'Raw PCM deck exceeds the 14 MiB budget by {len(blob) - BUDGET:,} bytes')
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
