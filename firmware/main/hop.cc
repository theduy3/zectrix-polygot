#include "hop.h"

#include <algorithm>
#include <cstring>

#include "deck.h"

namespace monica {

HopArea MakeHop(const uint8_t* frame, uint8_t* raised, uint8_t* rest) {
    constexpr int kRise = 12;
    int left = kStride, right = -1, top = kHeight, bottom = -1;
    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kStride; ++x) {
            if (frame[y * kStride + x] == 0xff) continue;
            left = std::min(left, x);
            right = std::max(right, x);
            top = std::min(top, y);
            bottom = y;
        }
    }
    if (right < 0 || top < kRise) return {};
    const int stride = right - left + 1;
    const int first_y = top - kRise;
    for (int y = first_y; y <= bottom; ++y) {
        const int row = (y - first_y) * stride;
        std::memcpy(rest + row, frame + y * kStride + left, stride);
        if (y + kRise <= bottom) {
            std::memcpy(raised + row, frame + (y + kRise) * kStride + left, stride);
        } else {
            std::memset(raised + row, 0xff, stride);
        }
    }
    return {left * 8, first_y, stride * 8, bottom - first_y + 1};
}

}  // namespace monica
