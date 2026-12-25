#pragma once

#include <cstddef>
#include <cstdint>

#include "player.h"

namespace monica {

constexpr int kWidth = 400, kHeight = 300, kStride = kWidth / 8;
constexpr size_t kFrameBytes = kStride * kHeight;
constexpr unsigned kSampleRate = 16000;

enum class Language : unsigned { English, Korean, Vietnamese };

struct SpeechStep {
    Language language;
    Millis pause_ms;
};

inline constexpr std::array<SpeechStep, 3> kSpeech = {{
    {Language::English, 750}, {Language::Korean, 750}, {Language::Vietnamese, 0},
}};

struct Pcm {
    const uint8_t* data = nullptr;
    size_t samples = 0;
    int16_t Sample(size_t index) const;
};

class Deck {
public:
    Deck(const uint8_t* data, size_t size);
    bool valid() const { return data_ != nullptr; }
    const uint8_t* Frame(Card card) const;
    Pcm Clip(Card card, Language language) const;
    Millis SpeechDuration(Card card) const;

private:
    uint32_t Offset(Card card, unsigned field) const;
    bool Contains(size_t offset, size_t bytes) const;
    const uint8_t* data_ = nullptr;
    size_t size_ = 0;
};

}  // namespace monica
