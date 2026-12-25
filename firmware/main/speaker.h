#pragma once

#include "deck.h"

class ZectrixBoard;

namespace monica {

inline constexpr Millis kSpeakerWarmup = 40;
inline constexpr Millis kSpeakerLeadIn = 320;
inline constexpr Millis kSpeakerDrain = 150;

bool Speak(ZectrixBoard& board, const Deck& deck, Card card);

}  // namespace monica
