#include "sha256.h"

#include <algorithm>
#include <cstring>

namespace monica {
namespace {
constexpr uint32_t kRound[] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
};

uint32_t Rotate(uint32_t value, unsigned bits) {
    return value >> bits | value << (32 - bits);
}

uint32_t Load32(const uint8_t* bytes) {
    return static_cast<uint32_t>(bytes[0]) << 24 | static_cast<uint32_t>(bytes[1]) << 16 |
        static_cast<uint32_t>(bytes[2]) << 8 | bytes[3];
}

int HexDigit(char digit) {
    if (digit >= '0' && digit <= '9') return digit - '0';
    if (digit >= 'a' && digit <= 'f') return digit - 'a' + 10;
    if (digit >= 'A' && digit <= 'F') return digit - 'A' + 10;
    return -1;
}
}  // namespace

Sha256::Sha256() {
    state_ = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
        0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
}

void Sha256::Block(const uint8_t* bytes) {
    uint32_t words[64];
    for (unsigned i = 0; i < 16; ++i) words[i] = Load32(bytes + i * 4);
    for (unsigned i = 16; i < 64; ++i) {
        const uint32_t a = words[i - 15], b = words[i - 2];
        words[i] = words[i - 16] + words[i - 7] +
            (Rotate(a, 7) ^ Rotate(a, 18) ^ (a >> 3)) +
            (Rotate(b, 17) ^ Rotate(b, 19) ^ (b >> 10));
    }

    uint32_t v[8];
    std::copy(state_.begin(), state_.end(), v);
    for (unsigned i = 0; i < 64; ++i) {
        const uint32_t big1 = Rotate(v[4], 6) ^ Rotate(v[4], 11) ^ Rotate(v[4], 25);
        const uint32_t choose = (v[4] & v[5]) ^ (~v[4] & v[6]);
        const uint32_t first = v[7] + big1 + choose + kRound[i] + words[i];
        const uint32_t big0 = Rotate(v[0], 2) ^ Rotate(v[0], 13) ^ Rotate(v[0], 22);
        const uint32_t majority = (v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]);
        const uint32_t second = big0 + majority;
        v[7] = v[6]; v[6] = v[5]; v[5] = v[4]; v[4] = v[3] + first;
        v[3] = v[2]; v[2] = v[1]; v[1] = v[0]; v[0] = first + second;
    }
    for (unsigned i = 0; i < 8; ++i) state_[i] += v[i];
}

void Sha256::Update(const void* data, size_t size) {
    if (finished_ || !size) return;
    const auto* bytes = static_cast<const uint8_t*>(data);
    total_size_ += size;
    if (pending_size_) {
        const size_t needed = pending_.size() - pending_size_;
        const size_t taken = std::min(size, needed);
        std::memcpy(pending_.data() + pending_size_, bytes, taken);
        pending_size_ += taken;
        bytes += taken;
        size -= taken;
        if (pending_size_ == pending_.size()) {
            Block(pending_.data());
            pending_size_ = 0;
        }
    }
    while (size >= pending_.size()) {
        Block(bytes);
        bytes += pending_.size();
        size -= pending_.size();
    }
    if (size) {
        std::memcpy(pending_.data(), bytes, size);
        pending_size_ = size;
    }
}

std::array<uint8_t, 32> Sha256::Finish() {
    if (!finished_) {
        const uint64_t bits = total_size_ * 8;
        const uint8_t one = 0x80;
        Update(&one, 1);
        const uint8_t zero = 0;
        while (pending_size_ != 56) Update(&zero, 1);
        uint8_t length[8];
        for (unsigned i = 0; i < 8; ++i) length[i] = bits >> ((7 - i) * 8);
        Update(length, sizeof(length));
        finished_ = true;
    }
    std::array<uint8_t, 32> digest{};
    for (unsigned i = 0; i < 8; ++i) {
        for (unsigned j = 0; j < 4; ++j) digest[i * 4 + j] = state_[i] >> ((3 - j) * 8);
    }
    return digest;
}

HmacSha256::HmacSha256(const void* key, size_t key_size) {
    std::array<uint8_t, 64> block{};
    if (key_size > block.size()) {
        Sha256 hashed;
        hashed.Update(key, key_size);
        const auto digest = hashed.Finish();
        std::copy(digest.begin(), digest.end(), block.begin());
    } else {
        std::memcpy(block.data(), key, key_size);
    }
    std::array<uint8_t, 64> inner_pad{};
    for (size_t i = 0; i < block.size(); ++i) {
        inner_pad[i] = block[i] ^ 0x36;
        outer_pad_[i] = block[i] ^ 0x5c;
    }
    inner_.Update(inner_pad.data(), inner_pad.size());
}

std::array<uint8_t, 32> HmacSha256::Finish() {
    const auto inner = inner_.Finish();
    Sha256 outer;
    outer.Update(outer_pad_.data(), outer_pad_.size());
    outer.Update(inner.data(), inner.size());
    return outer.Finish();
}

bool ParseSha256Hex(std::string_view text, std::array<uint8_t, 32>* digest) {
    if (!digest || text.size() != digest->size() * 2) return false;
    for (size_t i = 0; i < digest->size(); ++i) {
        const int high = HexDigit(text[i * 2]), low = HexDigit(text[i * 2 + 1]);
        if (high < 0 || low < 0) return false;
        (*digest)[i] = static_cast<uint8_t>(high << 4 | low);
    }
    return true;
}

void WriteSha256Hex(const std::array<uint8_t, 32>& digest, char* out) {
    constexpr char digits[] = "0123456789abcdef";
    for (size_t i = 0; i < digest.size(); ++i) {
        out[i * 2] = digits[digest[i] >> 4];
        out[i * 2 + 1] = digits[digest[i] & 15];
    }
}

}  // namespace monica
