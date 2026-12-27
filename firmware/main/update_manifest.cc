#include "update_manifest.h"

#include <cstdio>
#include <cstring>

#include "sha256.h"

namespace monica {
namespace {
size_t SkipSpace(std::string_view json, size_t at) {
    while (at < json.size() && (json[at] == ' ' || json[at] == '\t' || json[at] == '\r' || json[at] == '\n')) ++at;
    return at;
}

bool KeyAt(std::string_view json, size_t at, std::string_view key, size_t* value) {
    if (at + key.size() + 2 > json.size() || json[at] != '"') return false;
    if (json.substr(at + 1, key.size()) != key || json[at + 1 + key.size()] != '"') return false;
    const size_t colon = SkipSpace(json, at + key.size() + 2);
    if (colon >= json.size() || json[colon] != ':') return false;
    *value = SkipSpace(json, colon + 1);
    return true;
}

bool FindValue(std::string_view json, std::string_view key, size_t* value) {
    for (size_t at = 0; at < json.size(); ++at) {
        if (json[at] == '"' && KeyAt(json, at, key, value)) return true;
    }
    return false;
}

bool ParseString(std::string_view json, size_t at, char* out, size_t capacity) {
    if (at >= json.size() || json[at] != '"' || !capacity) return false;
    size_t used = 0;
    for (++at; at < json.size(); ++at) {
        const char byte = json[at];
        if (byte == '"') {
            if (!used) return false;
            out[used] = 0;
            return true;
        }
        if (static_cast<unsigned char>(byte) < 0x20) return false;
        char decoded = byte;
        if (byte == '\\') {
            if (++at >= json.size()) return false;
            switch (json[at]) {
                case '"': case '\\': case '/': decoded = json[at]; break;
                case 'b': decoded = '\b'; break;
                case 'f': decoded = '\f'; break;
                case 'n': decoded = '\n'; break;
                case 'r': decoded = '\r'; break;
                case 't': decoded = '\t'; break;
                default: return false;
            }
        }
        if (used + 1 >= capacity) return false;
        out[used++] = decoded;
    }
    return false;
}

bool ParseSize(std::string_view json, size_t at, uint32_t* number) {
    if (at >= json.size() || json[at] < '0' || json[at] > '9') return false;
    uint64_t value = 0;
    while (at < json.size() && json[at] >= '0' && json[at] <= '9') {
        value = value * 10 + (json[at++] - '0');
        if (value > UINT32_MAX) return false;
    }
    *number = static_cast<uint32_t>(value);
    return true;
}

bool ParseDigest(std::string_view json, size_t at, std::array<uint8_t, 32>* digest) {
    char hex[65]{};
    return ParseString(json, at, hex, sizeof(hex)) && ParseSha256Hex(hex, digest);
}

bool ValidUrl(const char* url) {
    return std::strncmp(url, "http://", 7) == 0;
}

bool ParseArtifact(std::string_view json, std::string_view prefix, UpdateArtifact* artifact) {
    char key[32]{};
    if (prefix.size() + 4 >= sizeof(key)) return false;
    std::memcpy(key, prefix.data(), prefix.size());
    std::strcpy(key + prefix.size(), "_url");
    size_t at = 0;
    if (!FindValue(json, key, &at)) return true;
    if (!ParseString(json, at, artifact->url.data(), artifact->url.size()) || !ValidUrl(artifact->url.data())) return false;

    std::strcpy(key + prefix.size(), "_size");
    if (!FindValue(json, key, &at) || !ParseSize(json, at, &artifact->size) || !artifact->size) return false;
    std::strcpy(key + prefix.size(), "_sha256");
    if (!FindValue(json, key, &at) || !ParseDigest(json, at, &artifact->sha256)) return false;
    artifact->present = true;
    return true;
}

class CanonicalWriter {
public:
    CanonicalWriter(uint8_t* out, size_t capacity) : out_(out), capacity_(capacity) {}

    bool Append(std::string_view text) {
        if (size_ + text.size() > capacity_) return false;
        std::memcpy(out_ + size_, text.data(), text.size());
        size_ += text.size();
        return true;
    }

    bool AppendNumber(uint32_t number) {
        char decimal[11];
        const int size = std::snprintf(decimal, sizeof(decimal), "%lu", static_cast<unsigned long>(number));
        return size > 0 && Append(std::string_view(decimal, size));
    }

    bool AppendDigest(const std::array<uint8_t, 32>& digest) {
        char hex[64];
        WriteSha256Hex(digest, hex);
        return Append(std::string_view(hex, sizeof(hex)));
    }

    size_t size() const { return size_; }

private:
    uint8_t* out_;
    size_t capacity_;
    size_t size_ = 0;
};

bool CanonicalArtifact(CanonicalWriter* writer, std::string_view prefix, const UpdateArtifact& artifact) {
    if (!artifact.present) return true;
    return writer->Append(prefix) && writer->Append(".url=") && writer->Append(artifact.url.data()) &&
        writer->Append("\n") && writer->Append(prefix) && writer->Append(".size=") &&
        writer->AppendNumber(artifact.size) && writer->Append("\n") && writer->Append(prefix) &&
        writer->Append(".sha256=") && writer->AppendDigest(artifact.sha256) && writer->Append("\n");
}
}  // namespace

bool ParseUpdateManifest(std::string_view json, UpdateManifest* manifest) {
    if (!manifest || json.empty() || json.size() > 4096) return false;
    *manifest = {};
    size_t version = 0;
    if (!FindValue(json, "version", &version) || !ParseSize(json, version, &manifest->version)) return false;
    size_t signature = 0;
    if (FindValue(json, "signature", &signature) && !ParseDigest(json, signature, &manifest->signature)) return false;
    manifest->has_signature = FindValue(json, "signature", &signature);
    if (!ParseArtifact(json, "firmware", &manifest->firmware) ||
        !ParseArtifact(json, "deck", &manifest->deck) ||
        !ParseArtifact(json, "screen", &manifest->screen)) return false;
    return manifest->firmware.present || manifest->deck.present || manifest->screen.present;
}

bool CanonicalizeUpdateManifest(const UpdateManifest& manifest, uint8_t* out, size_t capacity, size_t* size) {
    if (!out || !size) return false;
    CanonicalWriter writer(out, capacity);
    if (!writer.Append("monica-update-v1\nversion=") || !writer.AppendNumber(manifest.version) ||
        !writer.Append("\n") || !CanonicalArtifact(&writer, "firmware", manifest.firmware) ||
        !CanonicalArtifact(&writer, "deck", manifest.deck) ||
        !CanonicalArtifact(&writer, "screen", manifest.screen)) return false;
    *size = writer.size();
    return true;
}

bool VerifyUpdateManifest(const UpdateManifest& manifest, const std::array<uint8_t, 32>& key) {
    if (!manifest.has_signature) return false;
    std::array<uint8_t, kManifestCanonicalCapacity> canonical{};
    size_t size = 0;
    if (!CanonicalizeUpdateManifest(manifest, canonical.data(), canonical.size(), &size)) return false;
    HmacSha256 hmac(key.data(), key.size());
    hmac.Update(canonical.data(), size);
    const auto digest = hmac.Finish();
    uint8_t different = 0;
    for (size_t i = 0; i < digest.size(); ++i) different |= digest[i] ^ manifest.signature[i];
    return different == 0;
}

}  // namespace monica
