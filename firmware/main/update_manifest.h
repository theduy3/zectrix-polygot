#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace monica {

constexpr size_t kUpdateUrlCapacity = 192;
constexpr size_t kManifestCanonicalCapacity = 1536;

struct UpdateArtifact {
    bool present = false;
    std::array<char, kUpdateUrlCapacity> url{};
    uint32_t size = 0;
    std::array<uint8_t, 32> sha256{};
};

struct UpdateManifest {
    uint32_t version = 0;
    UpdateArtifact firmware;
    UpdateArtifact deck;
    UpdateArtifact screen;
    bool has_signature = false;
    std::array<uint8_t, 32> signature{};
};

bool ParseUpdateManifest(std::string_view json, UpdateManifest* manifest);
bool CanonicalizeUpdateManifest(const UpdateManifest& manifest, uint8_t* out, size_t capacity, size_t* size);
bool VerifyUpdateManifest(const UpdateManifest& manifest, const std::array<uint8_t, 32>& key);

}  // namespace monica
