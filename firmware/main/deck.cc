#include "deck.h"

#include <cstring>

namespace monica {
namespace {
constexpr size_t kMagicBytes = 4, kWordBytes = 4, kRecordBytes = 16, kCaptionHeaderBytes = 4;
// Caption columns are byte aligned, in English, Korean, Vietnamese order.
constexpr unsigned kCaptionColumns[3][2] = {{16, 34}, {0, 16}, {34, kStride}};
constexpr std::array<SpeechStep, 3> kWeeklySpeech = {{
    {Language::English, 750}, {Language::Korean, 750}, {Language::Vietnamese, 0},
}};
constexpr std::array<SpeechStep, 3> kYomimonSpeech = {{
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
    const bool weekly_captioned = std::memcmp(data, "MON3", kMagicBytes) == 0;
    const bool monthly = std::memcmp(data, "MON4", kMagicBytes) == 0;
    if (monthly) {
        // MON4 holds the total record count as one little-endian word before the records.
        records_offset += kWordBytes;
        if (size < records_offset) return;
        const auto* schedule = FindYomimonSchedule(Read32(data + kMagicBytes));
        if (!schedule) return;
        shape = DeckShape::Yomimon(*schedule);
        records = schedule->total_cards;
    } else if (!weekly_captioned && std::memcmp(data, "MON1", kMagicBytes) != 0) {
        return;
    }

    const size_t header_bytes = records_offset + kRecordBytes * records;
    if (size < header_bytes) return;
    data_ = data;
    size_ = size;
    records_offset_ = records_offset;
    header_bytes_ = header_bytes;
    shape_ = shape;
    captions_ = weekly_captioned || monthly;
}

bool Deck::Contains(size_t offset, size_t bytes) const {
    return valid() && offset >= header_bytes_ && offset <= size_ && bytes <= size_ - offset;
}

uint32_t Deck::Offset(Card card, unsigned month, unsigned field) const {
    if (!valid() || !shape_.Contains(card, month)) return 0;
    return Read32(data_ + records_offset_ + kRecordBytes * shape_.Index(card, month) + kWordBytes * field);
}

const uint8_t* Deck::Frame(Card card, unsigned month) const {
    const auto offset = Offset(card, month, 0);
    return Contains(offset, kFrameBytes) ? data_ + offset : nullptr;
}

Pcm Deck::Clip(Card card, Language language, unsigned month) const {
    const auto field = static_cast<unsigned>(language);
    if (field >= 3) return {};
    const size_t offset = Offset(card, month, field + 1);
    if (!Contains(offset, kWordBytes)) return {};
    const uint32_t length = Read32(data_ + offset);
    size_t payload_offset = offset + kWordBytes;
    if (captions_) {
        const auto* caption = CaptionAt(payload_offset, field);
        if (!caption) return {};
        payload_offset += kCaptionHeaderBytes + caption[2] * caption[3];
    }
    if (!length || !Contains(payload_offset, length)) return {};
    const auto* payload = data_ + payload_offset;
    if (shape_.IsYomimon()) return {payload, length, Pcm::Encoding::MuLaw};
    if (length % 2) return {};
    return {payload, length / 2};
}

const uint8_t* Deck::CaptionAt(size_t offset, unsigned language) const {
    if (!Contains(offset, kCaptionHeaderBytes)) return nullptr;
    const auto* geometry = data_ + offset;
    const unsigned left = geometry[0], top = geometry[1], width = geometry[2], height = geometry[3];
    const auto& column = kCaptionColumns[language];
    if (!width || !height || left < column[0] || left + width > column[1] || top + height > kCaptionHeight ||
        !Contains(offset + kCaptionHeaderBytes, width * height)) return nullptr;
    return geometry;
}

bool Deck::DrawCaption(Card card, Language language, unsigned month, uint8_t* pixels) const {
    const auto field = static_cast<unsigned>(language);
    if (!captions_ || field >= 3) return false;
    const auto offset = Offset(card, month, field + 1);
    if (!Contains(offset, kWordBytes)) return false;
    const auto* geometry = CaptionAt(offset + kWordBytes, field);
    if (!geometry) return false;
    const unsigned left = geometry[0], top = geometry[1], width = geometry[2], height = geometry[3];
    const auto* source = geometry + kCaptionHeaderBytes;
    for (unsigned row = 0; row < height; ++row) {
        std::memcpy(pixels + (top + row) * kStride + left, source + row * width, width);
    }
    return true;
}

const std::array<SpeechStep, 3>& Deck::Speech() const {
    return shape_.IsYomimon() ? kYomimonSpeech : kWeeklySpeech;
}

Millis Deck::SpeechDuration(Card card, unsigned month) const {
    Millis samples = 0;
    Millis pauses = 0;
    for (const auto step : Speech()) {
        samples += Clip(card, step.language, month).samples;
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
