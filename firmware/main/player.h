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
constexpr Millis kDebounce = 40, kChordHold = 900;

class Date {
public:
    static Date FromYmd(int year, int month, int day);
    unsigned weekday() const { return weekday_; }
    bool valid() const { return key_ != 0; }
    bool operator!=(Date other) const { return key_ != other.key_; }

private:
    unsigned key_ = 0;
    unsigned weekday_ = 0;
};

struct Card {
    unsigned weekday;
    unsigned topic;
    unsigned card;

    bool valid() const { return weekday < kWeekdays && topic < kTopics && card < kCards; }
    unsigned Index() const { return (weekday * kTopics + topic) * kCards + card; }
    bool operator==(Card other) const {
        return weekday == other.weekday && topic == other.topic && card == other.card;
    }
};

class DeckShape {
public:
    DeckShape() = default;
    static DeckShape Catalog() { return DeckShape(true); }

    bool IsCatalog() const { return catalog_; }
    unsigned TopicCount() const { return catalog_ ? kCatalogSizes.size() : kTopics; }
    unsigned TopicSize(unsigned topic) const { return catalog_ ? kCatalogSizes[topic] : kCards; }
    unsigned CardCount(unsigned weekday, unsigned topic) const;
    bool Contains(Card card) const;
    unsigned Index(Card card) const;

private:
    explicit DeckShape(bool catalog) : catalog_(catalog) {}
    static unsigned CatalogStart(unsigned topic);
    static constexpr std::array<unsigned, 10> kCatalogSizes = {50, 16, 40, 30, 18, 12, 40, 10, 16, 8};
    bool catalog_ = false;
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

    bool empty() const { return !draw && !speak && !hop && !sleep; }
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

private:
    enum class Phase { Drawing, Previewing, Speaking, Viewing, Stalled, Asleep };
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
    Millis chord_since_ = 0;
    Date day_, observed_;
    Draw current_{};
    std::optional<Card> baseline_;
    Millis visible_since_ = 0, speak_at_ = 0, advance_at_ = 0;
    std::array<zectrix::ButtonTracker, 3> trackers_{};
    std::array<GestureOwner, 3> owners_{};
    bool hop_in_flight_ = false;
    bool display_failed_ = false;
};

}  // namespace monica
