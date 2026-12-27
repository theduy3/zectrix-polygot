#pragma once

#include <array>
#include <cstdint>
#include <string_view>

namespace monica {

struct HttpUrl {
    std::array<char, 96> host{};
    std::array<char, 128> target{};
    uint16_t port = 80;
};

bool ParseHttpUrl(std::string_view url, HttpUrl* out);

}  // namespace monica
