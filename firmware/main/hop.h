#pragma once

#include <cstdint>

namespace monica {

struct HopArea {
    int x, y, width, height;
};

HopArea MakeHop(const uint8_t* frame, uint8_t* raised, uint8_t* rest);

}  // namespace monica
