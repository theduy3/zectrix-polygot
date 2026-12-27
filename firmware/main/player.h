#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "zectrix_button_logic.h"

namespace monica {

using Millis = int64_t;
using Buttons = unsigned;
constexpr Buttons kUp = 1, kDown = 2, kFront = 4;
constexpr unsigned kWeekdays = 7, kTopics = 7, kCards = 4;
constexpr unsigned kDailyCatalogTopics = 5;
constexpr Millis kDebounce = 40, kChordHold = 900, kUpdateChordHold = 2000;

// Days since 2000-01-01 in the proleptic Gregorian calendar.
constexpr int EpochDay(int year, int month, int day) {
    constexpr int kMonthDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int days = 365 * (year - 2000) + (year - 1997) / 4 + day - 1;
    for (int i = 1; i < month; ++i) days += kMonthDays[i - 1] + (i == 2 && year % 4 == 0);
    return days;
}

namespace yomimon_schedule {
// The curriculum unlocks one month every 28 days, starting on Monday 2026-12-28.
constexpr unsigned kMonthDays = 28;
#ifdef MONICA_FAMILY_DECK
#include "family_schedule.inc"
#else
#include "yomimon_schedule.inc"
#endif
}  // namespace yomimon_schedule

constexpr int kCurriculumStartDay = EpochDay(2026, 12, 28);

class Date {
public:
    static Date FromYmd(int year, int month, int day);
    unsigned weekday() const { return weekday_; }
    unsigned unlock_month() const;
    bool valid() const { return days_ >= 0; }
    bool operator!=(Date other) const { return days_ != other.days_; }

private:
    int days_ = -1;
    unsigned weekday_ = 0;
};

struct Card {
    unsigned day;
    unsigned topic;
    unsigned card;

    unsigned Index() const { return (day * kTopics + topic) * kCards + card; }
    bool operator==(Card other) const {
        return day == other.day && topic == other.topic && card == other.card;
    }
};

class DeckShape {
public:
    DeckShape() = default;
    static DeckShape Yomimon() { return DeckShape(true); }

    bool IsYomimon() const { return yomimon_; }
    unsigned DayCount() const { return kWeekdays; }
    unsigned TopicCount() const { return yomimon_ ? kDailyCatalogTopics : kTopics; }
    unsigned CardCount(unsigned day, unsigned topic, unsigned month) const;
    bool Contains(Card card, unsigned month) const;
    unsigned Index(Card card, unsigned month) const;

private:
    explicit DeckShape(bool yomimon) : yomimon_(yomimon) {}
    bool yomimon_ = false;
};

struct Draw {
    unsigned id;
    Card card;
    bool operator==(Draw other) const { return id == other.id && card == other.card; }
};

struct Effects {
    std::optional<Draw> draw;
    std::optional<Draw> speak;
    std::optional<Draw> hop;
    bool sleep = false;
    bool update = false;

    bool empty() const { return !draw && !speak && !hop && !sleep && !update; }
};

class WakeChord {
public:
    bool Sample(Millis now, Buttons buttons);
    std::optional<Millis> next_check(Millis now) const;

private:
    enum class Phase { NeedRelease, DebouncingRelease, Armed, Holding };
    Phase phase_ = Phase::NeedRelease;
    Millis since_ = 0;
};

class Player {
public:
    explicit Player(DeckShape shape = {}) : shape_(shape) {}

    Effects Start(Date date, Millis now = 0, Buttons buttons = 0);
    Effects Sample(Millis now, Buttons buttons);
    void Drawn(unsigned id, Millis now, bool success, Millis speech_duration);
    Effects Drained(unsigned id, Millis now, bool success);
    void HopFinished(unsigned id, bool success);
    void ObserveDate(Date date) { if (date.valid()) observed_ = date; }
    Effects Wake(Date date);
    Effects UpdateFinished(Date date);
    unsigned Month() const { return month_; }

private:
    enum class Phase { Drawing, Previewing, Speaking, Viewing, Stalled, Asleep, Updating };
    enum class Chord { Idle, Holding, Release };
    enum class GestureOwner { Idle, Suppressed, HopOnly, Navigation };

    Card Opening() const;
    Effects Select(Card next);
    Effects Boundary(Card next);
    Effects Navigate(unsigned button, zectrix::ButtonEvent event);
    void BlockButtons(Millis now, Buttons buttons);
    bool ResolvingGesture(Buttons buttons) const;

    DeckShape shape_;
    Phase phase_ = Phase::Drawing;
    Chord chord_ = Chord::Idle;
    Chord update_chord_ = Chord::Idle;
    Millis chord_since_ = 0;
    Millis update_chord_since_ = 0;
    Date day_, observed_;
    unsigned month_ = 1;
    Draw current_{};
    std::optional<Card> baseline_;
    Millis visible_since_ = 0, speak_at_ = 0, advance_at_ = 0;
    std::array<zectrix::ButtonTracker, 3> trackers_{};
    std::array<GestureOwner, 3> owners_{};
    bool hop_in_flight_ = false;
    bool display_failed_ = false;
};

}  // namespace monica
