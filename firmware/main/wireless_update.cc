#include "wireless_update.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <strings.h>
#include <sys/select.h>
#include <unistd.h>

#include "esp_event.h"
#include "esp_image_format.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_wifi.h"
#include "lwip/netdb.h"
#include "lwip/sockets.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "published_screen.h"
#include "sha256.h"
#include "update_http_url.h"
#include "update_manifest.h"

namespace monica::wireless_update {
namespace {
constexpr char kTag[] = "monica_update";
constexpr char kNamespace[] = "monica";
constexpr size_t kManifestCapacity = 1536;
constexpr size_t kDownloadChunk = 2048;
constexpr EventBits_t kConnectedBit = 1 << 0;
constexpr EventBits_t kFailedBit = 1 << 1;
constexpr int kConnectRetries = 3;
constexpr TickType_t kConnectTimeout = pdMS_TO_TICKS(25000);
constexpr auto kDeckSubtype = static_cast<esp_partition_subtype_t>(0x40);
constexpr auto kUpdateSubtype = static_cast<esp_partition_subtype_t>(0x41);

struct Config {
    std::array<char, 33> ssid{};
    std::array<char, 65> password{};
    std::array<char, kUpdateUrlCapacity> url{};
    std::array<uint8_t, 32> key{};
    uint32_t installed_version = 0;
};

struct Network {
    EventGroupHandle_t events = nullptr;
    int retries = 0;
    bool initialized = false;
};

Network network;

bool StoreString(const char* key, const char* value) {
    nvs_handle_t handle;
    if (nvs_open(kNamespace, NVS_READWRITE, &handle) != ESP_OK) return false;
    esp_err_t result = nvs_set_str(handle, key, value);
    if (result == ESP_OK) result = nvs_commit(handle);
    nvs_close(handle);
    return result == ESP_OK;
}

bool ReadString(nvs_handle_t handle, const char* key, char* out, size_t capacity, bool required = true) {
    size_t size = capacity;
    const esp_err_t result = nvs_get_str(handle, key, out, &size);
    if (!required && result == ESP_ERR_NVS_NOT_FOUND) {
        out[0] = 0;
        return true;
    }
    return result == ESP_OK && size <= capacity && std::strlen(out) + 1 == size;
}

bool StoreU32(const char* key, uint32_t value) {
    nvs_handle_t handle;
    if (nvs_open(kNamespace, NVS_READWRITE, &handle) != ESP_OK) return false;
    esp_err_t result = nvs_set_u32(handle, key, value);
    if (result == ESP_OK) result = nvs_commit(handle);
    nvs_close(handle);
    return result == ESP_OK;
}

bool LoadConfig(Config* config) {
    *config = {};
    nvs_handle_t handle;
    if (nvs_open(kNamespace, NVS_READONLY, &handle) != ESP_OK) return false;
    bool ready = ReadString(handle, "wifi_ssid", config->ssid.data(), config->ssid.size()) &&
        ReadString(handle, "wifi_pass", config->password.data(), config->password.size(), false) &&
        ReadString(handle, "update_url", config->url.data(), config->url.size());
    std::array<char, 65> key_hex{};
    ready = ready && ReadString(handle, "update_key", key_hex.data(), key_hex.size()) &&
        ParseSha256Hex(key_hex.data(), &config->key);
    uint32_t version = 0;
    if (nvs_get_u32(handle, "update_ver", &version) == ESP_OK) config->installed_version = version;
    nvs_close(handle);
    return ready && config->ssid[0] && config->url[0];
}

bool ValidText(std::string_view text, size_t capacity) {
    return !text.empty() && text.size() < capacity &&
        std::none_of(text.begin(), text.end(), [](char byte) { return byte == '\r' || byte == '\n'; });
}

template <size_t capacity>
bool StoreCommand(const char* key, std::string_view value, std::array<char, capacity>*,
    const char* label, bool secret = false) {
    if (!ValidText(value, capacity)) {
        ESP_LOGW(kTag, "%s must be 1-%u characters", label, static_cast<unsigned>(capacity - 1));
        return true;
    }
    std::array<char, capacity> copy{};
    std::copy(value.begin(), value.end(), copy.begin());
    if (!StoreString(key, copy.data())) ESP_LOGE(kTag, "Could not store %s", label);
    else if (secret) ESP_LOGI(kTag, "%s stored (%u characters)", label, static_cast<unsigned>(value.size()));
    else ESP_LOGI(kTag, "%s stored: %s", label, copy.data());
    return true;
}

void PrintHelp() {
    ESP_LOGW(kTag, "Update commands:");
    ESP_LOGW(kTag, "  wifi-ssid NETWORK_NAME");
    ESP_LOGW(kTag, "  wifi-password NETWORK_PASSWORD");
    ESP_LOGW(kTag, "  update-url http://SERVER/manifest.json");
    ESP_LOGW(kTag, "  update-key 64_HEX_CHARACTERS");
    ESP_LOGW(kTag, "  show-update-config");
    ESP_LOGW(kTag, "  clear-update-config");
}

void WiFiEvent(void*, esp_event_base_t base, int32_t id, void* data) {
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        network.retries = 0;
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        if (++network.retries <= kConnectRetries) {
            ESP_LOGW(kTag, "Wi-Fi disconnected; retry %d/%d", network.retries, kConnectRetries);
            esp_wifi_connect();
        } else {
            xEventGroupSetBits(network.events, kFailedBit);
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const auto* got = static_cast<ip_event_got_ip_t*>(data);
        ESP_LOGI(kTag, "Wi-Fi connected, IP " IPSTR, IP2STR(&got->ip_info.ip));
        xEventGroupSetBits(network.events, kConnectedBit);
    }
}

esp_err_t EnsureNetwork() {
    if (network.initialized) return ESP_OK;
    network.events = xEventGroupCreate();
    if (!network.events) return ESP_ERR_NO_MEM;
    esp_err_t result = esp_netif_init();
    if (result != ESP_OK) return result;
    result = esp_event_loop_create_default();
    if (result != ESP_OK && result != ESP_ERR_INVALID_STATE) return result;
    if (!esp_netif_create_default_wifi_sta()) return ESP_FAIL;
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    result = esp_wifi_init(&init);
    if (result != ESP_OK) return result;
    result = esp_wifi_set_storage(WIFI_STORAGE_RAM);
    if (result != ESP_OK) return result;
    result = esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, WiFiEvent, nullptr, nullptr);
    if (result != ESP_OK) return result;
    result = esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, WiFiEvent, nullptr, nullptr);
    if (result != ESP_OK) return result;
    network.initialized = true;
    return ESP_OK;
}

esp_err_t ConnectWiFi(const Config& config, TickType_t timeout) {
    esp_err_t result = EnsureNetwork();
    if (result != ESP_OK) return result;
    wifi_config_t wifi{};
    std::memcpy(wifi.sta.ssid, config.ssid.data(), std::strlen(config.ssid.data()));
    std::memcpy(wifi.sta.password, config.password.data(), std::strlen(config.password.data()));
    wifi.sta.threshold.authmode = config.password[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    wifi.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
    xEventGroupClearBits(network.events, kConnectedBit | kFailedBit);
    network.retries = 0;
    result = esp_wifi_set_mode(WIFI_MODE_STA);
    if (result == ESP_OK) result = esp_wifi_set_config(WIFI_IF_STA, &wifi);
    if (result == ESP_OK) result = esp_wifi_start();
    if (result != ESP_OK) return result;
    esp_wifi_set_ps(WIFI_PS_NONE);
    const EventBits_t bits = xEventGroupWaitBits(network.events, kConnectedBit | kFailedBit,
        pdTRUE, pdFALSE, timeout);
    return bits & kConnectedBit ? ESP_OK : ESP_FAIL;
}

void DisconnectWiFi() {
    esp_wifi_disconnect();
    esp_wifi_stop();
}

class HttpBody {
public:
    ~HttpBody() {
        if (socket_ >= 0) close(socket_);
    }

    esp_err_t Open(const char* url) {
        HttpUrl address;
        if (!ParseHttpUrl(url, &address)) {
            ESP_LOGE(kTag, "Only plain http:// host/path update URLs are supported: %s", url);
            return ESP_ERR_INVALID_ARG;
        }
        char service[6]{};
        std::snprintf(service, sizeof(service), "%u", address.port);
        addrinfo hints{};
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_STREAM;
        addrinfo* resolved = nullptr;
        if (getaddrinfo(address.host.data(), service, &hints, &resolved) != 0 || !resolved) {
            ESP_LOGE(kTag, "Could not resolve %s", address.host.data());
            return ESP_FAIL;
        }
        socket_ = socket(resolved->ai_family, resolved->ai_socktype, 0);
        esp_err_t result = socket_ < 0 ? ESP_FAIL : Connect(resolved);
        freeaddrinfo(resolved);
        if (result != ESP_OK) return result;

        timeval timeout{15, 0};
        setsockopt(socket_, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        setsockopt(socket_, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
        std::array<char, 384> request{};
        const int length = std::snprintf(request.data(), request.size(),
            "GET %s HTTP/1.0\r\nHost: %s:%u\r\nUser-Agent: monica-note4/1\r\nConnection: close\r\n\r\n",
            address.target.data(), address.host.data(), address.port);
        if (length <= 0 || length >= static_cast<int>(request.size())) return ESP_ERR_INVALID_SIZE;
        size_t sent = 0;
        while (sent < static_cast<size_t>(length)) {
            const int count = send(socket_, request.data() + sent, length - sent, 0);
            if (count <= 0) return ESP_FAIL;
            sent += count;
        }
        return ReadHeaders(url);
    }

    int Read(uint8_t* out, size_t size) {
        return recv(socket_, out, static_cast<int>(size), 0);
    }

    int64_t content_length() const { return content_length_; }

private:
    esp_err_t Connect(const addrinfo* address) {
        const int flags = fcntl(socket_, F_GETFL, 0);
        if (flags < 0 || fcntl(socket_, F_SETFL, flags | O_NONBLOCK) != 0) return ESP_FAIL;
        int result = connect(socket_, address->ai_addr, address->ai_addrlen);
        if (result != 0 && errno == EINPROGRESS) {
            fd_set writing;
            FD_ZERO(&writing);
            FD_SET(socket_, &writing);
            timeval timeout{15, 0};
            result = select(socket_ + 1, nullptr, &writing, nullptr, &timeout);
            int error = 0;
            socklen_t error_size = sizeof(error);
            if (result == 1 && getsockopt(socket_, SOL_SOCKET, SO_ERROR, &error, &error_size) == 0) {
                result = error ? -1 : 0;
            } else {
                result = -1;
            }
        }
        fcntl(socket_, F_SETFL, flags);
        if (result != 0) {
            ESP_LOGE(kTag, "TCP connect failed, errno %d", errno);
            return ESP_FAIL;
        }
        return ESP_OK;
    }

    esp_err_t ReadHeaders(const char* url) {
        static std::array<char, 1025> headers{};
        size_t size = 0;
        for (;;) {
            if (size + 1 >= headers.size()) return ESP_ERR_INVALID_SIZE;
            const int count = recv(socket_, headers.data() + size, 1, 0);
            if (count <= 0) return ESP_FAIL;
            size += count;
            headers[size] = 0;
            if (size >= 4 && std::memcmp(headers.data() + size - 4, "\r\n\r\n", 4) == 0) break;
        }
        const char* status = std::strchr(headers.data(), ' ');
        if (!status || std::atoi(status + 1) != 200) {
            ESP_LOGE(kTag, "%s did not return HTTP 200", url);
            return ESP_FAIL;
        }
        for (const char* line = headers.data(); *line; ++line) {
            if ((line == headers.data() || line[-1] == '\n') &&
                strncasecmp(line, "content-length:", 15) == 0) {
                content_length_ = std::strtoll(line + 15, nullptr, 10);
            }
            if ((line == headers.data() || line[-1] == '\n') &&
                strncasecmp(line, "transfer-encoding:", 18) == 0) {
                ESP_LOGE(kTag, "Chunked update responses are not supported");
                return ESP_ERR_INVALID_RESPONSE;
            }
        }
        return ESP_OK;
    }

    int socket_ = -1;
    int64_t content_length_ = -1;
};

using Sink = esp_err_t (*)(void* context, const uint8_t* bytes, size_t size);

esp_err_t DownloadExact(const char* url, uint32_t expected, const std::array<uint8_t, 32>& expected_sha256,
    Sink sink, void* context, const char* label) {
    HttpBody body;
    esp_err_t result = body.Open(url);
    if (result != ESP_OK) return result;
    if (body.content_length() != expected) {
        ESP_LOGE(kTag, "%s length %lld, expected %u", label, static_cast<long long>(body.content_length()), expected);
        return ESP_ERR_INVALID_SIZE;
    }
    Sha256 sha;
    static std::array<uint8_t, kDownloadChunk> chunk{};
    uint32_t total = 0, reported = 0;
    while (total < expected) {
        const size_t wanted = std::min<size_t>(chunk.size(), expected - total);
        const int count = body.Read(chunk.data(), wanted);
        if (count <= 0) {
            ESP_LOGE(kTag, "%s download stopped at %u/%u", label, total, expected);
            return ESP_FAIL;
        }
        sha.Update(chunk.data(), count);
        result = sink(context, chunk.data(), count);
        if (result != ESP_OK) return result;
        total += count;
        if (total - reported >= 512 * 1024) {
            reported = total;
            ESP_LOGI(kTag, "%s: %u/%u bytes", label, total, expected);
        }
    }
    if (total != expected) return ESP_ERR_INVALID_SIZE;
    const auto digest = sha.Finish();
    char hex[65]{};
    WriteSha256Hex(digest, hex);
    ESP_LOGI(kTag, "%s sha256 %s", label, hex);
    if (digest != expected_sha256) {
        ESP_LOGE(kTag, "%s checksum does not match the signed manifest", label);
        return ESP_ERR_INVALID_RESPONSE;
    }
    return ESP_OK;
}

esp_err_t DownloadManifest(const char* url, std::array<char, kManifestCapacity>* out) {
    HttpBody body;
    esp_err_t result = body.Open(url);
    if (result != ESP_OK) return result;
    size_t total = 0;
    for (;;) {
        if (total + 1 >= out->size()) return ESP_ERR_INVALID_SIZE;
        const int count = body.Read(reinterpret_cast<uint8_t*>(out->data() + total), out->size() - total - 1);
        if (count < 0) return ESP_FAIL;
        if (!count) break;
        total += count;
    }
    (*out)[total] = 0;
    ESP_LOGI(kTag, "Manifest: %u bytes", static_cast<unsigned>(total));
    return total ? ESP_OK : ESP_ERR_INVALID_SIZE;
}

esp_err_t HashPartitionRange(const esp_partition_t* partition, uint32_t offset, uint32_t size,
    std::array<uint8_t, 32>* digest) {
    if (!partition || size > partition->size || offset > partition->size - size) return ESP_ERR_INVALID_SIZE;
    Sha256 sha;
    static std::array<uint8_t, 2048> chunk{};
    for (uint32_t done = 0; done < size;) {
        const size_t count = std::min<size_t>(chunk.size(), size - done);
        const esp_err_t result = esp_partition_read(partition, offset + done, chunk.data(), count);
        if (result != ESP_OK) return result;
        sha.Update(chunk.data(), count);
        done += count;
    }
    *digest = sha.Finish();
    return ESP_OK;
}

esp_err_t HashPartition(const esp_partition_t* partition, uint32_t size, std::array<uint8_t, 32>* digest) {
    return HashPartitionRange(partition, 0, size, digest);
}

esp_err_t HashRunningFirmware(std::array<uint8_t, 32>* digest) {
    const esp_partition_t* running = esp_ota_get_running_partition();
    if (!running) return ESP_ERR_NOT_FOUND;
    const esp_partition_pos_t position{running->address, running->size};
    esp_image_metadata_t metadata{};
    esp_err_t result = esp_image_get_metadata(&position, &metadata);
    if (result != ESP_OK || !metadata.image_len || metadata.image_len > running->size) return ESP_FAIL;
    return HashPartition(running, metadata.image_len, digest);
}

bool SameDigest(const std::array<uint8_t, 32>& digest, const std::array<uint8_t, 32>& expected, const char* label) {
    if (digest == expected) {
        ESP_LOGI(kTag, "%s already matches the manifest", label);
        return true;
    }
    return false;
}

struct FirmwareWriter {
    esp_ota_handle_t handle = 0;
};

esp_err_t WriteFirmwareChunk(void* context, const uint8_t* bytes, size_t size) {
    return esp_ota_write(static_cast<FirmwareWriter*>(context)->handle, bytes, size);
}

esp_err_t WriteFirmware(const UpdateArtifact& artifact, const esp_partition_t** updated) {
    const esp_partition_t* target = esp_ota_get_next_update_partition(nullptr);
    if (!target) return ESP_ERR_NOT_FOUND;
    if (artifact.size > target->size) {
        ESP_LOGE(kTag, "Firmware is %u bytes; %s holds %u", artifact.size, target->label, target->size);
        return ESP_ERR_INVALID_SIZE;
    }
    ESP_LOGI(kTag, "Writing %u-byte firmware to %s", artifact.size, target->label);
    FirmwareWriter writer;
    esp_err_t result = esp_ota_begin(target, artifact.size, &writer.handle);
    if (result != ESP_OK) return result;
    result = DownloadExact(artifact.url.data(), artifact.size, artifact.sha256, WriteFirmwareChunk, &writer, "firmware");
    if (result == ESP_OK) result = esp_ota_end(writer.handle);
    else esp_ota_abort(writer.handle);
    if (result != ESP_OK) return result;
    *updated = target;
    return ESP_OK;
}

struct DeckWriter {
    const esp_partition_t* partition = nullptr;
    uint32_t offset = 0;
};

esp_err_t WriteDeckChunk(void* context, const uint8_t* bytes, size_t size) {
    auto& writer = *static_cast<DeckWriter*>(context);
    const esp_err_t result = esp_partition_write(writer.partition, writer.offset, bytes, size);
    if (result == ESP_OK) writer.offset += size;
    return result;
}

esp_err_t WriteDeck(const UpdateArtifact& artifact) {
    const esp_partition_t* partition = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, kDeckSubtype, "deck");
    if (!partition) return ESP_ERR_NOT_FOUND;
    if (partition->readonly) {
        ESP_LOGE(kTag, "The deck partition is read-only; migrate the partition table over USB first");
        return ESP_ERR_NOT_ALLOWED;
    }
    if (artifact.size > partition->size) {
        ESP_LOGE(kTag, "Deck is %u bytes; partition holds %u", artifact.size, partition->size);
        return ESP_ERR_INVALID_SIZE;
    }
    const uint32_t erase = (artifact.size + partition->erase_size - 1) / partition->erase_size * partition->erase_size;
    ESP_LOGI(kTag, "Erasing %u bytes for a %u-byte deck", erase, artifact.size);
    esp_err_t result = esp_partition_erase_range(partition, 0, erase);
    if (result != ESP_OK) return result;
    DeckWriter writer{partition, 0};
    result = DownloadExact(artifact.url.data(), artifact.size, artifact.sha256, WriteDeckChunk, &writer, "deck");
    if (result != ESP_OK) return result;
    std::array<uint8_t, 4> magic{};
    result = esp_partition_read(partition, 0, magic.data(), magic.size());
    if (result != ESP_OK) return result;
    if (magic[0] != 'M' || magic[1] != 'O' || magic[2] != 'N' ||
        (magic[3] != '1' && magic[3] != '3' && magic[3] != '4')) {
        ESP_LOGE(kTag, "Downloaded deck has invalid magic; trigger the update again");
        return ESP_FAIL;
    }
    return ESP_OK;
}

bool ScreenMatches(const esp_partition_t* partition, const UpdateArtifact& artifact) {
    if (!partition || artifact.size > kPublishedScreenCapacity ||
        artifact.size + kPublishedScreenHeaderBytes > partition->size) return false;
    std::array<uint8_t, kPublishedScreenHeaderBytes> expected{};
    if (!WritePublishedScreenHeader(expected.data(), expected.size(), artifact.size, artifact.sha256)) return false;
    std::array<uint8_t, kPublishedScreenHeaderBytes> stored{};
    if (esp_partition_read(partition, 0, stored.data(), stored.size()) != ESP_OK || stored != expected) return false;
    std::array<uint8_t, 32> digest{};
    return HashPartitionRange(partition, kPublishedScreenHeaderBytes, artifact.size, &digest) == ESP_OK &&
        digest == artifact.sha256;
}

esp_err_t WriteScreen(const UpdateArtifact& artifact) {
    const esp_partition_t* partition = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, kUpdateSubtype, "update");
    if (!partition) return ESP_ERR_NOT_FOUND;
    if (artifact.size > kPublishedScreenCapacity ||
        artifact.size + kPublishedScreenHeaderBytes > partition->size) {
        ESP_LOGE(kTag, "Sleep screen is %u bytes; update format holds %u", artifact.size,
            static_cast<unsigned>(kPublishedScreenCapacity));
        return ESP_ERR_INVALID_SIZE;
    }
    ESP_LOGI(kTag, "Erasing the update partition for a %u-byte sleep screen", artifact.size);
    esp_err_t result = esp_partition_erase_range(partition, 0, partition->size);
    if (result != ESP_OK) return result;
    std::array<uint8_t, kPublishedScreenHeaderBytes> header{};
    if (!WritePublishedScreenHeader(header.data(), header.size(), artifact.size, artifact.sha256)) {
        return ESP_ERR_INVALID_SIZE;
    }
    result = esp_partition_write(partition, 0, header.data(), header.size());
    if (result != ESP_OK) return result;
    DeckWriter writer{partition, kPublishedScreenHeaderBytes};
    result = DownloadExact(artifact.url.data(), artifact.size, artifact.sha256, WriteDeckChunk, &writer, "sleep screen");
    if (result != ESP_OK) return result;
    return ScreenMatches(partition, artifact) ? ESP_OK : ESP_FAIL;
}

}  // namespace

esp_err_t InitConfigStore() {
    esp_err_t result = nvs_flash_init();
    if (result == ESP_ERR_NVS_NO_FREE_PAGES || result == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        if (nvs_flash_erase() == ESP_OK) result = nvs_flash_init();
    }
    return result;
}

bool CheckWiFi() {
    Config config;
    if (!LoadConfig(&config)) return false;
    const bool connected = ConnectWiFi(config, pdMS_TO_TICKS(8000)) == ESP_OK;
    DisconnectWiFi();
    return connected;
}

bool HandleConsoleCommand(std::string_view line) {
    constexpr std::string_view ssid = "wifi-ssid ";
    constexpr std::string_view password = "wifi-password ";
    constexpr std::string_view url = "update-url ";
    constexpr std::string_view key = "update-key ";
    if (line.substr(0, ssid.size()) == ssid) {
        std::array<char, 33> unused{};
        return StoreCommand("wifi_ssid", line.substr(ssid.size()), &unused, "Wi-Fi SSID");
    }
    if (line.substr(0, password.size()) == password) {
        std::array<char, 65> unused{};
        return StoreCommand("wifi_pass", line.substr(password.size()), &unused, "Wi-Fi password", true);
    }
    if (line.substr(0, url.size()) == url) {
        std::array<char, kUpdateUrlCapacity> unused{};
        return StoreCommand("update_url", line.substr(url.size()), &unused, "update URL");
    }
    if (line.substr(0, key.size()) == key) {
        const std::string_view text = line.substr(key.size());
        std::array<uint8_t, 32> parsed{};
        if (!ParseSha256Hex(text, &parsed)) {
            ESP_LOGW(kTag, "update-key must be 64 hexadecimal characters");
            return true;
        }
        std::array<char, 65> copy{};
        std::copy(text.begin(), text.end(), copy.begin());
        ESP_LOGI(kTag, "%s", StoreString("update_key", copy.data()) ? "update key stored" : "could not store update key");
        return true;
    }
    if (line == "show-update-config") {
        Config config;
        if (!LoadConfig(&config)) {
            ESP_LOGW(kTag, "Wireless update is not fully configured");
            PrintHelp();
            return true;
        }
        ESP_LOGI(kTag, "SSID: %s", config.ssid.data());
        ESP_LOGI(kTag, "Manifest: %s", config.url.data());
        ESP_LOGI(kTag, "Password and update key are configured; installed manifest version %u", config.installed_version);
        return true;
    }
    if (line == "clear-update-config") {
        nvs_handle_t handle;
        if (nvs_open(kNamespace, NVS_READWRITE, &handle) == ESP_OK) {
            for (const char* item : {"wifi_ssid", "wifi_pass", "update_url", "update_key", "update_ver"}) nvs_erase_key(handle, item);
            nvs_commit(handle);
            nvs_close(handle);
        }
        ESP_LOGI(kTag, "Wireless update configuration cleared");
        return true;
    }
    return false;
}

Status Run() {
    Config config;
    if (!LoadConfig(&config)) {
        ESP_LOGW(kTag, "Wireless update is not configured");
        PrintHelp();
        return Status::NotConfigured;
    }
    ESP_LOGI(kTag, "Connecting to Wi-Fi SSID %s", config.ssid.data());
    if (ConnectWiFi(config, kConnectTimeout) != ESP_OK) {
        ESP_LOGE(kTag, "Could not connect to Wi-Fi");
        DisconnectWiFi();
        return Status::Failed;
    }

    Status status = Status::Failed;
    bool changed = false;
    const esp_partition_t* firmware_target = nullptr;
    std::array<char, kManifestCapacity> json{};
    esp_err_t result = DownloadManifest(config.url.data(), &json);
    UpdateManifest manifest;
    if (result == ESP_OK && !ParseUpdateManifest(json.data(), &manifest)) result = ESP_ERR_INVALID_RESPONSE;
    if (result == ESP_OK && !VerifyUpdateManifest(manifest, config.key)) {
        ESP_LOGE(kTag, "Manifest signature is invalid");
        result = ESP_ERR_INVALID_RESPONSE;
    }
    if (result == ESP_OK && manifest.version < config.installed_version) {
        ESP_LOGE(kTag, "Manifest version %u is older than installed version %u", manifest.version, config.installed_version);
        result = ESP_ERR_INVALID_RESPONSE;
    }

    if (result == ESP_OK && manifest.firmware.present) {
        std::array<uint8_t, 32> current{};
        if (HashRunningFirmware(&current) != ESP_OK || !SameDigest(current, manifest.firmware.sha256, "firmware")) {
            result = WriteFirmware(manifest.firmware, &firmware_target);
            changed = result == ESP_OK;
        }
    }
    if (result == ESP_OK && manifest.deck.present) {
        const esp_partition_t* deck = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, kDeckSubtype, "deck");
        std::array<uint8_t, 32> current{};
        const bool same = deck && HashPartition(deck, manifest.deck.size, &current) == ESP_OK &&
            SameDigest(current, manifest.deck.sha256, "deck");
        if (!same) {
            result = WriteDeck(manifest.deck);
            changed = changed || result == ESP_OK;
        }
    }
    if (result == ESP_OK && manifest.screen.present) {
        const esp_partition_t* update = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, kUpdateSubtype, "update");
        if (!ScreenMatches(update, manifest.screen)) {
            result = WriteScreen(manifest.screen);
            changed = changed || result == ESP_OK;
        } else {
            ESP_LOGI(kTag, "sleep screen already matches the manifest");
        }
    }
    if (result == ESP_OK && manifest.version != config.installed_version &&
        !StoreU32("update_ver", manifest.version)) result = ESP_FAIL;
    if (result == ESP_OK && firmware_target) result = esp_ota_set_boot_partition(firmware_target);
    if (result != ESP_OK) {
        ESP_LOGE(kTag, "Wireless update failed: %s", esp_err_to_name(result));
    } else if (!changed) {
        status = Status::NoUpdate;
    } else {
        status = Status::Updated;
    }
    DisconnectWiFi();
    return status;
}

}  // namespace monica::wireless_update
