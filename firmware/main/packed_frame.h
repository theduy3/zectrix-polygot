#pragma once

#include <cstddef>
#include <cstdint>

namespace monica {

bool UnpackFrame(const uint8_t* packed, size_t packed_size, uint8_t* out, size_t out_size);

}  // namespace monica
