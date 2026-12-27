#include "published_screen.h"

#include <cstring>

#include "sha256.h"

namespace monica {

bool WritePublishedScreenHeader(uint8_t* out, size_t capacity, uint32_t payload_size,
    const std::array<uint8_t, 32>& payload_sha256) {
    if (!out || capacity < kPublishedScreenHeaderBytes || !payload_size || payload_size > kPublishedScreenCapacity) return false;
    std::memset(out, 0, kPublishedScreenHeaderBytes);
    std::memcpy(out, kPublishedScreenMagic, 8);
    out[8] = payload_size & 0xff;
    out[9] = (payload_size >> 8) & 0xff;
    out[10] = (payload_size >> 16) & 0xff;
    out[11] = (payload_size >> 24) & 0xff;
    std::memcpy(out + 12, payload_sha256.data(), payload_sha256.size());
    return true;
}

bool ParsePublishedScreen(const uint8_t* data, size_t size, PublishedScreen* screen) {
    if (!data || !screen || size < kPublishedScreenHeaderBytes ||
        std::memcmp(data, kPublishedScreenMagic, 8) != 0) return false;
    const uint32_t payload_size = data[8] | uint32_t(data[9]) << 8 | uint32_t(data[10]) << 16 |
        uint32_t(data[11]) << 24;
    if (!payload_size || payload_size > kPublishedScreenCapacity ||
        payload_size > size - kPublishedScreenHeaderBytes) return false;
    Sha256 sha;
    sha.Update(data + kPublishedScreenHeaderBytes, payload_size);
    const auto digest = sha.Finish();
    if (std::memcmp(digest.data(), data + 12, digest.size()) != 0) return false;
    *screen = {data + kPublishedScreenHeaderBytes, payload_size};
    return true;
}

}  // namespace monica
