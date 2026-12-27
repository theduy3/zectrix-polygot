#include "packed_frame.h"

namespace monica {

bool UnpackFrame(const uint8_t* packed, size_t packed_size, uint8_t* out, size_t out_size) {
    if (!packed || !out) return false;
    size_t input = 0, output = 0;
    while (input < packed_size) {
        const uint8_t token = packed[input++];
        const size_t count = token < 128 ? token + 1 : token - 127;
        if (count > out_size - output) return false;
        if (token < 128) {
            if (count > packed_size - input) return false;
            for (size_t i = 0; i < count; ++i) out[output++] = packed[input++];
        } else {
            if (input >= packed_size) return false;
            const uint8_t value = packed[input++];
            for (size_t i = 0; i < count; ++i) out[output++] = value;
        }
    }
    return output == out_size;
}

}  // namespace monica
