#include <algorithm>
#include <array>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <cstring>
#include <iterator>
#include <string_view>
#include <vector>

#include "clock_setup.h"
#include "deck.h"
#include "hop.h"
#include "packed_frame.h"
#include "player.h"
#include "published_screen.h"
#include "sha256.h"
#include "status_overlay.h"
#include "update_http_url.h"
#include "update_manifest.h"

using namespace monica;
using namespace monica::public_yomimon_schedule;

#define CHECK(...) do {     if (!(__VA_ARGS__)) {         std::cerr << __LINE__ << ": " << #__VA_ARGS__ << '\n';         std::exit(1);     } } while (false)

const Date monday = Date::FromYmd(2026, 11, 23);

// Inverse of monica::EpochDay through Hinnant's civil-from-days conversion.
Date FromDaysSince2000(long days) {
    long z = days + 10957;  // 2000-01-01 is 10957 days after 1970-01-01.
    z += 719468;
    const long era = z >= 0 ? z / 146097 : (z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const long year = yoe + era * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    const int month = static_cast<int>(mp + (mp < 10 ? 3 : -9));
    return Date::FromYmd(static_cast<int>(year + (month <= 2)), month,
        static_cast<int>(doy - (153 * mp + 2) / 5 + 1));
}

Date Shifted(int year, int month, int day, int delta) {
    return FromDaysSince2000(EpochDay(year, month, day) + delta);
}

struct Rig {
    Player player;
    Draw draw;

    explicit Rig(Date date = monday, DeckShape shape = {})
        : player(shape), draw(*player.Start(date).draw) {}

    void Visible(Millis now = 100) {
        player.Drawn(draw.id, now, true, 10000);
        CHECK(player.Sample(now, 0).speak == draw);
    }

    void Ready(Millis now = 4000) {
        Visible();
        player.Drained(draw.id, now, true);
    }

    Effects Click(Millis now, Buttons button) {
        CHECK(player.Sample(now, button).empty());
        CHECK(player.Sample(now + 50, button).empty());
        CHECK(player.Sample(now + 100, 0).empty());
        return player.Sample(now + 150, 0);
    }

    Effects Hold(Millis now, Buttons button, Millis duration = 900) {
        CHECK(player.Sample(now, button).empty());
        CHECK(player.Sample(now + 40, button).empty());
        return player.Sample(now + duration, button);
    }

    void Release(Millis now) {
        CHECK(player.Sample(now, 0).empty());
        CHECK(player.Sample(now + 40, 0).empty());
    }

    void Next(Effects effects, Card expected) {
        CHECK(effects.draw && effects.draw->card == expected);
        CHECK(!effects.speak && !effects.hop && !effects.sleep && !effects.update);
        draw = *effects.draw;
    }
};

// The first lesson with at least three month-1 cards, encoded as day * 7 + topic.
// This follows the generated curriculum instead of assuming which topic is roomy.
unsigned RoomyLesson() {
    for (unsigned day = 0; day < kWeekdays; ++day) {
        for (unsigned topic = 0; topic < kDailyCatalogTopics; ++topic) {
            if (kLessonCounts[0][day][topic] >= 3) return day * 7 + topic;
        }
    }
    return kWeekdays * 7;
}

void Schedule() {
    for (unsigned weekday = 0; weekday < 7; ++weekday) {
        for (unsigned week = 0; week < 2; ++week) {
            Rig rig(Date::FromYmd(2026, 11, 16 + 7 * week + weekday));
            CHECK(rig.draw.card == (Card{weekday, weekday, 0}));
        }
    }
    for (auto invalid : {Date{}, Date::FromYmd(2026, 2, 29), Date::FromYmd(2026, 4, 31)}) {
        CHECK(Rig(invalid).draw.card == (Card{0, 0, 0}));
    }
    CHECK(Date::FromYmd(2028, 2, 29).weekday() == 1);
}

void CurriculumMonths() {
    for (auto [y, m, d] : {std::tuple{2026, 11, 23}, {2026, 12, 28}, {2027, 1, 25}, {2028, 2, 29}}) {
        const auto date = Date::FromYmd(y, m, d);
        CHECK(!(Shifted(y, m, d, 0) != date));
        CHECK(Shifted(y, m, d, 1) != date);
        CHECK(Shifted(y, m, d, 28).weekday() == date.weekday());
    }
    // The curriculum starts on Monday 2026-12-28 and unlocks every 28 days.
    CHECK(Date::FromYmd(2026, 12, 28).weekday() == 0);
    CHECK(Date{}.unlock_month() == 1);
    CHECK(Date::FromYmd(2026, 12, 27).unlock_month() == 1);
    CHECK(Date::FromYmd(2020, 1, 1).unlock_month() == 1);
    CHECK(Date::FromYmd(2026, 12, 28).unlock_month() == 1);
    for (unsigned month = 1; month <= kMonths; ++month) {
        const auto first = Shifted(2026, 12, 28, static_cast<int>(month - 1) * 28);
        CHECK(first.weekday() == 0);
        CHECK(first.unlock_month() == month);
        CHECK(Shifted(2026, 12, 28, static_cast<int>(month - 1) * 28 + 27).unlock_month() == month);
        if (month < kMonths) {
            CHECK(Shifted(2026, 12, 28, static_cast<int>(month) * 28).unlock_month() == month + 1);
        }
    }
    // Dates past the final month stay at the last month.
    CHECK(Shifted(2026, 12, 28, static_cast<int>(kMonths) * 28).unlock_month() == kMonths);
    CHECK(Shifted(2026, 12, 28, static_cast<int>(kMonths) * 28 + 400).unlock_month() == kMonths);
}

void CurriculumShape() {
    const auto shape = DeckShape::Yomimon();
    CHECK(shape.IsYomimon());
    CHECK(shape.DayCount() == 7 && shape.TopicCount() == 5);

    const DeckShape weekly;
    CHECK(!weekly.IsYomimon());
    CHECK(weekly.CardCount(0, 0, 1) == kCards && weekly.CardCount(0, 0, 99) == kCards);
    CHECK(weekly.Index({6, 6, 3}, 1) == weekly.Index({6, 6, 3}, 3));

    bool additions = false;
    for (unsigned day = 0; day < kWeekdays; ++day) {
        for (unsigned topic = 0; topic < kDailyCatalogTopics; ++topic) {
            CHECK(kLessonCounts[0][day][topic] >= 1);
            unsigned cumulative = 0;
            for (unsigned month = 1; month <= kMonths; ++month) {
                cumulative += kLessonCounts[month - 1][day][topic];
                CHECK(shape.CardCount(day, topic, month) == cumulative);
                additions |= month > 1 && kLessonCounts[month - 1][day][topic] > 0;
            }
            // A card index lands in the month whose chunk its position falls into.
            unsigned before = 0;
            for (unsigned month = 1; month <= kMonths; ++month) {
                const unsigned count = kLessonCounts[month - 1][day][topic];
                for (unsigned card = before; card < before + count; ++card) {
                    const Card item{day, topic, card};
                    CHECK(shape.Contains(item, month));
                    const unsigned expected = kLessonOffsets[month - 1][day][topic] + (card - before);
                    CHECK(shape.Index(item, month) == expected);
                    for (unsigned later = month + 1; later <= kMonths; ++later) {
                        CHECK(shape.Index(item, later) == expected);
                    }
                }
                if (count && month > 1) {
                    CHECK(!shape.Contains({day, topic, before}, month - 1));
                }
                before += count;
            }
            CHECK(!shape.Contains({day, topic, before}, kMonths));
            // Month additions append after all earlier positions in the lesson:
            // every card keeps its position as later months unlock.
            CHECK(shape.CardCount(day, topic, kMonths) == before);
        }
    }
    CHECK(additions);
}

void MonthRollover() {
    const auto shape = DeckShape::Yomimon();
    unsigned day = kWeekdays;
    for (unsigned d = 0; d < kWeekdays; ++d) {
        if (kLessonCounts[1][d][0] > 0) day = std::min(day, d);
    }
    CHECK(day < kWeekdays);
    const unsigned count1 = kLessonCounts[0][day][0];
    const unsigned count2 = count1 + kLessonCounts[1][day][0];

    const auto first_date = Shifted(2026, 12, 28, static_cast<int>(day));
    const auto month2_date = Shifted(2026, 12, 28, 28 + static_cast<int>(day));
    CHECK(first_date.unlock_month() == 1 && month2_date.unlock_month() == 2);
    CHECK(first_date.weekday() == day && month2_date.weekday() == day);

    Rig rig(first_date, shape);
    CHECK(rig.player.Month() == 1);
    CHECK(rig.draw.card == (Card{day, 0, 0}));
    rig.Ready();
    // In month 1, clicks wrap within the month-1 lesson count.
    rig.Next(rig.Click(4200, kDown), {day, 0, count1 - 1});
    rig.Visible(4500);
    rig.player.Drained(rig.draw.id, 4600, true);
    rig.Next(rig.Click(4700, kUp), {day, 0, 0});
    rig.Visible(5000);
    rig.player.Drained(rig.draw.id, 5100, true);

    // Observing a next-month date does not change the active month before a boundary.
    rig.player.ObserveDate(month2_date);
    CHECK(rig.player.Month() == 1);
    // The next transition applies the new date and its unlock month together.
    rig.Next(rig.Click(5200, kDown), {day, 0, 0});
    CHECK(rig.player.Month() == 2);
    rig.Visible(5500);
    rig.player.Drained(rig.draw.id, 5600, true);
    // Month-2 navigation wraps across the newly unlocked addition.
    rig.Next(rig.Click(5700, kDown), {day, 0, count2 - 1});
    CHECK(count2 - 1 >= count1);

    // Sleeping across the boundary wakes into the new month.
    Rig sleepy(first_date, shape);
    sleepy.Ready();
    CHECK(sleepy.Hold(4100, kUp | kDown).sleep);
    sleepy.Next(sleepy.player.Wake(month2_date), {day, 0, 0});
    CHECK(sleepy.player.Month() == 2);

    // An unset clock and a clock past the curriculum end stay at the edge months.
    CHECK(Rig(Date{}, shape).player.Month() == 1);
    CHECK(Rig(Shifted(2026, 12, 28, 400), shape).player.Month() == kMonths);
}

// Autoplay scans every active card of the current topic in lesson order, continues
// with the first card of the next topic and loops back to topic 0 after the last
// topic of the day.
void AutoplayFlow() {
    Rig rig;
    Millis now = 100;
    Card position{0, 0, 0};
    // The weekly day scans 7 topics x 4 cards, then wraps to topic 0.
    for (unsigned step = 0; step < 7 * kCards + 2; ++step) {
        CHECK(rig.draw.card == position);
        rig.Visible(now);
        rig.player.Drained(rig.draw.id, now + 100, true);
        CHECK(rig.player.Sample(now + 9999, 0).empty());
        position = position.card + 1 == kCards
            ? Card{0, (position.topic + 1) % 7, 0} : Card{0, position.topic, position.card + 1};
        rig.Next(rig.player.Sample(now + 10000, 0), position);
        now += 10100;
    }
    CHECK(position == (Card{0, 0, 2}));
}

void YomimonAutoplay() {
    const auto shape = DeckShape::Yomimon();
    const unsigned lesson = RoomyLesson();
    const unsigned day = lesson / 7;
    const unsigned topic = lesson % 7;
    CHECK(day < kWeekdays);
    const auto date = Shifted(2026, 12, 28, static_cast<int>(day));
    const auto month2_date = Shifted(2026, 12, 28, 28 + static_cast<int>(day));

    // In month 1 the scan covers exactly the month-1 lesson contents, then flows on.
    Rig rig(date, shape);
    Millis now = 100;
    Card position{day, topic, 0};
    const unsigned count1 = kLessonCounts[0][day][topic];
    for (unsigned step = 0; step <= count1; ++step) {
        CHECK(rig.draw.card == position);
        rig.Visible(now);
        rig.player.Drained(rig.draw.id, now + 100, true);
        position = position.card + 1 == shape.CardCount(position.day, position.topic, 1)
            ? Card{day, (position.topic + 1) % shape.TopicCount(), 0} : Card{day, position.topic, position.card + 1};
        rig.Next(rig.player.Sample(now + 10000, 0), position);
        now += 10100;
    }
    CHECK(position == (Card{day, (topic + 1) % shape.TopicCount(), 1}));

    // In month 2 the same topic's scan includes the appended addition cards in order.
    Rig unlocked(month2_date, shape);
    CHECK(unlocked.player.Month() == 2);
    now = 100;
    position = {day, topic, 0};
    const unsigned count2 = count1 + kLessonCounts[1][day][topic];
    CHECK(count2 > count1);
    for (unsigned step = 0; step <= count2; ++step) {
        CHECK(unlocked.draw.card == position);
        unlocked.Visible(now);
        unlocked.player.Drained(unlocked.draw.id, now + 100, true);
        position = position.card + 1 == shape.CardCount(position.day, position.topic, 2)
            ? Card{day, (position.topic + 1) % shape.TopicCount(), 0} : Card{day, position.topic, position.card + 1};
        unlocked.Next(unlocked.player.Sample(now + 10000, 0), position);
        now += 10100;
    }
    CHECK(position == (Card{day, (topic + 1) % shape.TopicCount(), 1}));

    // A manual jump into the scan resumes the linear flow from that position.
    Rig jumped(date, shape);
    jumped.Ready();
    jumped.Next(jumped.Click(4200, kUp), {day, topic, 1});
    jumped.Visible(4400);
    jumped.player.Drained(jumped.draw.id, 4500, true);
    jumped.Next(jumped.player.Sample(14400, 0), {day, topic, 2});

    // The unattended scan covers every month-1 card in every topic, then loops
    // the whole day back to topic 0 rather than stopping at the day boundary.
    Rig full(date, shape);
    now = 100;
    position = {day, topic, 0};
    unsigned total = 0;
    for (unsigned scan = 0; scan < shape.TopicCount(); ++scan) {
        total += shape.CardCount(day, scan, 1);
    }
    CHECK(total > shape.CardCount(day, topic, 1));
    for (unsigned step = 0; step <= total; ++step) {
        CHECK(full.draw.card == position);
        full.Visible(now);
        full.player.Drained(full.draw.id, now + 100, true);
        if (position.card + 1 == shape.CardCount(position.day, position.topic, 1)) {
            position.card = 0;
            position.topic = (position.topic + 1) % shape.TopicCount();
        } else {
            position.card += 1;
        }
        full.Next(full.player.Sample(now + 10000, 0), position);
        now += 10100;
    }
    CHECK(position == (Card{day, topic, 1}));
}

void YomimonNavigation() {
    const auto shape = DeckShape::Yomimon();
    const unsigned lesson = RoomyLesson();
    const unsigned day = lesson / 7;
    const unsigned topic = lesson % 7;
    const unsigned count1 = kLessonCounts[0][day][topic];
    const auto date = Shifted(2026, 12, 28, static_cast<int>(day));

    // Clicks move one card at a time through the whole topic and wrap at its end.
    Rig rig(date, shape);
    rig.Ready();
    Millis now = 4200;
    for (unsigned card = 1; card < count1; ++card) {
        rig.Next(rig.Click(now, kUp), {day, topic, card});
        rig.Visible(now + 200);
        rig.player.Drained(rig.draw.id, now + 300, true);
        now += 500;
    }
    rig.Next(rig.Click(now, kUp), {day, topic, 0});
    rig.Visible(now + 200);
    rig.player.Drained(rig.draw.id, now + 300, true);
    // Down at the first card wraps to the end of the active lesson.
    Rig wrap(date, shape);
    wrap.Ready();
    wrap.Next(wrap.Click(4200, kDown), {day, topic, count1 - 1});
    wrap.Visible(4500);
    wrap.player.Drained(wrap.draw.id, 4600, true);
    wrap.Next(wrap.Click(4700, kUp), {day, topic, 0});

    // Side holds cycle the day's topics.
    wrap.Visible(5000);
    wrap.player.Drained(wrap.draw.id, 5100, true);
    wrap.Next(wrap.Hold(5200, kDown), {day, (topic + shape.TopicCount() - 1) % shape.TopicCount(), 0});
    wrap.Release(6200);
    wrap.Visible(6300);
    wrap.player.Drained(wrap.draw.id, 6450, true);
    wrap.Next(wrap.Hold(6500, kUp), {day, topic, 0});
    wrap.Release(7500);

    // Front click and hold only wiggle the current picture.
    wrap.Visible(7650);
    wrap.player.Drained(wrap.draw.id, 7800, true);
    const auto clicked = wrap.Click(7900, kFront);
    CHECK(clicked.hop == wrap.draw && !clicked.draw && !clicked.speak && !clicked.sleep);
    wrap.player.HopFinished(wrap.draw.id, true);
    const auto held = wrap.Hold(8100, kFront, 450);
    CHECK(held.hop == wrap.draw && !held.draw && !held.speak && !held.sleep);
}

void Navigation() {
    Rig rig;
    rig.Ready();
    rig.Next(rig.Click(4200, kDown), {0, 0, 3});
    rig.Visible(4500);
    rig.player.Drained(rig.draw.id, 4600, true);
    rig.Next(rig.Click(4700, kUp), {0, 0, 0});
    rig.Visible(5000);
    rig.player.Drained(rig.draw.id, 5100, true);
    rig.Next(rig.Hold(5200, kDown), {0, 6, 0});
    rig.Release(6200);
    rig.Visible(6300);
    rig.player.Drained(rig.draw.id, 6450, true);
    rig.Next(rig.Hold(6500, kUp), {0, 0, 0});
    rig.Release(7500);
    rig.Visible(7650);
    rig.player.Drained(rig.draw.id, 7800, true);
    const auto held = rig.Hold(7900, kFront, 450);
    CHECK(held.hop == rig.draw && !held.draw && !held.speak && !held.sleep);
}

void Rollover() {
    Rig rig(Date::FromYmd(2026, 11, 29));
    rig.Ready();
    rig.Next(rig.Hold(4100, kUp), {6, 0, 0});
    rig.Release(5100);
    rig.Visible(5300);
    rig.player.ObserveDate(Date::FromYmd(2026, 11, 30));
    CHECK(rig.player.Sample(16000, 0).empty());
    rig.player.Drained(rig.draw.id, 16000, true);
    CHECK(rig.player.Sample(17499, 0).empty());
    rig.Next(rig.player.Sample(17500, 0), {0, 0, 0});
    rig.Visible(18000);
    rig.player.Drained(rig.draw.id, 18200, true);
    rig.player.ObserveDate(Date::FromYmd(2026, 12, 7));
    rig.Next(rig.Click(18500, kUp), {0, 0, 0});
}

void ShortCard() {
    Rig rig;
    CHECK(rig.player.Sample(1000, 0).empty());
    rig.Ready();
    CHECK(rig.player.Sample(10099, 0).empty());
    rig.Next(rig.player.Sample(10100, 0), {0, 0, 1});
}

void CenteredSpeech() {
    Rig rig;
    rig.player.Drawn(rig.draw.id, 100, true, 4000);
    CHECK(rig.player.Sample(3099, 0).empty());
    CHECK(rig.player.Sample(3100, 0).speak == rig.draw);
    CHECK(rig.Click(3300, kUp).empty());
    rig.player.Drained(rig.draw.id, 7100, true);
    CHECK(rig.player.Sample(10099, 0).empty());
    rig.Next(rig.player.Sample(10100, 0), {0, 0, 1});

    Rig preview;
    preview.player.Drawn(preview.draw.id, 100, true, 4000);
    preview.Next(preview.Click(500, kDown), {0, 0, 3});
    CHECK(preview.player.Sample(3100, 0).empty());

    Rig sleep;
    sleep.player.Drawn(sleep.draw.id, 100, true, 4000);
    CHECK(sleep.player.Sample(3000, kUp | kDown).empty());
    CHECK(sleep.player.Sample(3100, kUp | kDown).empty());
    const auto asleep = sleep.player.Sample(3900, kUp | kDown);
    CHECK(asleep.sleep && !asleep.speak);
    CHECK(sleep.player.Sample(4500, 0).empty());

    Rig during_speech;
    during_speech.player.Drawn(during_speech.draw.id, 100, true, 4000);
    CHECK(during_speech.player.Sample(3100, 0).speak == during_speech.draw);
    CHECK(during_speech.player.Sample(3200, kUp | kDown).empty());
    const auto interrupted = during_speech.player.Sample(4100, kUp | kDown);
    CHECK(interrupted.sleep && !interrupted.speak);
    during_speech.player.Drained(during_speech.draw.id, 4200, true);
    CHECK(during_speech.player.Sample(5000, 0).empty());

    Rig failure;
    failure.player.Drawn(failure.draw.id, 100, true, 4000);
    CHECK(failure.Click(500, kFront).hop == failure.draw);
    failure.player.HopFinished(failure.draw.id, false);
    CHECK(failure.player.Sample(3100, 0).empty());
}

void LongCard() {
    Rig rig;
    rig.Ready(16000);
    CHECK(rig.player.Sample(17499, 0).empty());
    rig.Next(rig.player.Sample(17500, 0), {0, 0, 1});
}

void RapidHop() {
    Rig rig;
    rig.Visible();
    const auto first = rig.Click(200, kFront);
    CHECK(first.hop == rig.draw && !first.draw && !first.speak);
    CHECK(rig.Click(400, kFront).empty());
    CHECK(rig.Click(600, kFront).empty());
    rig.player.HopFinished(rig.draw.id, true);
    const auto held = rig.Hold(900, kFront, 450);
    CHECK(held.hop == rig.draw && !held.draw && !held.speak && !held.sleep);
    CHECK(rig.player.Sample(1600, kFront).empty());
    rig.Release(1700);
    rig.player.Drained(rig.draw.id, 17000, true);
    rig.player.HopFinished(rig.draw.id, true);
    CHECK(rig.Click(17100, kFront).hop == rig.draw);
    const auto stale = rig.draw.id;
    rig.Next(rig.player.Sample(18500, 0), {0, 0, 1});
    rig.player.HopFinished(stale, false);
    rig.Visible(19000);
}

void Suppression() {
    Rig rig;
    rig.Visible();
    CHECK(rig.Click(200, kUp).empty());
    CHECK(rig.Click(400, kDown).empty());
    for (Buttons button : {kUp, kDown, kUp | kDown}) {
        Rig held;
        held.Visible();
        CHECK(held.player.Sample(800, button).empty());
        held.player.Drained(held.draw.id, 810, true);
        const auto still_held = held.player.Sample(1810, button);
        if (button == (kUp | kDown)) CHECK(still_held.sleep);
        else CHECK(still_held.empty());
        held.Release(1900);
        if (button != (kUp | kDown)) held.Next(held.Click(2000, kUp), {0, 0, 1});
    }
}

void Chord() {
    Rig rig;
    rig.Ready();
    CHECK(rig.player.Sample(8000, kUp).empty());
    CHECK(rig.player.Sample(8850, kUp | kDown).empty());
    CHECK(rig.player.Sample(8900, kUp | kDown).empty());
    CHECK(rig.player.Sample(9749, kUp | kDown).empty());
    auto effect = rig.player.Sample(9750, kUp | kDown);
    CHECK(effect.sleep && !effect.speak && !effect.draw && !effect.hop);
    CHECK(rig.player.Sample(12000, kUp | kDown).empty());

    Rig aborted;
    aborted.Ready();
    CHECK(aborted.player.Sample(8000, kUp | kDown).empty());
    CHECK(aborted.player.Sample(8350, kDown).empty());
    CHECK(aborted.player.Sample(9500, kDown).empty());
    aborted.Release(9600);
    aborted.Next(aborted.Click(9700, kDown), {0, 0, 3});
}

void HoldDeadline() {
    for (Buttons button : {kUp, kDown, kUp | kDown}) {
        Rig rig;
        rig.Ready();
        CHECK(rig.player.Sample(10099, button).empty());
        CHECK(rig.player.Sample(10100, button).empty());
        CHECK(rig.player.Sample(10150, button).empty());
        const auto result = rig.player.Sample(10999, button);
        if (button == (kUp | kDown)) CHECK(result.sleep);
        else rig.Next(result, {0, button == kUp ? 1u : 6u, 0});
    }
    Rig rig;
    rig.Ready();
    CHECK(rig.player.Sample(10099, kFront).empty());
    rig.Next(rig.player.Sample(10100, kFront), {0, 0, 1});
    CHECK(rig.player.Sample(10549, kFront).empty());
    rig.Release(10600);
}

void Errors() {
    Rig rig;
    rig.Ready();
    rig.Next(rig.player.Sample(10100, 0), {0, 0, 1});
    rig.player.Drawn(rig.draw.id, 10200, false, 10000);
    CHECK(rig.player.Sample(30000, 0).empty());
    rig.Next(rig.Click(30100, kUp), {0, 0, 1});
    rig.Visible(30500);
    rig.player.Drained(rig.draw.id, 31000, false);
    CHECK(rig.player.Sample(45000, 0).empty());
    rig.Next(rig.Click(46000, kUp), {0, 0, 2});
    rig.Visible(46500);
    CHECK(rig.Click(47000, kFront).hop == rig.draw);
    rig.player.HopFinished(rig.draw.id, false);
    CHECK(rig.Click(48000, kUp).empty());
    rig.player.Drained(rig.draw.id, 50000, true);
    CHECK(rig.player.Sample(65000, 0).empty());
    rig.Next(rig.Click(66000, kDown), {0, 0, 1});
}

void Wake() {
    WakeChord wake;
    CHECK(!wake.Sample(0, kUp | kDown));
    CHECK(!wake.next_check(0));
    CHECK(!wake.Sample(2000, kUp));
    CHECK(!wake.next_check(2000));
    CHECK(!wake.Sample(2100, 0));
    CHECK(wake.next_check(2100) == 2140);
    CHECK(!wake.Sample(2140, 0));
    CHECK(!wake.Sample(2200, kDown));
    CHECK(!wake.next_check(2200));
    CHECK(!wake.Sample(3500, kDown));
    CHECK(!wake.Sample(3600, kUp | kDown));
    CHECK(wake.next_check(3600) == 4500);
    CHECK(!wake.Sample(4499, kUp | kDown));
    CHECK(wake.Sample(4500, kUp | kDown));

    Rig rig;
    rig.Ready();
    rig.Next(rig.Click(5000, kUp), {0, 0, 1});
    rig.Visible(5200);
    rig.player.Drained(rig.draw.id, 6000, true);
    CHECK(rig.Hold(6100, kUp | kDown).sleep);
    rig.Next(rig.player.Wake(monday), {0, 0, 1});
    rig.Visible(8000);
    rig.player.Drained(rig.draw.id, 9000, true);
    CHECK(rig.player.Sample(9200, kUp | kDown).empty());
    rig.Release(9500);
    CHECK(rig.Hold(10000, kUp | kDown).sleep);
    rig.Next(rig.player.Wake(Date::FromYmd(2026, 11, 24)), {1, 1, 0});
}

void Put32(std::vector<uint8_t>& bytes, size_t offset, uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) bytes[offset + i] = (value >> (8 * i)) & 0xff;
}

void DeckAsset() {
    constexpr size_t header = 3140;
    constexpr size_t pcm = header + 15000;
    std::vector<uint8_t> bytes(pcm + 19);
    std::copy_n("MON1", 4, bytes.begin());
    for (size_t i = 0; i < 196; ++i) {
        Put32(bytes, 4 + i * 16, header);
        Put32(bytes, 8 + i * 16, pcm);
        Put32(bytes, 12 + i * 16, pcm + 6);
        Put32(bytes, 16 + i * 16, pcm + 13);
    }
    for (size_t offset : {pcm, pcm + 6, pcm + 13}) Put32(bytes, offset, 2);
    bytes[pcm + 17] = 0x34;
    bytes[pcm + 18] = 0xff;
    const Deck deck(bytes.data(), bytes.size());
    CHECK(deck.valid());
    CHECK(deck.Frame({6, 6, 3}, 1) == bytes.data() + header);
    CHECK(deck.Clip({6, 6, 3}, Language::Vietnamese, 1).Sample(0) == -204);
    CHECK(deck.SpeechDuration({6, 6, 3}, 1) == 1501);
    CHECK(!deck.Frame({7, 0, 0}, 1));
    CHECK(!deck.Frame({0, 0, 4}, 1));
    CHECK(!Deck(bytes.data(), header - 1).valid());
    CHECK(!Deck(bytes.data(), pcm - 1).Frame({0, 0, 0}, 1));
    Put32(bytes, 4, header - 1);
    CHECK(!deck.Frame({0, 0, 0}, 1));
    Put32(bytes, pcm, 1);
    CHECK(!deck.Clip({0, 0, 0}, Language::English, 1).data);
    Put32(bytes, pcm + 6, UINT32_MAX);
    CHECK(!deck.Clip({0, 0, 0}, Language::Korean, 1).data);
    Put32(bytes, 16, UINT32_MAX);
    CHECK(!deck.Clip({0, 0, 0}, Language::Vietnamese, 1).data);
    bytes[0] = 'X';
    CHECK(!Deck(bytes.data(), bytes.size()).valid());
}

// MON4 wire layout: magic, the little-endian total record count, then one 16-byte
// record per flattened curriculum card. Clip payloads follow a length word and,
// in the captioned formats, the caption geometry and pixels.
void Mon4Wire() {
    constexpr unsigned total = kTotalCards;
    constexpr size_t records_offset = 8;
    constexpr size_t header = records_offset + total * 16;
    constexpr size_t english = header + total - 1 + kFrameBytes;
    constexpr size_t korean = english + 4 + 4 + 3 + 3;
    constexpr size_t vietnamese = korean + 4 + 4 + 16 + 16;
    constexpr size_t end = vietnamese + 4 + 4 + 2 + 1;
    std::vector<uint8_t> bytes(end);
    std::copy_n("MON4", 4, bytes.begin());
    Put32(bytes, 4, total);
    for (size_t index = 0; index < total; ++index) {
        const size_t record = records_offset + index * 16;
        Put32(bytes, record, header + index);
        Put32(bytes, record + 4, english);
        Put32(bytes, record + 8, korean);
        Put32(bytes, record + 12, vietnamese);
    }
    // English: a 3x1 caption in the center column, then three mu-law samples.
    Put32(bytes, english, 3);
    bytes[english + 4] = 16; bytes[english + 5] = 0; bytes[english + 6] = 3; bytes[english + 7] = 1;
    bytes[english + 8] = 0x11; bytes[english + 9] = 0x22; bytes[english + 10] = 0x33;
    bytes[english + 11] = 0xff; bytes[english + 12] = 0x7f; bytes[english + 13] = 0xfe;
    // Korean: sixteen samples behind a 4x4 caption in the left column.
    Put32(bytes, korean, 16);
    bytes[korean + 4] = 0; bytes[korean + 5] = 0; bytes[korean + 6] = 4; bytes[korean + 7] = 4;
    bytes[korean + 24] = 0x00; bytes[korean + 25] = 0x80;
    // Vietnamese: one sample behind a 2x1 caption in the right column.
    Put32(bytes, vietnamese, 1);
    bytes[vietnamese + 4] = 34; bytes[vietnamese + 5] = 0; bytes[vietnamese + 6] = 2; bytes[vietnamese + 7] = 1;
    bytes[vietnamese + 10] = 0x7e;

    const Deck deck(bytes.data(), bytes.size());
    CHECK(deck.valid());
    CHECK(deck.shape().IsYomimon());
    // Records are addressed in flattened lesson order at every month.
    const Card first{0, 0, 0};
    CHECK(deck.Frame(first, 1) == bytes.data() + header + kLessonOffsets[0][0][0]);
    unsigned addition_day = kWeekdays, addition_topic = 0;
    for (unsigned d = 0; d < kWeekdays; ++d) {
        for (unsigned t = 0; t < kDailyCatalogTopics; ++t) {
            if (kLessonCounts[1][d][t] > 0 && addition_day == kWeekdays) {
                addition_day = d;
                addition_topic = t;
            }
        }
    }
    CHECK(addition_day < kWeekdays);
    const Card addition{addition_day, addition_topic, kLessonCounts[0][addition_day][addition_topic]};
    CHECK(!deck.Frame(addition, 1));
    CHECK(deck.Frame(addition, 2) == bytes.data() + header + kLessonOffsets[1][addition_day][addition_topic]);
    CHECK(deck.Frame(addition, kMonths) == bytes.data() + header + kLessonOffsets[1][addition_day][addition_topic]);

    const auto en = deck.Clip(first, Language::English, 1);
    const auto ko = deck.Clip(first, Language::Korean, 1);
    const auto vi = deck.Clip(first, Language::Vietnamese, 1);
    CHECK(en.data && en.samples == 3);
    CHECK(en.Sample(0) == 0 && en.Sample(1) == 0 && en.Sample(2) == 8);
    CHECK(ko.data && ko.samples == 16 && ko.Sample(0) == -32124 && ko.Sample(1) == 32124);
    CHECK(vi.data && vi.samples == 1 && vi.Sample(0) == -8);
    CHECK(deck.SpeechDuration(first, 1) == 1502);
    CHECK(deck.Speech()[0].language == Language::Korean);
    CHECK(deck.Speech()[1].language == Language::English);
    CHECK(deck.Speech()[2].language == Language::Vietnamese);

    std::array<uint8_t, kCaptionBytes> captions;
    captions.fill(0xff);
    CHECK(deck.HasCaptions());
    CHECK(deck.DrawCaption(first, Language::English, 1, captions.data()));
    CHECK(captions[16] == 0x11 && captions[17] == 0x22 && captions[18] == 0x33);
    CHECK(captions[15] == 0xff && captions[19] == 0xff);
    CHECK(captions[0] == 0xff);
    const auto after_english = captions;
    CHECK(deck.DrawCaption(first, Language::Korean, 1, captions.data()));
    for (size_t i = 16; i < 34; ++i) CHECK(captions[i] == after_english[i]);
    CHECK(deck.DrawCaption(first, Language::Vietnamese, 1, captions.data()));
    CHECK(!deck.DrawCaption({7, 0, 0}, Language::English, 1, captions.data()));
    CHECK(!deck.DrawCaption(addition, Language::English, 1, captions.data()));
    CHECK(deck.DrawCaption(addition, Language::English, 2, captions.data()));

    CHECK(!Deck(bytes.data(), 3).valid());
    CHECK(!Deck(bytes.data(), records_offset - 1).valid());
    CHECK(!Deck(bytes.data(), header - 1).valid());
    CHECK(!Deck(bytes.data(), bytes.size() - 1).Clip(first, Language::Vietnamese, 1).data);

    auto wrong_count = bytes;
    Put32(wrong_count, 4, total - 1);
    CHECK(!Deck(wrong_count.data(), wrong_count.size()).valid());
    Put32(wrong_count, 4, total + 1);
    CHECK(!Deck(wrong_count.data(), wrong_count.size()).valid());

    constexpr unsigned family_total = family_yomimon_schedule::kTotalCards;
    constexpr size_t family_header = 8 + family_total * 16;
    std::vector<uint8_t> family_bytes(family_header);
    std::copy_n("MON4", 4, family_bytes.begin());
    Put32(family_bytes, 4, family_total);
    const Deck family_deck(family_bytes.data(), family_bytes.size());
    CHECK(family_deck.valid());
    const auto family_shape = family_deck.shape();
    CHECK(family_shape.CardCount(0, 0, 1) == family_yomimon_schedule::kLessonCounts[0][0][0]);
    CHECK(!family_shape.Contains({0, 0, family_yomimon_schedule::kLessonCounts[0][0][0]}, 1));
    CHECK(family_shape.Contains({0, 0, family_yomimon_schedule::kLessonCounts[0][0][0]}, 2));
    CHECK(family_shape.Index({0, 0, family_yomimon_schedule::kLessonCounts[0][0][0]}, 2) ==
        family_yomimon_schedule::kLessonOffsets[1][0][0]);

    auto mon2 = bytes;
    std::copy_n("MON2", 4, mon2.begin());
    CHECK(!Deck(mon2.data(), mon2.size()).valid());

    auto bad_frame = bytes;
    Put32(bad_frame, records_offset, header - 1);
    CHECK(!Deck(bad_frame.data(), bad_frame.size()).Frame(first, 1));
    Put32(bad_frame, vietnamese, UINT32_MAX);
    CHECK(!Deck(bad_frame.data(), bad_frame.size()).Clip(first, Language::Vietnamese, 1).data);

    // A caption outside its language column disables both the caption and the clip.
    auto bad_caption = bytes;
    bad_caption[english + 4] = 0;
    const Deck captioned(bad_caption.data(), bad_caption.size());
    CHECK(!captioned.DrawCaption(first, Language::English, 1, captions.data()));
    CHECK(!captioned.Clip(first, Language::English, 1).data);
}

void GeneratedDeck(const char* path) {
    std::ifstream input(path, std::ios::binary);
    CHECK(input.is_open());
    const std::istreambuf_iterator<char> end;
    const std::vector<uint8_t> bytes(std::istreambuf_iterator<char>{input}, end);
    const Deck deck(bytes.data(), bytes.size());
    CHECK(deck.valid());
    const auto shape = deck.shape();
    for (unsigned month = 1; month <= kMonths; ++month) {
        for (unsigned day = 0; day < shape.DayCount(); ++day) {
            for (unsigned topic = 0; topic < shape.TopicCount(); ++topic) {
                for (unsigned index = 0; index < shape.CardCount(day, topic, month); ++index) {
                    const Card card{day, topic, index};
                    const auto* frame = deck.Frame(card, month);
                    CHECK(frame);
                    std::array<uint8_t, kCaptionBytes> captions;
                    captions.fill(0xff);
                    if (deck.HasCaptions()) {
                        CHECK(std::equal(captions.begin(), captions.end(), frame + kFrameBytes - kCaptionBytes));
                        std::array<uint8_t, kFrameBytes> raised, rest;
                        const auto area = MakeHop(frame, raised.data(), rest.data());
                        CHECK(area.width > 0 && area.y + area.height <= kHeight - kCaptionHeight);
                    }
                    for (const auto step : deck.Speech()) {
                        const auto clip = deck.Clip(card, step.language, month);
                        CHECK(clip.data && clip.samples > 0);
                        if (!deck.HasCaptions()) continue;
                        const auto previous = captions;
                        CHECK(deck.DrawCaption(card, step.language, month, captions.data()));
                        bool added_ink = false;
                        for (size_t i = 0; i < captions.size(); ++i) {
                            const auto x = i % kStride;
                            const auto column = x < 16 ? Language::Korean : x < 34 ? Language::English : Language::Vietnamese;
                            if (column == step.language) added_ink |= captions[i] != 0xff;
                            else CHECK(captions[i] == previous[i]);
                        }
                        CHECK(added_ink);
                    }
                }
            }
        }
    }
}

void Abc() {
    constexpr std::string_view letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZET";
    std::array<bool, 26> seen{};
    for (unsigned day = 0; day < 7; ++day) {
        Rig rig(Date::FromYmd(2026, 11, 23 + day));
        const auto steps = (2u + 7u - day) % 7u;
        Millis now = 100;
        for (unsigned step = 0; step < steps; ++step) {
            rig.Visible(now);
            rig.player.Drained(rig.draw.id, now + 1000, true);
            const auto topic = (rig.draw.card.topic + 1u) % 7u;
            rig.Next(rig.Hold(now + 1100, kUp), {day, topic, 0});
            rig.Release(now + 2100);
            now += 2200;
        }
        for (unsigned card = 0; card < 4; ++card) {
            CHECK(rig.draw.card == (Card{day, 2, card}));
            const auto index = rig.draw.card.Index();
            CHECK(index == day * 28 + 8 + card);
            seen[letters[(index / 28) * 4 + index % 4] - 'A'] = true;
            rig.Visible(now);
            rig.player.Drained(rig.draw.id, now + 1000, true);
            rig.Next(rig.Click(now + 1100, kUp), {day, 2, (card + 1u) % 4u});
            now += 1300;
        }
    }
    CHECK(std::all_of(seen.begin(), seen.end(), [](bool value) { return value; }));
}


void UpdateGesture() {
    constexpr Buttons all = kUp | kDown | kFront;
    Rig rig;
    rig.Ready();
    CHECK(rig.player.Sample(8000, kUp | kDown).empty());
    CHECK(rig.player.Sample(8500, all).empty());
    CHECK(rig.player.Sample(10499, all).empty());
    const auto effect = rig.player.Sample(10500, all);
    CHECK(effect.update && !effect.sleep && !effect.speak && !effect.draw && !effect.hop);
    CHECK(rig.player.Sample(12000, all).empty());
    CHECK(rig.player.Sample(12040, 0).empty());
    rig.Next(rig.player.UpdateFinished(monday), {0, 0, 0});
    rig.Release(12100);
    CHECK(rig.Hold(12500, kUp | kDown).sleep);

    Rig aborted;
    aborted.Ready();
    CHECK(aborted.player.Sample(8000, all).empty());
    CHECK(aborted.player.Sample(8500, kUp | kDown).empty());
    CHECK(aborted.player.Sample(9600, kUp | kDown).empty());
    aborted.Release(9700);
    aborted.Next(aborted.Click(9800, kDown), {0, 0, 3});

    Rig simultaneous;
    simultaneous.Ready();
    CHECK(simultaneous.player.Sample(8000, all).empty());
    CHECK(simultaneous.player.Sample(8899, all).empty());
    CHECK(simultaneous.player.Sample(9999, all).empty());
    CHECK(simultaneous.player.Sample(10000, all).update);
}

bool DigestEquals(const std::array<uint8_t, 32>& digest, const char* expected) {
    char hex[65]{};
    WriteSha256Hex(digest, hex);
    return std::strcmp(hex, expected) == 0;
}

void Sha256Test() {
    Sha256 empty;
    CHECK(DigestEquals(empty.Finish(), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
    Sha256 abc;
    abc.Update("a", 1);
    abc.Update("bc", 2);
    CHECK(DigestEquals(abc.Finish(), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));

    const std::array<uint8_t, 20> key{{
        0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b,
        0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b,
    }};
    HmacSha256 hmac(key.data(), key.size());
    hmac.Update("Hi There", 8);
    CHECK(DigestEquals(hmac.Finish(), "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7"));

    std::array<uint8_t, 32> parsed{};
    CHECK(ParseSha256Hex("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", &parsed));
    CHECK(!ParseSha256Hex("ba7816", &parsed));
}

void UpdateManifestTest() {
    constexpr std::string_view json = R"({
        "version": 7,
        "firmware_url": "http://server/monica.bin",
        "firmware_size": 1234,
        "firmware_sha256": "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
        "deck_url": "http://server/deck.bin",
        "deck_size": 4567,
        "deck_sha256": "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
        "screen_url": "http://server/sleep-screen.rle",
        "screen_size": 890,
        "screen_sha256": "1111111111111111111111111111111111111111111111111111111111111111",
        "signature": "be8cf8120767f1558767dded47d0c07a78aaeb08c4142981be8d0e37b6de8a4f"
    })";
    UpdateManifest manifest;
    CHECK(ParseUpdateManifest(json, &manifest));
    CHECK(manifest.version == 7);
    CHECK(manifest.firmware.present && manifest.deck.present && manifest.screen.present && manifest.has_signature);
    CHECK(std::strcmp(manifest.firmware.url.data(), "http://server/monica.bin") == 0);
    CHECK(manifest.firmware.size == 1234 && manifest.deck.size == 4567);
    CHECK(DigestEquals(manifest.firmware.sha256, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));

    std::array<uint8_t, kManifestCanonicalCapacity> canonical{};
    size_t canonical_size = 0;
    CHECK(CanonicalizeUpdateManifest(manifest, canonical.data(), canonical.size(), &canonical_size));
    const std::string_view text(reinterpret_cast<char*>(canonical.data()), canonical_size);
    CHECK(text.find("monica-update-v1\nversion=7\n") == 0);
    CHECK(text.find("firmware.url=http://server/monica.bin\n") != std::string_view::npos);
    CHECK(text.find("deck.sha256=e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855\n") != std::string_view::npos);
    CHECK(text.find("screen.url=http://server/sleep-screen.rle\n") != std::string_view::npos);
    CHECK(text.find("screen.sha256=1111111111111111111111111111111111111111111111111111111111111111\n") != std::string_view::npos);

    std::array<uint8_t, 32> key{};
    for (size_t i = 0; i < key.size(); ++i) key[i] = static_cast<uint8_t>(i + 1);
    CHECK(VerifyUpdateManifest(manifest, key));
    manifest.firmware.size += 1;
    CHECK(!VerifyUpdateManifest(manifest, key));
    key[0] ^= 1;
    CHECK(!VerifyUpdateManifest(manifest, key));

    UpdateManifest invalid;
    CHECK(!ParseUpdateManifest("{\"version\":7}", &invalid));
    CHECK(!ParseUpdateManifest("{\"version\":7,\"firmware_url\":\"http://server/monica.bin\"}", &invalid));
    CHECK(!ParseUpdateManifest("{\"version\":7,\"firmware_url\":\"ftp://server/monica.bin\",\"firmware_size\":1,\"firmware_sha256\":\"e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855\"}", &invalid));
    CHECK(!ParseUpdateManifest("{\"version\":7,\"firmware_url\":\"https://server/monica.bin\",\"firmware_size\":1,\"firmware_sha256\":\"e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855\"}", &invalid));
}


void HttpUrlTest() {
    HttpUrl url;
    CHECK(ParseHttpUrl("http://192.168.1.20/manifest.json", &url));
    CHECK(std::strcmp(url.host.data(), "192.168.1.20") == 0);
    CHECK(std::strcmp(url.target.data(), "/manifest.json") == 0);
    CHECK(url.port == 80);
    CHECK(ParseHttpUrl("http://dell.local:8000/a/b/manifest.json?x=1", &url));
    CHECK(std::strcmp(url.host.data(), "dell.local") == 0);
    CHECK(std::strcmp(url.target.data(), "/a/b/manifest.json?x=1") == 0);
    CHECK(url.port == 8000);
    CHECK(!ParseHttpUrl("https://dell.local/manifest.json", &url));
    CHECK(!ParseHttpUrl("http:///manifest.json", &url));
    CHECK(!ParseHttpUrl("http://dell.local:/manifest.json", &url));
    CHECK(!ParseHttpUrl("http://dell.local:0/manifest.json", &url));
    CHECK(!ParseHttpUrl("http://dell.local:65536/manifest.json", &url));
    CHECK(!ParseHttpUrl("http://dell.local:abc/manifest.json", &url));
    CHECK(!ParseHttpUrl("http://user@dell.local/manifest.json", &url));
}

void PackedFrameTest() {
    std::vector<uint8_t> packed;
    for (unsigned i = 0; i < 117; ++i) packed.insert(packed.end(), {255, 0xff});
    packed.insert(packed.end(), {151, 0xff});
    std::array<uint8_t, kFrameBytes> frame{};
    CHECK(UnpackFrame(packed.data(), packed.size(), frame.data(), frame.size()));
    CHECK(std::all_of(frame.begin(), frame.end(), [](uint8_t byte) { return byte == 0xff; }));

    const std::array<uint8_t, 6> literal{{2, 1, 2, 3, 128, 4}};
    std::array<uint8_t, 4> small{};
    CHECK(UnpackFrame(literal.data(), literal.size(), small.data(), small.size()));
    CHECK(small == (std::array<uint8_t, 4>{{1, 2, 3, 4}}));
    const std::array<uint8_t, 2> truncated{{2, 1}};
    CHECK(!UnpackFrame(truncated.data(), truncated.size(), small.data(), small.size()));
    const std::array<uint8_t, 2> overrun{{129, 5}};
    CHECK(!UnpackFrame(overrun.data(), overrun.size(), small.data(), small.size()));
}


unsigned InkCount(const std::array<uint8_t, kFrameBytes>& frame, int x0, int y0, int width, int height) {
    unsigned count = 0;
    for (int y = y0; y < y0 + height; ++y) {
        for (int x = x0; x < x0 + width; ++x) {
            count += !(frame[y * kStride + x / 8] & (0x80 >> (x % 8)));
        }
    }
    return count;
}

void StatusOverlayTest() {
    std::array<uint8_t, kFrameBytes> frame;
    frame.fill(0xff);
    DrawSleepStatus(frame.data(), {true, true, 87});
    CHECK(InkCount(frame, 8, 2, 18, 16) > 20);
    CHECK(InkCount(frame, 34, 2, 78, 16) > 50);
    CHECK(InkCount(frame, 0, 20, kWidth, kHeight - 20) == 0);

    const auto eighty_seven = frame;
    DrawSleepStatus(frame.data(), {true, true, 88});
    CHECK(frame != eighty_seven);

    frame.fill(0xff);
    DrawSleepStatus(frame.data(), {false, false, 0});
    CHECK(InkCount(frame, 8, 2, 18, 16) == 0);
    CHECK(InkCount(frame, 34, 2, 78, 16) > 20);
    DrawSleepStatus(nullptr, {true, true, 100});
}


void PublishedScreenTest() {
    const std::array<uint8_t, 5> payload{{1, 2, 3, 4, 5}};
    Sha256 sha;
    sha.Update(payload.data(), payload.size());
    std::array<uint8_t, kPublishedScreenHeaderBytes + payload.size()> stored{};
    CHECK(WritePublishedScreenHeader(stored.data(), stored.size(), payload.size(), sha.Finish()));
    std::copy(payload.begin(), payload.end(), stored.begin() + kPublishedScreenHeaderBytes);
    PublishedScreen screen;
    CHECK(ParsePublishedScreen(stored.data(), stored.size(), &screen));
    CHECK(screen.size == payload.size());
    CHECK(std::equal(payload.begin(), payload.end(), screen.data));

    auto corrupted = stored;
    corrupted[kPublishedScreenHeaderBytes] ^= 1;
    CHECK(!ParsePublishedScreen(corrupted.data(), corrupted.size(), &screen));
    corrupted = stored;
    corrupted[8] = 0xff;
    corrupted[9] = 0xff;
    CHECK(!ParsePublishedScreen(corrupted.data(), corrupted.size(), &screen));
    CHECK(!ParsePublishedScreen(stored.data(), stored.size() - 1, &screen));
    stored[0] = 'X';
    CHECK(!ParsePublishedScreen(stored.data(), stored.size(), &screen));
}

void ClockSetup() {
    const auto monday = ParseLocalTime("2026-11-23 08:09:10");
    CHECK(monday && monday->tm_wday == 1 && monday->tm_hour == 8 && monday->tm_min == 9);
    const auto leap = ParseLocalTime("2028-02-29 23:59:59");
    CHECK(leap && leap->tm_wday == 2 && leap->tm_mday == 29);
    CHECK(!ParseLocalTime("2026-02-29 00:00:00"));
    CHECK(!ParseLocalTime("2026-11-23 24:00:00"));
    CHECK(!ParseLocalTime("2026-1X-23 08:09:10"));
}

void Speech() {
    constexpr std::array<Language, 3> order = {Language::English, Language::Korean, Language::Vietnamese};
    constexpr std::array<Millis, 3> pauses = {750, 750, 0};
    const std::array<uint8_t, 3140> bytes = {'M', 'O', 'N', '1'};
    const Deck deck(bytes.data(), bytes.size());
    CHECK(deck.valid());
    const auto& speech = deck.Speech();
    CHECK(speech.size() == order.size());
    for (size_t step = 0; step < order.size(); ++step) {
        CHECK(speech[step].language == order[step]);
        CHECK(speech[step].pause_ms == pauses[step]);
    }
}

void Hop() {
    std::array<uint8_t, kFrameBytes> frame;
    std::array<uint8_t, kFrameBytes> raised;
    std::array<uint8_t, kFrameBytes> rest;
    frame.fill(255);
    CHECK(!MakeHop(frame.data(), raised.data(), rest.data()).width);
    frame[50 * 120 + 22] = 0x81;
    const auto area = MakeHop(frame.data(), raised.data(), rest.data());
    CHECK(area.x == 176 && area.y == 108 && area.width == 8 && area.height == 13);
    CHECK(raised[0] == 0x81 && raised[12] == 255);
    CHECK(rest[0] == 255 && rest[12] == 0x81);
    frame[0] = 0;
    CHECK(!MakeHop(frame.data(), raised.data(), rest.data()).width);
}

int main(int argc, char** argv) {
    if (argc == 3 && std::string_view(argv[1]) == "generated-deck") {
        GeneratedDeck(argv[2]);
        return 0;
    }
    using Test = void (*)();
    const std::pair<std::string_view, Test> tests[] = {
        {"schedule", Schedule}, {"navigation", Navigation}, {"rollover", Rollover},
        {"short-card", ShortCard}, {"centered-speech", CenteredSpeech}, {"long-card", LongCard}, {"rapid-hop", RapidHop},
        {"suppression", Suppression}, {"chord", Chord}, {"hold-deadline", HoldDeadline},
        {"errors", Errors}, {"wake", Wake}, {"deck", DeckAsset}, {"abc", Abc},
        {"autoplay-flow", AutoplayFlow}, {"curriculum-months", CurriculumMonths}, {"curriculum-shape", CurriculumShape},
        {"month-rollover", MonthRollover}, {"yomimon-autoplay", YomimonAutoplay},
        {"yomimon-navigation", YomimonNavigation}, {"mon4-wire", Mon4Wire},
        {"speech", Speech}, {"hop", Hop}, {"clock", ClockSetup},
        {"update-gesture", UpdateGesture}, {"sha256", Sha256Test},
        {"update-manifest", UpdateManifestTest}, {"http-url", HttpUrlTest},
        {"packed-frame", PackedFrameTest}, {"status-overlay", StatusOverlayTest},
        {"published-screen", PublishedScreenTest},
    };
    if (argc != 2) return 2;
    for (auto [name, run] : tests) {
        if (name == argv[1]) {
            run();
            return 0;
        }
    }
    return 2;
}
