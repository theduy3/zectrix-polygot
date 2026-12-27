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

unsigned ClampMonth(unsigned month, unsigned months) {
    if (month < 1) return 1;
    if (month > months) return months;
    return month;
}

// The generated tables must tile the flattened NOTE4 record order exactly once:
// month by month, Monday through Sunday, three lesson slots per day.
constexpr bool ScheduleTiles(const YomimonSchedule& schedule) {
    if (schedule.months < 1 || schedule.total_cards < 1) return false;
    unsigned offset = 0;
    for (unsigned month = 0; month < schedule.months; ++month) {
        for (unsigned day = 0; day < kWeekdays; ++day) {
            for (unsigned topic = 0; topic < kDailyCatalogTopics; ++topic) {
                const unsigned count = schedule.counts[month][day][topic];
                if (schedule.offsets[month][day][topic] != offset) return false;
                if (month == 0 && count == 0) return false;
                offset += count;
                if (offset > schedule.total_cards) return false;
            }
        }
    }
    return offset == schedule.total_cards;
}
static_assert(ScheduleTiles(kPublicYomimonSchedule), "public yomimon schedule must tile without gaps");
static_assert(ScheduleTiles(kFamilyYomimonSchedule), "family yomimon schedule must tile without gaps");
}  // namespace

Date Date::FromYmd(int year, int month, int day) {
    if (year < 2000 || year > 2099 || month < 1 || month > 12 || day < 1) return {};
    const int days_per_month[] = {31, year % 4 == 0 ? 29 : 28, 31, 30, 31, 30,
                                  31, 31, 30, 31, 30, 31};
    if (day > days_per_month[month - 1]) return {};
    Date date;
    date.days_ = EpochDay(year, month, day);
    date.weekday_ = static_cast<unsigned>((date.days_ + 5) % kWeekdays);
    return date;
}

unsigned Date::unlock_month() const {
    if (!valid() || days_ < kCurriculumStartDay) return 1;
    const unsigned elapsed = static_cast<unsigned>(days_ - kCurriculumStartDay);
    return ClampMonth(elapsed / kYomimonMonthDays + 1, kPublicYomimonSchedule.months);
}

unsigned DeckShape::CardCount(unsigned day, unsigned topic, unsigned month) const {
    if (!schedule_) return kCards;
    if (day >= kWeekdays || topic >= kDailyCatalogTopics) return 0;
    const unsigned active = ClampMonth(month, schedule_->months);
    unsigned count = 0;
    for (unsigned m = 0; m < active; ++m) {
        count += schedule_->counts[m][day][topic];
    }
    return count;
}

bool DeckShape::Contains(Card card, unsigned month) const {
    return card.day < DayCount() && card.topic < TopicCount() &&
        card.card < CardCount(card.day, card.topic, month);
}

unsigned DeckShape::Index(Card card, unsigned month) const {
    if (!schedule_) return card.Index();
    const unsigned active = ClampMonth(month, schedule_->months);
    unsigned position = card.card;
    for (unsigned m = 0; m < active; ++m) {
        const unsigned count = schedule_->counts[m][card.day][card.topic];
        if (position < count) {
            return schedule_->offsets[m][card.day][card.topic] + position;
        }
        position -= count;
    }
    return schedule_->total_cards;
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
    month_ = date.unlock_month();
    BlockButtons(now, buttons);
    return Select(Opening());
}

Card Player::Opening() const {
    if (shape_.IsYomimon()) return {day_.weekday(), 0, 0};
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
        month_ = day_.unlock_month();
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
    if (chord_ == Chord::Holding || update_chord_ == Chord::Holding) return true;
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
        const auto count = shape_.CardCount(next.day, next.topic, month_);
        next.card = (next.card + (button == kUp ? 1 : count - 1)) % count;
    }
    return Boundary(next);
}

Effects Player::Sample(Millis now, Buttons buttons) {
    constexpr Buttons kUpdateButtons = kUp | kDown | kFront;
    if (update_chord_ == Chord::Release && !(buttons & kUpdateButtons)) update_chord_ = Chord::Idle;
    if (phase_ == Phase::Asleep || phase_ == Phase::Updating) return {};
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
    const bool update_combo = (buttons & kUpdateButtons) == kUpdateButtons;
    if (update_combo) {
        if (update_chord_ == Chord::Idle) {
            update_chord_ = Chord::Holding;
            update_chord_since_ = now;
        }
        if (chord_ != Chord::Release) chord_ = Chord::Release;
    } else if (update_chord_ == Chord::Holding) {
        update_chord_ = Chord::Release;
    }
    if (update_chord_ != Chord::Idle) {
        if (chord_ != Chord::Release) chord_ = Chord::Release;
        for (auto& owner : owners_) {
            if (owner != GestureOwner::Idle) owner = GestureOwner::Suppressed;
        }
        if (update_chord_ == Chord::Holding && now - update_chord_since_ >= kUpdateChordHold) {
            phase_ = Phase::Updating;
            update_chord_ = Chord::Release;
            effects.update = true;
            return effects;
        }
    }
    if (chord_ == Chord::Idle && sides == kSides && !(buttons & kFront)) {
        // Holding both sides is the power chord whenever the player is awake,
        // including while speech is playing.
        chord_ = Chord::Holding;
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
            // Autoplay scans the topic in lesson order, then continues with the next
            // topic's first card and wraps back to the first topic after the last.
            Card next = current_.card;
            if (next.card + 1 == shape_.CardCount(next.day, next.topic, month_)) {
                next.card = 0;
                next.topic = (next.topic + 1) % shape_.TopicCount();
            } else {
                next.card += 1;
            }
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

Effects Player::UpdateFinished(Date date) {
    if (phase_ != Phase::Updating) return {};
    ObserveDate(date);
    chord_ = Chord::Release;
    update_chord_ = Chord::Release;
    return Boundary(baseline_.value_or(current_.card));
}

}  // namespace monica
