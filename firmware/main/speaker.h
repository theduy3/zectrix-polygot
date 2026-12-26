#pragma once

#include "deck.h"

class ZectrixBoard;

namespace monica {

inline constexpr Millis kSpeakerWarmup = 40;
inline constexpr Millis kSpeakerLeadIn = 320;
inline constexpr Millis kSpeakerDrain = 150;

using ShowCaption = bool (*)(void* context, Language language);
using SpeechCancelled = bool (*)(void* context);
bool Speak(ZectrixBoard& board, const Deck& deck, Card card, unsigned month,
           ShowCaption show_caption, SpeechCancelled cancelled, void* context);

}  // namespace monica
