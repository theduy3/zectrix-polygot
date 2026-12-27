#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace monica {

class Sha256 {
public:
    Sha256();
    void Update(const void* data, size_t size);
    std::array<uint8_t, 32> Finish();

private:
    void Block(const uint8_t* bytes);

    std::array<uint32_t, 8> state_{};
    std::array<uint8_t, 64> pending_{};
    size_t pending_size_ = 0;
    uint64_t total_size_ = 0;
    bool finished_ = false;
};

class HmacSha256 {
public:
    HmacSha256(const void* key, size_t key_size);
    void Update(const void* data, size_t size) { inner_.Update(data, size); }
    std::array<uint8_t, 32> Finish();

private:
    Sha256 inner_;
    std::array<uint8_t, 64> outer_pad_{};
};

bool ParseSha256Hex(std::string_view text, std::array<uint8_t, 32>* digest);
void WriteSha256Hex(const std::array<uint8_t, 32>& digest, char* out);

}  // namespace monica
