#pragma once

#include <cstdint>

namespace monica {

struct SleepStatus {
    bool wifi_connected = false;
    bool battery_valid = false;
    uint8_t battery_percent = 0;
};

void DrawSleepStatus(uint8_t* frame, const SleepStatus& status);

}  // namespace monica
