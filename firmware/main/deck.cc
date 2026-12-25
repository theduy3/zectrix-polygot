#include "deck.h"

#include <cstring>

namespace monica {
namespace {
constexpr size_t kMagicBytes = 4, kWordBytes = 4, kRecordBytes = 16;
constexpr std::array<SpeechStep, 3> kWeeklySpeech = {{
    {Language::English, 750}, {Language::Korean, 750}, {Language::Vietnamese, 0},
}};
constexpr std::array<SpeechStep, 3> kCatalogSpeech = {{
    {Language::Korean, 750}, {Language::English, 750}, {Language::Vietnamese, 0},
}};

uint32_t Read32(const uint8_t* p) {
    return p[0] | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}
}  // namespace

Deck::Deck(const uint8_t* data, size_t size) {
    if (!data || size < kMagicBytes) return;

    DeckShape shape;
    size_t records_offset = kMagicBytes;
    size_t records = kWeekdays * kTopics * kCards;
    if (std::memcmp(data, "MON2", kMagicBytes) == 0) {
        shape = DeckShape::Catalog();
        records_offset += kWordBytes * shape.TopicCount();
        if (size < records_offset) return;
        records = 0;
        for (unsigned topic = 0; topic < shape.TopicCount(); ++topic) {
            const auto count = Read32(data + kMagicBytes + kWordBytes * topic);
            if (count != shape.TopicSize(topic)) return;
            records += count;
        }
    } else if (std::memcmp(data, "MON1", kMagicBytes) != 0) {
        return;
    }

    const size_t header_bytes = records_offset + kRecordBytes * records;
    if (size < header_bytes) return;
    data_ = data;
    size_ = size;
    records_offset_ = records_offset;
    header_bytes_ = header_bytes;
    shape_ = shape;
}

bool Deck::Contains(size_t offset, size_t bytes) const {
    return valid() && offset >= header_bytes_ && offset <= size_ && bytes <= size_ - offset;
}

uint32_t Deck::Offset(Card card, unsigned field) const {
    if (!valid() || !shape_.Contains(card)) return 0;
    return Read32(data_ + records_offset_ + kRecordBytes * shape_.Index(card) + kWordBytes * field);
}

const uint8_t* Deck::Frame(Card card) const {
    const auto offset = Offset(card, 0);
    return Contains(offset, kFrameBytes) ? data_ + offset : nullptr;
}

Pcm Deck::Clip(Card card, Language language) const {
    const auto field = static_cast<unsigned>(language);
    if (field >= 3) return {};
    const size_t offset = Offset(card, field + 1);
    if (!Contains(offset, kWordBytes)) return {};
    const uint32_t length = Read32(data_ + offset);
    if (!length || !Contains(offset + kWordBytes, length)) return {};
    const auto* payload = data_ + offset + kWordBytes;
    if (shape_.IsCatalog()) return {payload, length, Pcm::Encoding::MuLaw};
    if (length % 2) return {};
    return {payload, length / 2};
}

const std::array<SpeechStep, 3>& Deck::Speech() const {
    return shape_.IsCatalog() ? kCatalogSpeech : kWeeklySpeech;
}

Millis Deck::SpeechDuration(Card card) const {
    Millis samples = 0;
    Millis pauses = 0;
    for (const auto step : Speech()) {
        samples += Clip(card, step.language).samples;
        pauses += step.pause_ms;
    }
    return (samples * 1000 + kSampleRate - 1) / kSampleRate + pauses;
}

int16_t Pcm::Sample(size_t index) const {
    if (encoding == Encoding::MuLaw) {
        // G.711 stores the complemented sign, exponent and mantissa.
        const unsigned code = data[index] ^ 0xff;
        const int magnitude = (((code & 0x0f) * 8 + 0x84) << ((code >> 4) & 7)) - 0x84;
        return code & 0x80 ? -magnitude : magnitude;
    }
    const unsigned value = data[index * 2] | unsigned(data[index * 2 + 1]) << 8;
    return static_cast<int16_t>(static_cast<int>(value) - (value >= 32768 ? 65536 : 0));
}

}  // namespace monica
