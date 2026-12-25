#include "player.h"

#include <algorithm>

namespace monica {
namespace {
constexpr Buttons kSides = kUp | kDown;
constexpr std::array<Buttons, 3> kButtons = {kUp, kDown, kFront};
constexpr Millis kFrontHold = 450;
constexpr Millis kNavigationHold = 900;
constexpr Millis kCardWindow = 10000;
constexpr Millis kAfterSpeech = 1500;

// Category values match the publisher order in the MON2 header.
enum CatalogTopic { Animals, Insects, Objects, Transport, Jobs, Food, Fruit, Nature, Body, Colors };
struct Lesson {
    CatalogTopic topic;
    unsigned count;
};
constexpr Lesson kLessons[kCatalogDays][kDailyCatalogTopics] = {
    {{Animals, 5},    {Objects, 4},   {Fruit, 5}},      // Week 1 Monday
    {{Body, 16},      {Animals, 5},   {Transport, 4}},
    {{Transport, 5},  {Fruit, 5},     {Animals, 5}},
    {{Nature, 10},    {Objects, 4},   {Transport, 4}},
    {{Objects, 4},    {Transport, 4}, {Animals, 5}},
    {{Food, 12},      {Fruit, 5},     {Objects, 4}},
    {{Fruit, 5},      {Transport, 4}, {Objects, 4}},
    {{Fruit, 4},      {Animals, 5},   {Objects, 4}},    // Week 2 Monday
    {{Insects, 16},   {Fruit, 4},     {Animals, 5}},
    {{Animals, 5},    {Transport, 4}, {Fruit, 4}},
    {{Colors, 8},     {Fruit, 4},     {Objects, 4}},
    {{Transport, 5},  {Animals, 5},   {Objects, 4}},
    {{Jobs, 18},      {Objects, 4},   {Animals, 5}},
    {{Animals, 5},    {Objects, 4},   {Fruit, 4}},
};
}  // namespace

Date Date::FromYmd(int year, int month, int day) {
    if (year < 2000 || year > 2099 || month < 1 || month > 12 || day < 1) return {};
    const int days_per_month[] = {31, year % 4 == 0 ? 29 : 28, 31, 30, 31, 30,
                                  31, 31, 30, 31, 30, 31};
    if (day > days_per_month[month - 1]) return {};
    int days = 365 * (year - 2000) + (year - 1997) / 4 + day - 1;
    for (int i = 0; i < month - 1; ++i) days += days_per_month[i];
    Date date;
    date.key_ = year * 10000 + month * 100 + day;
    // December 28, 2026 is the first Monday of the two-week cycle.
    date.catalog_day_ = (days + 12) % kCatalogDays;
    return date;
}

unsigned DeckShape::CardCount(unsigned day, unsigned topic) const {
    return catalog_ ? kLessons[day][topic].count : kCards;
}

CardSet DeckShape::SetFor(Card card) const {
    const auto count = CardCount(card.day, card.topic);
    constexpr unsigned max_cards = 5;
    const auto sets = (count + max_cards - 1) / max_cards;
    // Balance the sets so the last one doesn't get left with just one or two pictures.
    const auto short_size = count / sets;
    const auto longer_sets = count % sets;
    unsigned end = 0;
    for (unsigned set = 0; ; ++set) {
        const auto begin = end;
        end += short_size + (set < longer_sets);
        if (card.card < end) return {begin, end};
    }
}

bool DeckShape::Contains(Card card) const {
    return card.day < DayCount() && card.topic < TopicCount() &&
        card.card < CardCount(card.day, card.topic);
}

unsigned DeckShape::Index(Card card) const {
    if (!catalog_) return card.Index();
    const auto category = kLessons[card.day][card.topic].topic;
    unsigned index = card.card;
    for (unsigned previous = 0; previous < category; ++previous) index += kCatalogSizes[previous];
    for (unsigned day = 0; day < card.day; ++day) {
        for (const auto lesson : kLessons[day]) {
            if (lesson.topic == category) index += lesson.count;
        }
    }
    return index;
}

bool WakeChord::Sample(Millis now, Buttons buttons) {
    const Buttons sides = buttons & kSides;
    switch (phase_) {
        case Phase::NeedRelease:
            if (!sides) {
                phase_ = Phase::DebouncingRelease;
                since_ = now;
            }
            break;
        case Phase::DebouncingRelease:
            if (sides) phase_ = Phase::NeedRelease;
            else if (now - since_ >= kDebounce) phase_ = Phase::Armed;
            break;
        case Phase::Armed:
            if (sides == kSides) {
                phase_ = Phase::Holding;
                since_ = now;
            }
            break;
        case Phase::Holding:
            if (sides != kSides) phase_ = Phase::Armed;
            else if (now - since_ >= kChordHold) return true;
            break;
    }
    return false;
}

std::optional<Millis> WakeChord::next_check(Millis now) const {
    if (phase_ == Phase::DebouncingRelease) return std::max(now, since_ + kDebounce);
    if (phase_ == Phase::Holding) return std::max(now, since_ + kChordHold);
    return {};
}

Effects Player::Start(Date date, Millis now, Buttons buttons) {
    day_ = observed_ = date;
    BlockButtons(now, buttons);
    return Select(Opening());
}

Card Player::Opening() const {
    if (shape_.IsCatalog()) return {day_.catalog_day(), 0, 0};
    return {day_.weekday(), day_.weekday(), 0};
}

Effects Player::Select(Card next) {
    current_ = {current_.id + 1, next};
    phase_ = Phase::Drawing;
    hop_in_flight_ = false;
    display_failed_ = false;
    for (auto& owner : owners_) {
        if (owner != GestureOwner::Idle) owner = GestureOwner::Suppressed;
    }
    Effects effects;
    effects.draw = current_;
    return effects;
}

Effects Player::Boundary(Card next) {
    if (observed_ != day_) {
        day_ = observed_;
        next = Opening();
    }
    return Select(next);
}

void Player::Drawn(unsigned id, Millis now, bool success, Millis speech_duration) {
    if (phase_ != Phase::Drawing || current_.id != id) return;
    if (!success) {
        display_failed_ = true;
        phase_ = Phase::Stalled;
        return;
    }
    baseline_ = current_.card;
    visible_since_ = now;
    speak_at_ = now + std::max<Millis>(0, (kCardWindow - speech_duration) / 2);
    phase_ = Phase::Previewing;
}

Effects Player::Drained(unsigned id, Millis now, bool success) {
    if (phase_ != Phase::Speaking || current_.id != id) return {};
    if (!success || display_failed_) {
        phase_ = Phase::Stalled;
    } else {
        phase_ = Phase::Viewing;
        advance_at_ = std::max(visible_since_ + kCardWindow, now + kAfterSpeech);
    }
    return {};
}

void Player::HopFinished(unsigned id, bool success) {
    if (id != current_.id || !hop_in_flight_) return;
    hop_in_flight_ = false;
    if (success) return;
    display_failed_ = true;
    if (phase_ == Phase::Previewing || phase_ == Phase::Viewing) phase_ = Phase::Stalled;
}

void Player::BlockButtons(Millis now, Buttons buttons) {
    for (unsigned i = 0; i < kButtons.size(); ++i) {
        const bool pressed = buttons & kButtons[i];
        owners_[i] = pressed ? GestureOwner::Suppressed : GestureOwner::Idle;
        zectrix::ResetButtonTracker(trackers_[i], static_cast<uint32_t>(now), pressed);
    }
}

bool Player::ResolvingGesture(Buttons buttons) const {
    if (chord_ == Chord::Holding) return true;
    for (unsigned i = 0; i < kButtons.size(); ++i) {
        const auto& tracker = trackers_[i];
        if (owners_[i] == GestureOwner::Navigation && !tracker.long_sent &&
            ((buttons & kButtons[i]) || tracker.stable_pressed)) return true;
    }
    return false;
}

Effects Player::Navigate(unsigned button, zectrix::ButtonEvent event) {
    Card next = baseline_.value_or(current_.card);
    if (event == zectrix::ButtonEvent::kLongPress) {
        const auto topics = shape_.TopicCount();
        next.topic = (next.topic + (button == kUp ? 1 : topics - 1)) % topics;
        next.card = 0;
    } else {
        const auto count = shape_.CardCount(next.day, next.topic);
        next.card = (next.card + (button == kUp ? 1 : count - 1)) % count;
    }
    return Boundary(next);
}

Effects Player::Sample(Millis now, Buttons buttons) {
    if (phase_ == Phase::Asleep) return {};
    const bool can_navigate = phase_ == Phase::Previewing || phase_ == Phase::Viewing || phase_ == Phase::Stalled;
    const bool can_hop = (can_navigate || phase_ == Phase::Speaking) && !display_failed_;
    for (unsigned i = 0; i < kButtons.size(); ++i) {
        if ((buttons & kButtons[i]) && owners_[i] == GestureOwner::Idle) {
            if (kButtons[i] == kFront) {
                owners_[i] = can_hop ? GestureOwner::HopOnly : GestureOwner::Suppressed;
            } else {
                owners_[i] = can_navigate ? GestureOwner::Navigation : GestureOwner::Suppressed;
            }
        }
    }

    Effects effects;
    const Buttons sides = buttons & kSides;
    if (chord_ == Chord::Idle && sides == kSides) {
        const bool fresh = can_navigate && owners_[0] == GestureOwner::Navigation &&
            owners_[1] == GestureOwner::Navigation;
        chord_ = fresh ? Chord::Holding : Chord::Release;
        chord_since_ = now;
    }
    if (chord_ != Chord::Idle) {
        for (auto& owner : owners_) {
            if (owner != GestureOwner::Idle) owner = GestureOwner::Suppressed;
        }
    }
    if (chord_ == Chord::Holding) {
        if (sides != kSides) chord_ = Chord::Release;
        else if (now - chord_since_ >= kChordHold) {
            phase_ = Phase::Asleep;
            chord_ = Chord::Release;
            effects.sleep = true;
            return effects;
        }
    }

    for (unsigned i = 0; i < kButtons.size(); ++i) {
        const auto button = kButtons[i];
        const bool pressed = buttons & button;
        auto& tracker = trackers_[i];
        const zectrix::ButtonTiming timing{static_cast<uint32_t>(kDebounce),
            static_cast<uint32_t>(button == kFront ? kFrontHold : kNavigationHold)};
        const auto event = zectrix::TrackButtonPress(tracker, timing, static_cast<uint32_t>(now), pressed);
        const auto owner = owners_[i];
        if (!pressed && !tracker.stable_pressed &&
            static_cast<uint32_t>(now) - tracker.sample_started_ms >= kDebounce) {
            owners_[i] = GestureOwner::Idle;
        }
        if (event == zectrix::ButtonEvent::kNone) continue;
        if (button == kFront) {
            if (can_hop && owner == GestureOwner::HopOnly && !hop_in_flight_) effects.hop = current_;
        } else if (can_navigate && owner == GestureOwner::Navigation &&
                   pressed == (event == zectrix::ButtonEvent::kLongPress)) {
            return Navigate(button, event);
        }
    }
    if (chord_ == Chord::Release && !sides &&
        owners_[0] == GestureOwner::Idle && owners_[1] == GestureOwner::Idle) chord_ = Chord::Idle;
    if (!ResolvingGesture(buttons)) {
        if (phase_ == Phase::Previewing && now >= speak_at_) {
            phase_ = Phase::Speaking;
            effects.speak = current_;
        } else if (phase_ == Phase::Viewing && now >= advance_at_) {
            Card next = current_.card;
            const auto set = shape_.SetFor(next);
            next.card = next.card + 1 == set.end ? set.begin : next.card + 1;
            return Boundary(next);
        }
    }
    if (effects.hop) hop_in_flight_ = true;
    return effects;
}

Effects Player::Wake(Date date) {
    if (phase_ != Phase::Asleep) return {};
    ObserveDate(date);
    chord_ = Chord::Release;
    return Boundary(baseline_.value_or(current_.card));
}

}  // namespace monica
