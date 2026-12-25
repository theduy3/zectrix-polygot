#include "clock_setup.h"

#include "player.h"

namespace monica {
namespace {
int ParseNumber(std::string_view input) {
    int value = 0;
    for (char digit : input) {
        if (digit < '0' || digit > '9') return -1;
        value = value * 10 + digit - '0';
    }
    return value;
}
}  // namespace

std::optional<std::tm> ParseLocalTime(std::string_view input) {
    if (input.size() != 19 || input[4] != '-' || input[7] != '-' ||
        input[10] != ' ' || input[13] != ':' || input[16] != ':') return {};
    const int year = ParseNumber(input.substr(0, 4));
    const int month = ParseNumber(input.substr(5, 2));
    const int day = ParseNumber(input.substr(8, 2));
    const int hour = ParseNumber(input.substr(11, 2));
    const int minute = ParseNumber(input.substr(14, 2));
    const int second = ParseNumber(input.substr(17, 2));
    const auto date = Date::FromYmd(year, month, day);
    if (!date.valid() || hour < 0 || hour > 23 || minute < 0 || minute > 59 ||
        second < 0 || second > 59) return {};
    std::tm time{};
    time.tm_year = year - 1900;
    time.tm_mon = month - 1;
    time.tm_mday = day;
    time.tm_hour = hour;
    time.tm_min = minute;
    time.tm_sec = second;
    time.tm_wday = (date.weekday() + 1) % 7;
    time.tm_isdst = -1;
    return time;
}

}  // namespace monica
