#include "status_overlay.h"

#include <algorithm>
#include <array>

#include "deck.h"

namespace monica {
namespace {
constexpr int kWifiX = 8, kWifiY = 2;
constexpr int kBatteryX = 300, kBatteryY = 4;
constexpr int kBatteryWidth = 22, kBatteryHeight = 12;
constexpr int kTextX = 330, kTextY = 2;
constexpr int kScale = 2;

constexpr std::array<const char*, 16> kWifi{{
    "..................",
    "..................",
    "..................",
    "..................",
    "......######......",
    "....##......##....",
    "..##..........##..",
    ".##...######...##.",
    "##...##....##...##",
    "#..##........##..#",
    "...#...####...#...",
    "..#...#....#...#..",
    "..#..#......#..#..",
    ".....#..##..#.....",
    ".......####.......",
    "........##........",
}};

constexpr std::array<uint8_t, 7> kDigits[] = {
    {0x0e, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0e},
    {0x04, 0x0c, 0x04, 0x04, 0x04, 0x04, 0x0e},
    {0x0e, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1f},
    {0x1e, 0x01, 0x01, 0x0e, 0x01, 0x01, 0x1e},
    {0x02, 0x06, 0x0a, 0x12, 0x1f, 0x02, 0x02},
    {0x1f, 0x10, 0x1e, 0x01, 0x01, 0x11, 0x0e},
    {0x06, 0x08, 0x10, 0x1e, 0x11, 0x11, 0x0e},
    {0x1f, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08},
    {0x0e, 0x11, 0x11, 0x0e, 0x11, 0x11, 0x0e},
    {0x0e, 0x11, 0x11, 0x0f, 0x01, 0x02, 0x0c},
};
constexpr std::array<uint8_t, 7> kPercent{0x19, 0x1a, 0x02, 0x04, 0x08, 0x0b, 0x13};
constexpr std::array<uint8_t, 7> kUnknown{0x0e, 0x11, 0x01, 0x02, 0x04, 0x00, 0x04};

void Ink(uint8_t* frame, int x, int y) {
    if (x < 0 || x >= kWidth || y < 0 || y >= kHeight) return;
    frame[y * kStride + x / 8] &= static_cast<uint8_t>(~(0x80 >> (x % 8)));
}

void Rectangle(uint8_t* frame, int x, int y, int width, int height) {
    for (int row = 0; row < height; ++row) {
        for (int column = 0; column < width; ++column) Ink(frame, x + column, y + row);
    }
}

void Outline(uint8_t* frame, int x, int y, int width, int height) {
    Rectangle(frame, x, y, width, 1);
    Rectangle(frame, x, y + height - 1, width, 1);
    Rectangle(frame, x, y, 1, height);
    Rectangle(frame, x + width - 1, y, 1, height);
}

const std::array<uint8_t, 7>& Glyph(char digit) {
    if (digit >= '0' && digit <= '9') return kDigits[digit - '0'];
    if (digit == '%') return kPercent;
    return kUnknown;
}

void Character(uint8_t* frame, int x, int y, char character) {
    const auto& glyph = Glyph(character);
    for (int row = 0; row < 7; ++row) {
        for (int column = 0; column < 5; ++column) {
            if (!(glyph[row] & (0x10 >> column))) continue;
            Rectangle(frame, x + column * kScale, y + row * kScale, kScale, kScale);
        }
    }
}

void Text(uint8_t* frame, int x, int y, const char* text) {
    for (; *text; ++text) {
        Character(frame, x, y, *text);
        x += 6 * kScale;
    }
}

void DrawWifi(uint8_t* frame) {
    for (int row = 0; row < static_cast<int>(kWifi.size()); ++row) {
        for (int column = 0; kWifi[row][column]; ++column) {
            if (kWifi[row][column] == '#') Ink(frame, kWifiX + column, kWifiY + row);
        }
    }
}

void DrawBattery(uint8_t* frame, const SleepStatus& status) {
    Outline(frame, kBatteryX, kBatteryY, kBatteryWidth, kBatteryHeight);
    Rectangle(frame, kBatteryX + kBatteryWidth, kBatteryY + 4, 2, 4);
    if (status.battery_valid) {
        const int fill = std::clamp((kBatteryWidth - 4) * status.battery_percent / 100, 0, kBatteryWidth - 4);
        Rectangle(frame, kBatteryX + 2, kBatteryY + 2, fill, kBatteryHeight - 4);
        char text[5];
        const int percent = std::clamp<int>(status.battery_percent, 0, 100);
        if (percent == 100) {
            text[0] = '1'; text[1] = '0'; text[2] = '0'; text[3] = '%'; text[4] = 0;
        } else if (percent >= 10) {
            text[0] = static_cast<char>('0' + percent / 10); text[1] = static_cast<char>('0' + percent % 10);
            text[2] = '%'; text[3] = 0;
        } else {
            text[0] = static_cast<char>('0' + percent); text[1] = '%'; text[2] = 0;
        }
        Text(frame, kTextX, kTextY, text);
    } else {
        Text(frame, kTextX, kTextY, "?");
    }
}
}  // namespace

void DrawSleepStatus(uint8_t* frame, const SleepStatus& status) {
    if (!frame) return;
    if (status.wifi_connected) DrawWifi(frame);
    DrawBattery(frame, status);
}

}  // namespace monica
