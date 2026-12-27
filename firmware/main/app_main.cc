#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <string_view>

#include "clock_setup.h"
#include "deck.h"
#include "driver/usb_serial_jtag.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "hop.h"
#include "packed_frame.h"
#include "player.h"
#include "published_screen.h"
#include "rtc_pcf8563.h"
#include "speaker.h"
#include "status_overlay.h"
#include "wireless_update.h"
#include "zectrix_board.h"
#include "zectrix_board_config.h"
#include "zectrix_epd.h"

namespace monica {
namespace {
constexpr char kTag[] = "monica";
constexpr TickType_t kPoll = pdMS_TO_TICKS(10);
constexpr auto kDeckSubtype = static_cast<esp_partition_subtype_t>(0x40);
constexpr auto kUpdateSubtype = static_cast<esp_partition_subtype_t>(0x41);
extern const uint8_t kSleepScreen[] asm("_binary_sleep_screen_rle_start");
extern const uint8_t kSleepScreenEnd[] asm("_binary_sleep_screen_rle_end");
extern const uint8_t kUpdateScreen[] asm("_binary_update_screen_rle_start");
extern const uint8_t kUpdateScreenEnd[] asm("_binary_update_screen_rle_end");
extern const uint8_t kUpdateFailedScreen[] asm("_binary_update_failed_screen_rle_start");
extern const uint8_t kUpdateFailedScreenEnd[] asm("_binary_update_failed_screen_rle_end");
static_assert(kWidth == ZECTRIX_EPD_PANEL_WIDTH && kHeight == ZECTRIX_EPD_PANEL_HEIGHT);
static_assert(kFrameBytes == ZECTRIX_EPD_1BPP_FRAME_BYTES);

Millis Now() { return esp_timer_get_time() / 1000; }

Buttons ReadButtons() {
    return (gpio_get_level(ZECTRIX_BUTTON_UP) == 0 ? kUp : 0) |
           (gpio_get_level(ZECTRIX_BUTTON_DOWN) == 0 ? kDown : 0) |
           (gpio_get_level(ZECTRIX_BUTTON_OK) == 0 ? kFront : 0);
}

void WaitForWakeChord() {
    WakeChord chord;
    ESP_ERROR_CHECK(esp_sleep_enable_gpio_wakeup());
    for (;;) {
        const auto now = Now();
        const auto buttons = ReadButtons();
        if (chord.Sample(now, buttons)) break;

        // A held key arms its release level, so one key can stay down without waking again.
        ESP_ERROR_CHECK(gpio_wakeup_enable(ZECTRIX_BUTTON_UP,
            buttons & kUp ? GPIO_INTR_HIGH_LEVEL : GPIO_INTR_LOW_LEVEL));
        ESP_ERROR_CHECK(gpio_wakeup_enable(ZECTRIX_BUTTON_DOWN,
            buttons & kDown ? GPIO_INTR_HIGH_LEVEL : GPIO_INTR_LOW_LEVEL));
        esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_TIMER);
        if (auto deadline = chord.next_check(now)) {
            if (*deadline <= now) continue;
            ESP_ERROR_CHECK(esp_sleep_enable_timer_wakeup((*deadline - now) * 1000));
        }
        const auto result = esp_light_sleep_start();
        if (result != ESP_OK && result != ESP_ERR_SLEEP_REJECT) {
            ESP_LOGE(kTag, "Light sleep: %s", esp_err_to_name(result));
            vTaskDelay(pdMS_TO_TICKS(200));
        }
    }
    gpio_wakeup_disable(ZECTRIX_BUTTON_UP);
    gpio_wakeup_disable(ZECTRIX_BUTTON_DOWN);
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_GPIO);
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_TIMER);
}

class Clock {
public:
    explicit Clock(ZectrixBoard& board) : board_(board) {}

    void InitConsole() {
        usb_serial_jtag_driver_config_t config{512, 256};
        const auto result = usb_serial_jtag_driver_install(&config);
        console_ready_ = result == ESP_OK;
        if (!console_ready_) ESP_LOGE(kTag, "USB input: %s", esp_err_to_name(result));
        ESP_LOGI(kTag, "RTC setup command: set-time YYYY-MM-DD HH:MM:SS (local time)");
        ESP_LOGI(kTag, "Wireless update commands: wifi-ssid, wifi-password, update-url, update-key");
    }

    void ReadConsole() {
        if (!console_ready_) return;
        char bytes[64];
        const int count = usb_serial_jtag_read_bytes(bytes, sizeof(bytes), 0);
        for (int i = 0; i < count; ++i) {
            const char byte = bytes[i];
            if (byte == '\r' || byte == '\n') {
                if (length_ || overflow_) ParseCommand();
                overflow_ = false;
                length_ = 0;
            } else if (byte == '\b' || byte == 127) {
                if (length_) --length_;
            } else if (length_ < line_.size()) {
                line_[length_++] = byte;
            } else {
                overflow_ = true;
            }
        }
    }

    Date Read() {
        auto* rtc = board_.rtc();
        if (pending_) {
            const bool written = rtc && rtc->SetTime(*pending_);
            if (written) ESP_LOGI(kTag, "RTC set to local time");
            else ESP_LOGE(kTag, "RTC set failed");
            pending_.reset();
        }
        std::tm local{};
        const bool read = rtc && rtc->GetTime(local);
        board_.SetAudioPower(false);
        if (!read || local.tm_hour < 0 || local.tm_hour > 23 || local.tm_min < 0 ||
            local.tm_min > 59 || local.tm_sec < 0 || local.tm_sec > 59) return {};
        return Date::FromYmd(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday);
    }

    bool has_pending() const { return pending_.has_value(); }

private:
    void ParseCommand() {
        constexpr std::string_view prefix = "set-time ";
        const std::string_view line(line_.data(), length_);
        const auto time = !overflow_ && line.substr(0, prefix.size()) == prefix ?
            ParseLocalTime(line.substr(prefix.size())) : std::nullopt;
        if (time) pending_ = time;
        else if (!wireless_update::HandleConsoleCommand(line)) {
            ESP_LOGW(kTag, "Use set-time YYYY-MM-DD HH:MM:SS or an update command");
        }
    }

    ZectrixBoard& board_;
    std::array<char, 256> line_{};
    size_t length_ = 0;
    bool overflow_ = false;
    bool console_ready_ = false;
    std::optional<std::tm> pending_;
};

enum class JobKind { Frame, Hop, Sleep, Speech, Caption, Update, UpdateFailed };
struct Job { JobKind kind; Draw draw; Language language = Language::English; unsigned month = 1; unsigned generation = 0; };
struct Result { Job job; Millis finished; bool success; };

class App {
public:
    void Run();

private:
    static void DisplayEntry(void* arg) { static_cast<App*>(arg)->DisplayLoop(); }
    static void AudioEntry(void* arg) { static_cast<App*>(arg)->AudioLoop(); }
    void DisplayLoop();
    void AudioLoop();
    void Dispatch(Effects effects);
    esp_err_t Full(const uint8_t* frame);
    esp_err_t Packed(const uint8_t* start, const uint8_t* end);
    bool Hop(const uint8_t* frame);
    bool FrameQueued() const;
    void Report(Job job, bool success);
    bool Restore(const uint8_t* frame, bool caption_visible);
    bool ShowCaption(Draw draw, Language language, unsigned month);
    void RunWirelessUpdate();
    void MapDeck();
    void MapPublishedScreen();

    ZectrixBoard board_;
    Clock clock_{board_};
    Player player_;
    Deck deck_{nullptr, 0};
    esp_partition_mmap_handle_t deck_mapping_{};
    esp_partition_mmap_handle_t update_mapping_{};
    const uint8_t* update_bytes_ = nullptr;
    size_t update_size_ = 0;
    zectrix_epd_handle_t display_ = nullptr;
    QueueHandle_t display_jobs_ = nullptr;
    QueueHandle_t audio_jobs_ = nullptr;
    QueueHandle_t results_ = nullptr;
    QueueHandle_t caption_results_ = nullptr;
    std::array<uint8_t, kFrameBytes> raised_{}, rest_{};
    std::array<uint8_t, kCaptionBytes> caption_{};
    std::atomic<unsigned> speech_generation_{0};
    bool playing_ = false;
    bool sleeping_ = false;
    bool updating_ = false;
};

void App::MapDeck() {
    const auto* partition = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, kDeckSubtype, "deck");
    const void* bytes = nullptr;
    if (partition && esp_partition_mmap(partition, 0, partition->size, ESP_PARTITION_MMAP_DATA,
                                       &bytes, &deck_mapping_) == ESP_OK) {
        deck_ = Deck(static_cast<const uint8_t*>(bytes), partition->size);
    }
    if (!deck_.valid()) ESP_LOGE(kTag, "No valid deck in the deck partition");
}

void App::MapPublishedScreen() {
    const auto* partition = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, kUpdateSubtype, "update");
    const void* bytes = nullptr;
    if (partition && esp_partition_mmap(partition, 0, partition->size, ESP_PARTITION_MMAP_DATA,
                                       &bytes, &update_mapping_) == ESP_OK) {
        update_bytes_ = static_cast<const uint8_t*>(bytes);
        update_size_ = partition->size;
    } else {
        ESP_LOGW(kTag, "No mappable published-screen partition");
    }
}

void App::Dispatch(Effects effects) {
    const auto month = player_.Month();
    if (effects.draw) {
        const Job job{JobKind::Frame, *effects.draw, Language::English, month};
        xQueueSendToBack(display_jobs_, &job, portMAX_DELAY);
    }
    if (effects.speak) {
        const unsigned generation = ++speech_generation_;
        const Job job{JobKind::Speech, *effects.speak, Language::English, month, generation};
        playing_ = true;
        xQueueOverwrite(audio_jobs_, &job);
    }
    if (effects.hop) {
        const Job job{JobKind::Hop, *effects.hop, Language::English, month};
        xQueueSendToBack(display_jobs_, &job, portMAX_DELAY);
    }
    if (effects.sleep) {
        ++speech_generation_;
        xQueueReset(audio_jobs_);
        // Cut the amplifier immediately; the audio task also notices the
        // generation change at its next PCM chunk and closes the codec cleanly.
        board_.SetAudioPower(false);
        const Job job{JobKind::Sleep, {}};
        playing_ = false;
        sleeping_ = true;
        xQueueSendToBack(display_jobs_, &job, portMAX_DELAY);
    }
    if (effects.update) {
        ++speech_generation_;
        xQueueReset(audio_jobs_);
        board_.SetAudioPower(false);
        const Job job{JobKind::Update, {}};
        playing_ = false;
        sleeping_ = false;
        updating_ = true;
        xQueueSendToBack(display_jobs_, &job, portMAX_DELAY);
    }
}

bool App::FrameQueued() const {
    Job pending{};
    return xQueuePeek(display_jobs_, &pending, 0) == pdTRUE && pending.kind == JobKind::Frame;
}

esp_err_t App::Full(const uint8_t* frame) {
    auto error = zectrix_epd_power_on(display_);
    if (error == ESP_OK) error = zectrix_epd_refresh_full_1bpp(display_, frame, kFrameBytes);
    return error;
}

esp_err_t App::Packed(const uint8_t* start, const uint8_t* end) {
    if (!UnpackFrame(start, end - start, rest_.data(), rest_.size())) return ESP_ERR_INVALID_SIZE;
    return Full(rest_.data());
}

bool App::Hop(const uint8_t* frame) {
    if (!frame || FrameQueued()) return true;
    const auto area = MakeHop(frame, raised_.data(), rest_.data());
    if (!area.width || FrameQueued()) return true;
    const zectrix_epd_rect_t rect{area.x, area.y, area.width, area.height};
    const size_t size = area.width / 8 * area.height;
    auto error = zectrix_epd_refresh_partial_1bpp(display_, &rect, raised_.data(), size);
    if (error == ESP_OK && !FrameQueued()) {
        vTaskDelay(pdMS_TO_TICKS(75));
        if (!FrameQueued()) error = zectrix_epd_refresh_partial_1bpp(display_, &rect, rest_.data(), size);
    }
    if (error != ESP_OK) ESP_LOGE(kTag, "Partial refresh: %s", esp_err_to_name(error));
    return error == ESP_OK;
}

bool App::Restore(const uint8_t* frame, bool caption_visible) {
    zectrix_epd_power_off(display_);
    if (!frame || FrameQueued()) return false;
    if (caption_visible) {
        std::copy_n(frame, kFrameBytes - kCaptionBytes, rest_.begin());
        std::copy(caption_.begin(), caption_.end(), rest_.end() - kCaptionBytes);
        frame = rest_.data();
    }
    if (Full(frame) == ESP_OK) return true;
    ESP_LOGE(kTag, "Could not restore the last good frame");
    zectrix_epd_power_off(display_);
    return false;
}

bool App::ShowCaption(Draw draw, Language language, unsigned month) {
    const Job job{JobKind::Caption, draw, language, month};
    bool success = false;
    xQueueSendToFront(display_jobs_, &job, portMAX_DELAY);
    xQueueReceive(caption_results_, &success, portMAX_DELAY);
    return success;
}

void App::Report(Job job, bool success) {
    const Result result{job, Now(), success};
    xQueueSend(results_, &result, portMAX_DELAY);
}

void App::DisplayLoop() {
    const uint8_t* baseline = nullptr;
    unsigned baseline_id = 0;
    bool caption_visible = false;
    Job job{};
    for (;;) {
        if (xQueueReceive(display_jobs_, &job, portMAX_DELAY) != pdTRUE) continue;
        const auto started = Now();
        bool success = false;
        switch (job.kind) {
            case JobKind::Frame: {
                const auto* frame = deck_.Frame(job.draw.card, job.month);
                const auto error = frame ? Full(frame) : ESP_ERR_INVALID_SIZE;
                success = error == ESP_OK;
                if (success) {
                    baseline = frame;
                    baseline_id = job.draw.id;
                    caption_.fill(0xff);
                    caption_visible = false;
                } else {
                    ESP_LOGE(kTag, "Card %u full refresh: %s", deck_.shape().Index(job.draw.card, job.month),
                        esp_err_to_name(error));
                    if (frame) Restore(baseline, caption_visible);
                }
                break;
            }
            case JobKind::Hop:
                success = job.draw.id != baseline_id || Hop(baseline);
                if (!success) Restore(baseline, caption_visible);
                break;
            case JobKind::Caption: {
                if (job.draw.id == baseline_id &&
                    deck_.DrawCaption(job.draw.card, job.language, job.month, caption_.data())) {
                    const zectrix_epd_rect_t area{0, kHeight - kCaptionHeight, kWidth, kCaptionHeight};
                    success = zectrix_epd_refresh_partial_1bpp(display_, &area, caption_.data(), caption_.size()) == ESP_OK;
                    if (!success) success = Restore(baseline, true);
                    caption_visible = success;
                }
                xQueueSend(caption_results_, &success, portMAX_DELAY);
                continue;
            }
            case JobKind::Sleep: {
                esp_err_t draw = ESP_ERR_INVALID_SIZE;
                const uint8_t* packed = kSleepScreen;
                size_t packed_size = kSleepScreenEnd - kSleepScreen;
                PublishedScreen published;
                if (ParsePublishedScreen(update_bytes_, update_size_, &published)) {
                    packed = published.data;
                    packed_size = published.size;
                }
                if (UnpackFrame(packed, packed_size, rest_.data(), rest_.size())) {
                    const bool wifi = wireless_update::CheckWiFi();
                    const auto power = board_.ReadPowerSnapshot();
                    const SleepStatus status{wifi, power.battery_valid, power.battery_percent};
                    DrawSleepStatus(rest_.data(), status);
                    ESP_LOGI(kTag, "Sleep status: Wi-Fi %s, battery %u%%%s", wifi ? "ready" : "unavailable",
                        power.battery_percent, power.battery_valid ? "" : " (unreliable)");
                    draw = Full(rest_.data());
                }
                const auto power = zectrix_epd_power_off(display_);
                success = draw == ESP_OK && power == ESP_OK;
                ESP_LOGI(kTag, "Sleep screen %s", success ? "drawn" : "failed");
                break;
            }
            case JobKind::Update:
                success = Packed(kUpdateScreen, kUpdateScreenEnd) == ESP_OK;
                ESP_LOGI(kTag, "Update screen %s", success ? "drawn" : "failed");
                break;
            case JobKind::UpdateFailed:
                success = Packed(kUpdateFailedScreen, kUpdateFailedScreenEnd) == ESP_OK;
                if (success) vTaskDelay(pdMS_TO_TICKS(3000));
                ESP_LOGI(kTag, "Update failure screen %s", success ? "drawn" : "failed");
                break;
            case JobKind::Speech:
                break;
        }
        const auto finished = Now();
        Report(job, success);
        if (job.kind == JobKind::Frame || job.kind == JobKind::Hop) {
            ESP_LOGI(kTag, "Card %u %s %s in %lld ms", deck_.shape().Index(job.draw.card, job.month),
                job.kind == JobKind::Frame ? "full" : "hop", success ? "done" : "failed",
                static_cast<long long>(finished - started));
        }
    }
}

void App::AudioLoop() {
    Job job{};
    for (;;) {
        if (xQueueReceive(audio_jobs_, &job, portMAX_DELAY) != pdTRUE) continue;
        ESP_LOGI(kTag, "Card %u speech started", deck_.shape().Index(job.draw.card, job.month));
        struct CaptionRequest { App& app; Draw draw; unsigned month; unsigned generation; } request{
            *this, job.draw, job.month, job.generation};
        const auto show = [](void* context, Language language) {
            const auto& request = *static_cast<CaptionRequest*>(context);
            return request.app.ShowCaption(request.draw, language, request.month);
        };
        const auto cancelled = [](void* context) {
            const auto& request = *static_cast<CaptionRequest*>(context);
            return request.generation != request.app.speech_generation_.load(std::memory_order_relaxed);
        };
        const bool success = Speak(board_, deck_, job.draw.card, job.month, show, cancelled, &request);
        Report(job, success);
        ESP_LOGI(kTag, "Card %u speech %s", deck_.shape().Index(job.draw.card, job.month),
            success ? "drained" : "failed");
    }
}

void App::RunWirelessUpdate() {
    ESP_LOGI(kTag, "Wireless update started");
    const auto status = wireless_update::Run();
    updating_ = false;
    if (status == wireless_update::Status::Updated) {
        ESP_LOGI(kTag, "Wireless update complete; restarting");
        vTaskDelay(pdMS_TO_TICKS(150));
        esp_restart();
    }
    if (status == wireless_update::Status::NoUpdate) ESP_LOGI(kTag, "Firmware and deck already match the manifest");
    else {
        const Job job{JobKind::UpdateFailed, {}};
        xQueueSendToBack(display_jobs_, &job, portMAX_DELAY);
    }
    Dispatch(player_.UpdateFinished(clock_.Read()));
}

void App::Run() {
    ESP_ERROR_CHECK(board_.Init());
    ESP_ERROR_CHECK(wireless_update::InitConfigStore());
    clock_.InitConsole();
    MapDeck();
    MapPublishedScreen();
    player_ = Player(deck_.shape());
    zectrix_epd_config_t display_config{};
    zectrix_epd_get_default_config(&display_config);
    ESP_ERROR_CHECK(zectrix_epd_new(&display_config, &display_));
    if (esp_ota_mark_app_valid_cancel_rollback() == ESP_OK) ESP_LOGI(kTag, "Boot image confirmed");
    display_jobs_ = xQueueCreate(2, sizeof(Job));
    audio_jobs_ = xQueueCreate(1, sizeof(Job));
    results_ = xQueueCreate(8, sizeof(Result));
    caption_results_ = xQueueCreate(1, sizeof(bool));
    ESP_ERROR_CHECK(display_jobs_ && audio_jobs_ && results_ && caption_results_ ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(xTaskCreate(DisplayEntry, "monica_display", 6144, this, 4, nullptr) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(xTaskCreate(AudioEntry, "monica_audio", 6144, this, 6, nullptr) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);

    const auto date = clock_.Read();
    if (!date.valid()) ESP_LOGW(kTag, "RTC invalid. Opening the Monday deck.");
    Dispatch(player_.Start(date, Now(), ReadButtons()));
    auto clock_again = Now() + 1000;
    for (;;) {
        clock_.ReadConsole();
        if (!playing_ && !sleeping_ && !updating_ && (Now() >= clock_again || clock_.has_pending())) {
            player_.ObserveDate(clock_.Read());
            clock_again = Now() + 1000;
        }
        Result result{};
        while (xQueueReceive(results_, &result, 0) == pdTRUE) {
            const auto id = result.job.draw.id;
            switch (result.job.kind) {
                case JobKind::Frame:
                    player_.Drawn(id, result.finished, result.success,
                        deck_.SpeechDuration(result.job.draw.card, result.job.month) + kSpeakerWarmup +
                            kSpeakerLeadIn + kSpeakerDrain);
                    break;
                case JobKind::Hop:
                    player_.HopFinished(id, result.success);
                    break;
                case JobKind::Caption:
                    break;
                case JobKind::Speech:
                    playing_ = false;
                    if (result.success) {
                        player_.ObserveDate(clock_.Read());
                        clock_again = Now() + 1000;
                        Dispatch(player_.Drained(id, result.finished, true));
                    }
                    break;
                case JobKind::Sleep:
                    player_.ObserveDate(clock_.Read());
                    ESP_LOGI(kTag, "Sleeping");
                    WaitForWakeChord();
                    ESP_LOGI(kTag, "Woke from sleep");
                    sleeping_ = false;
                    Dispatch(player_.Wake(clock_.Read()));
                    clock_again = Now() + 1000;
                    break;
                case JobKind::Update:
                    RunWirelessUpdate();
                    clock_again = Now() + 1000;
                    break;
                case JobKind::UpdateFailed:
                    break;
            }
        }
        Dispatch(player_.Sample(Now(), ReadButtons()));
        vTaskDelay(kPoll);
    }
}

}  // namespace
}  // namespace monica

extern "C" void app_main() {
    static monica::App app;
    app.Run();
}
