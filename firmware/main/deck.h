#pragma once

#include <cstddef>
#include <cstdint>

#include "player.h"

namespace monica {

constexpr int kWidth = 400, kHeight = 300, kStride = kWidth / 8;
constexpr size_t kFrameBytes = kStride * kHeight;
constexpr int kCaptionHeight = 48;
constexpr size_t kCaptionBytes = kStride * kCaptionHeight;
constexpr unsigned kSampleRate = 16000;

enum class Language : unsigned { English, Korean, Vietnamese };

struct SpeechStep {
    Language language;
    Millis pause_ms;
};

struct Pcm {
    enum class Encoding { Signed16LE, MuLaw };

    const uint8_t* data = nullptr;
    size_t samples = 0;
    Encoding encoding = Encoding::Signed16LE;
    int16_t Sample(size_t index) const;
};

class Deck {
public:
    Deck(const uint8_t* data, size_t size);
    bool valid() const { return data_ != nullptr; }
    DeckShape shape() const { return shape_; }
    const uint8_t* Frame(Card card, unsigned month) const;
    Pcm Clip(Card card, Language language, unsigned month) const;
    bool HasCaptions() const { return captions_; }
    bool DrawCaption(Card card, Language language, unsigned month, uint8_t* pixels) const;
    const std::array<SpeechStep, 3>& Speech() const;
    Millis SpeechDuration(Card card, unsigned month) const;

private:
    uint32_t Offset(Card card, unsigned month, unsigned field) const;
    const uint8_t* CaptionAt(size_t offset, unsigned language) const;
    bool Contains(size_t offset, size_t bytes) const;
    const uint8_t* data_ = nullptr;
    size_t size_ = 0;
    size_t records_offset_ = 0;
    size_t header_bytes_ = 0;
    DeckShape shape_;
    bool captions_ = false;
};

}  // namespace monica
