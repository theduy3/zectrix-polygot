#include "deck.h"

#include <cstring>

namespace monica {
namespace {
constexpr size_t kMagicBytes = 4, kRecordBytes = 16;
constexpr size_t kHeaderBytes = kMagicBytes + kRecordBytes * kWeekdays * kTopics * kCards;

uint32_t Read32(const uint8_t* p) {
    return p[0] | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}
}  // namespace

Deck::Deck(const uint8_t* data, size_t size) {
    if (data && size >= kHeaderBytes && std::memcmp(data, "MON1", kMagicBytes) == 0) {
        data_ = data;
        size_ = size;
    }
}

bool Deck::Contains(size_t offset, size_t bytes) const {
    return offset >= kHeaderBytes && offset <= size_ && bytes <= size_ - offset;
}

uint32_t Deck::Offset(Card card, unsigned field) const {
    if (!valid() || !card.valid()) return 0;
    return Read32(data_ + kMagicBytes + kRecordBytes * card.Index() + 4 * field);
}

const uint8_t* Deck::Frame(Card card) const {
    const auto offset = Offset(card, 0);
    return Contains(offset, kFrameBytes) ? data_ + offset : nullptr;
}

Pcm Deck::Clip(Card card, Language language) const {
    const auto field = static_cast<unsigned>(language);
    if (field >= 3) return {};
    const size_t offset = Offset(card, field + 1);
    if (!Contains(offset, 4)) return {};
    const uint32_t length = Read32(data_ + offset);
    if (!length || length % 2 || !Contains(offset + 4, length)) return {};
    return {data_ + offset + 4, length / 2};
}

Millis Deck::SpeechDuration(Card card) const {
    Millis samples = 0;
    Millis pauses = 0;
    for (const auto step : kSpeech) {
        samples += Clip(card, step.language).samples;
        pauses += step.pause_ms;
    }
    return (samples * 1000 + kSampleRate - 1) / kSampleRate + pauses;
}

int16_t Pcm::Sample(size_t index) const {
    const unsigned value = data[index * 2] | unsigned(data[index * 2 + 1]) << 8;
    return static_cast<int16_t>(static_cast<int>(value) - (value >= 32768 ? 65536 : 0));
}

}  // namespace monica
