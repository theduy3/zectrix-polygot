#include "update_http_url.h"

#include <algorithm>

namespace monica {
namespace {
bool BadCharacter(char byte) {
    return static_cast<unsigned char>(byte) <= 0x20 || byte == 0x7f || byte == '#' || byte == '@';
}

bool CopyText(std::string_view text, char* out, size_t capacity) {
    if (text.empty() || text.size() >= capacity) return false;
    std::copy(text.begin(), text.end(), out);
    out[text.size()] = 0;
    return true;
}
}  // namespace

bool ParseHttpUrl(std::string_view url, HttpUrl* out) {
    constexpr std::string_view scheme = "http://";
    if (!out || url.substr(0, scheme.size()) != scheme) return false;
    if (std::any_of(url.begin(), url.end(), BadCharacter)) return false;
    url.remove_prefix(scheme.size());
    const size_t slash = url.find('/');
    const std::string_view authority = url.substr(0, slash);
    const std::string_view target = slash == std::string_view::npos ? std::string_view("/") : url.substr(slash);
    if (authority.empty() || authority.front() == ':' || authority.back() == ':') return false;

    std::string_view host = authority;
    uint32_t port = 0;
    const size_t colon = authority.find(':');
    if (colon != std::string_view::npos) {
        if (authority.find(':', colon + 1) != std::string_view::npos) return false;
        host = authority.substr(0, colon);
        const std::string_view digits = authority.substr(colon + 1);
        if (digits.empty()) return false;
        for (char digit : digits) {
            if (digit < '0' || digit > '9') return false;
            port = port * 10 + (digit - '0');
            if (port > 65535) return false;
        }
    }

    if (colon == std::string_view::npos) port = 80;
    if (!port) return false;
    HttpUrl parsed{};
    if (!CopyText(host, parsed.host.data(), parsed.host.size()) ||
        !CopyText(target, parsed.target.data(), parsed.target.size())) return false;
    parsed.port = static_cast<uint16_t>(port);
    *out = parsed;
    return true;
}

}  // namespace monica
