#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace monica {

constexpr size_t kPublishedScreenHeaderBytes = 44;
constexpr size_t kPublishedScreenCapacity = 16 * 1024;
constexpr char kPublishedScreenMagic[] = "MONSCRN1";

struct PublishedScreen {
    const uint8_t* data = nullptr;
    size_t size = 0;
};

bool WritePublishedScreenHeader(uint8_t* out, size_t capacity, uint32_t payload_size,
    const std::array<uint8_t, 32>& payload_sha256);
bool ParsePublishedScreen(const uint8_t* data, size_t size, PublishedScreen* screen);

}  // namespace monica
