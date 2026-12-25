#include <algorithm>
#include <array>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string_view>
#include <vector>

#include "clock_setup.h"
#include "deck.h"
#include "hop.h"
#include "player.h"

using namespace monica;

#define CHECK(...) do {     if (!(__VA_ARGS__)) {         std::cerr << __LINE__ << ": " << #__VA_ARGS__ << '\n';         std::exit(1);     } } while (false)

const Date monday = Date::FromYmd(2026, 11, 23);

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
        CHECK(!effects.speak && !effects.hop && !effects.sleep);
        draw = *effects.draw;
    }
};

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
        CHECK(held.player.Sample(1810, button).empty());
        held.Release(1900);
        held.Next(held.Click(2000, kUp), {0, 0, 1});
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
    CHECK(deck.Frame({6, 6, 3}) == bytes.data() + header);
    CHECK(deck.Clip({6, 6, 3}, Language::Vietnamese).Sample(0) == -204);
    CHECK(deck.SpeechDuration({6, 6, 3}) == 1501);
    CHECK(!deck.Frame({7, 0, 0}));
    CHECK(!deck.Frame({0, 0, 4}));
    CHECK(!Deck(bytes.data(), header - 1).valid());
    CHECK(!Deck(bytes.data(), pcm - 1).Frame({0, 0, 0}));
    Put32(bytes, 4, header - 1);
    CHECK(!deck.Frame({0, 0, 0}));
    Put32(bytes, pcm, 1);
    CHECK(!deck.Clip({0, 0, 0}, Language::English).data);
    Put32(bytes, pcm + 6, UINT32_MAX);
    CHECK(!deck.Clip({0, 0, 0}, Language::Korean).data);
    Put32(bytes, 16, UINT32_MAX);
    CHECK(!deck.Clip({0, 0, 0}, Language::Vietnamese).data);
    bytes[0] = 'X';
    CHECK(!Deck(bytes.data(), bytes.size()).valid());
}

void Catalog() {
    constexpr std::array<unsigned, 10> sizes = {50, 16, 40, 30, 18, 12, 40, 10, 16, 8};
    constexpr size_t records_offset = 44;
    constexpr size_t header = records_offset + 240 * 16;
    constexpr size_t english = header + 239 + kFrameBytes;
    constexpr size_t korean = english + 4 + 3;
    constexpr size_t vietnamese = korean + 4 + 16;
    std::vector<uint8_t> bytes(vietnamese + 4 + 1);
    std::copy_n("MON2", 4, bytes.begin());
    for (size_t topic = 0; topic < sizes.size(); ++topic) Put32(bytes, 4 + topic * 4, sizes[topic]);
    for (size_t index = 0; index < 240; ++index) {
        const size_t record = records_offset + index * 16;
        Put32(bytes, record, header + index);
        Put32(bytes, record + 4, english);
        Put32(bytes, record + 8, korean);
        Put32(bytes, record + 12, vietnamese);
    }
    Put32(bytes, english, 3);
    Put32(bytes, korean, 16);
    Put32(bytes, vietnamese, 1);
    bytes[english + 4] = 0xff;
    bytes[english + 5] = 0x7f;
    bytes[english + 6] = 0xfe;
    bytes[korean + 4] = 0x00;
    bytes[korean + 5] = 0x80;
    bytes[vietnamese + 4] = 0x7e;

    const Deck deck(bytes.data(), bytes.size());
    CHECK(deck.valid());
    CHECK(deck.shape().IsCatalog());
    const auto shape = deck.shape();
    CHECK(shape.DayCount() == 14 && shape.TopicCount() == 3);
    std::array<unsigned, sizes.size() + 1> boundaries{};
    for (unsigned topic = 0; topic < sizes.size(); ++topic) {
        boundaries[topic + 1] = boundaries[topic] + sizes[topic];
    }
    auto next_record = boundaries;
    std::array<unsigned, sizes.size()> lesson_counts{};
    for (unsigned day = 0; day < shape.DayCount(); ++day) {
        unsigned previous_categories = 0;
        for (unsigned topic = 0; topic < shape.TopicCount(); ++topic) {
            const auto first = shape.Index({day, topic, 0});
            CHECK(first < 240);
            const auto category = std::upper_bound(boundaries.begin(), boundaries.end(), first) -
                boundaries.begin() - 1;
            CHECK(!(previous_categories & (1u << category)));
            previous_categories |= 1u << category;
            ++lesson_counts[category];
            const auto count = shape.CardCount(day, topic);
            for (unsigned card = 0; card < count; ++card) {
                const Card item{day, topic, card};
                const auto index = next_record[category]++;
                CHECK(index < boundaries[category + 1]);
                CHECK(deck.Frame(item) == bytes.data() + header + index);
                const auto set = shape.SetFor(item);
                CHECK(set.begin <= card && card < set.end && set.end <= count);
                CHECK(set.end - set.begin >= 4 && set.end - set.begin <= 5);
            }
            CHECK(!deck.Frame({day, topic, count}));
        }
    }
    for (unsigned topic = 0; topic < sizes.size(); ++topic) {
        CHECK(next_record[topic] == boundaries[topic + 1]);
    }
    CHECK(lesson_counts == (std::array<unsigned, sizes.size()>{10, 1, 10, 7, 1, 1, 9, 1, 1, 1}));
    CHECK(shape.Index({1, 0, 0}) == 216); // Week 1 Tuesday begins with Body Parts.
    CHECK(shape.Index({8, 0, 0}) == 50);  // Week 2 Tuesday begins with Insects.
    CHECK(!deck.Frame({0, 3, 0}));
    CHECK(!deck.Frame({14, 0, 0}));

    const Card last{10, 0, 7};
    CHECK(shape.Index(last) == 239);
    const auto en = deck.Clip(last, Language::English);
    const auto ko = deck.Clip(last, Language::Korean);
    const auto vi = deck.Clip(last, Language::Vietnamese);
    CHECK(en.data && en.samples == 3);
    CHECK(en.Sample(0) == 0 && en.Sample(1) == 0 && en.Sample(2) == 8);
    CHECK(ko.data && ko.samples == 16 && ko.Sample(0) == -32124 && ko.Sample(1) == 32124);
    CHECK(vi.data && vi.samples == 1 && vi.Sample(0) == -8);
    CHECK(deck.SpeechDuration(last) == 1502);
    CHECK(deck.Speech()[0].language == Language::Korean);
    CHECK(deck.Speech()[1].language == Language::English);
    CHECK(deck.Speech()[2].language == Language::Vietnamese);

    CHECK(!Deck(bytes.data(), 3).valid());
    CHECK(!Deck(bytes.data(), records_offset - 1).valid());
    CHECK(!Deck(bytes.data(), header - 1).valid());
    CHECK(!Deck(bytes.data(), bytes.size() - 1).Clip(last, Language::Vietnamese).data);
    Put32(bytes, records_offset, header - 1);
    CHECK(!deck.Frame({0, 0, 0}));
    Put32(bytes, vietnamese, UINT32_MAX);
    CHECK(!deck.Clip(last, Language::Vietnamese).data);
    // Keep the total fixed while changing two category boundaries.
    Put32(bytes, 4, sizes[0] - 1);
    Put32(bytes, 8, sizes[1] + 1);
    CHECK(!Deck(bytes.data(), bytes.size()).valid());
}

void CatalogNavigation() {
    const auto shape = DeckShape::Catalog();
    CHECK(Rig(Date{}, shape).draw.card == (Card{0, 0, 0}));
    for (unsigned day = 0; day < shape.DayCount(); ++day) {
        const auto date = day < 4 ? Date::FromYmd(2026, 12, 28 + day) : Date::FromYmd(2027, 1, day - 3);
        Rig automatic(date, shape);
        auto now = Millis{100};
        const auto first = shape.SetFor({day, 0, 0});
        for (unsigned card = 0; card < first.end; ++card) {
            CHECK(automatic.draw.card == (Card{day, 0, card}));
            automatic.Visible(now);
            automatic.player.Drained(automatic.draw.id, now + 100, true);
            const auto next = card + 1 == first.end ? 0u : card + 1;
            automatic.Next(automatic.player.Sample(now + 10000, 0), {day, 0, next});
            now += 10100;
        }
    }
    CHECK(Rig(Date::FromYmd(2027, 1, 11), shape).draw.card == (Card{0, 0, 0}));

    Rig rig(Date::FromYmd(2026, 12, 29), shape);
    rig.Ready();
    rig.Next(rig.Click(4200, kDown), {1, 0, 15});
    auto now = Millis{4500};
    for (unsigned index : {0u, 1u, 2u, 3u, 4u}) {
        rig.Visible(now);
        rig.player.Drained(rig.draw.id, now + 100, true);
        rig.Next(rig.Click(now + 200, kUp), {1, 0, index});
        now += 500;
    }
    rig.Visible(now);
    rig.player.Drained(rig.draw.id, now + 100, true);
    const auto held = rig.Hold(now + 200, kFront, 450);
    CHECK(held.hop == rig.draw && !held.draw && !held.speak && !held.sleep);
    rig.Release(now + 700);
    rig.player.HopFinished(rig.draw.id, true);
    rig.Next(rig.player.Sample(now + 10000, 0), {1, 0, 5});
    now += 10100;
    rig.Visible(now);
    rig.player.Drained(rig.draw.id, now + 100, true);
    rig.Next(rig.Hold(now + 200, kDown), {1, 2, 0});
    rig.Release(now + 1200);
    rig.Visible(now + 1300);
    rig.player.Drained(rig.draw.id, now + 1400, true);
    rig.Next(rig.Hold(now + 1500, kUp), {1, 0, 0});

    Rig rollover(Date::FromYmd(2027, 1, 3), shape);
    rollover.Visible();
    rollover.player.ObserveDate(Date::FromYmd(2027, 1, 4));
    CHECK(rollover.player.Sample(10100, 0).empty());
    rollover.player.Drained(rollover.draw.id, 10200, true);
    rollover.Next(rollover.player.Sample(11700, 0), {7, 0, 0});
    rollover.Visible(12000);
    rollover.player.Drained(rollover.draw.id, 12100, true);
    CHECK(rollover.Hold(12200, kUp | kDown).sleep);
    rollover.Next(rollover.player.Wake(Date::FromYmd(2027, 1, 11)), {0, 0, 0});
}

void GeneratedDeck(const char* path) {
    std::ifstream input(path, std::ios::binary);
    CHECK(input.is_open());
    const std::istreambuf_iterator<char> end;
    const std::vector<uint8_t> bytes(std::istreambuf_iterator<char>{input}, end);
    const Deck deck(bytes.data(), bytes.size());
    CHECK(deck.valid());
    const auto shape = deck.shape();
    for (unsigned day = 0; day < shape.DayCount(); ++day) {
        for (unsigned topic = 0; topic < shape.TopicCount(); ++topic) {
            for (unsigned index = 0; index < shape.CardCount(day, topic); ++index) {
                const Card card{day, topic, index};
                const auto* frame = deck.Frame(card);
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
                    const auto clip = deck.Clip(card, step.language);
                    CHECK(clip.data && clip.samples > 0);
                    if (!deck.HasCaptions()) continue;
                    const auto previous = captions;
                    CHECK(deck.DrawCaption(card, step.language, captions.data()));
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
        {"catalog", Catalog}, {"catalog-navigation", CatalogNavigation},
        {"speech", Speech}, {"hop", Hop}, {"clock", ClockSetup},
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
