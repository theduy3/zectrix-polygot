#pragma once

#include "deck.h"

class ZectrixBoard;

namespace monica {

inline constexpr Millis kSpeakerWarmup = 40;
inline constexpr Millis kSpeakerLeadIn = 320;
inline constexpr Millis kSpeakerDrain = 150;

using ShowCaption = bool (*)(void* context, Language language);
bool Speak(ZectrixBoard& board, const Deck& deck, Card card, unsigned month,
           ShowCaption show_caption, void* context);

}  // namespace monica
