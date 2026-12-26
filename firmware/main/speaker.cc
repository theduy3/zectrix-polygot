#include "speaker.h"

#include <algorithm>
#include <array>

#include "driver/i2s_std.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"
#include "esp_log.h"
#include "es8311_codec.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "zectrix_board.h"
#include "zectrix_board_config.h"

namespace monica {
namespace {

constexpr int kDmaDescriptors = 6;
constexpr int kDmaFrames = 240;
constexpr size_t kChunkSamples = 480;
constexpr size_t kDrainSamples = kSampleRate * kSpeakerDrain / 1000;
static_assert(kDrainSamples > kDmaDescriptors * kDmaFrames);
static_assert(kSampleRate == ZECTRIX_AUDIO_SAMPLE_RATE);

class Speaker {
public:
    explicit Speaker(ZectrixBoard& board) : board_(board) {}
    ~Speaker();
    bool Open();
    bool Write(Pcm pcm, SpeechCancelled cancelled, void* context);
    bool Silence(size_t samples, SpeechCancelled cancelled, void* context);

private:
    bool WriteBuffer(size_t samples);

    ZectrixBoard& board_;
    i2s_chan_handle_t tx_ = nullptr;
    const audio_codec_if_t* codec_ = nullptr;
    const audio_codec_ctrl_if_t* control_ = nullptr;
    const audio_codec_data_if_t* data_ = nullptr;
    const audio_codec_gpio_if_t* gpio_ = nullptr;
    esp_codec_dev_handle_t device_ = nullptr;
    bool tx_enabled_ = false;
    bool opened_ = false;
    std::array<int16_t, kChunkSamples> buffer_{};
};

bool Speaker::Open() {
    board_.SetAudioPower(true);
    vTaskDelay(pdMS_TO_TICKS(kSpeakerWarmup));

    i2s_chan_config_t channels = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    channels.dma_desc_num = kDmaDescriptors;
    channels.dma_frame_num = kDmaFrames;
    channels.auto_clear_after_cb = true;
    if (i2s_new_channel(&channels, &tx_, nullptr) != ESP_OK) return false;

    i2s_std_config_t standard{};
    standard.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(kSampleRate);
    standard.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO);
    standard.gpio_cfg.mclk = ZECTRIX_AUDIO_MCLK;
    standard.gpio_cfg.bclk = ZECTRIX_AUDIO_BCLK;
    standard.gpio_cfg.ws = ZECTRIX_AUDIO_WS;
    standard.gpio_cfg.dout = ZECTRIX_AUDIO_DOUT;
    standard.gpio_cfg.din = GPIO_NUM_NC;
    if (i2s_channel_init_std_mode(tx_, &standard) != ESP_OK ||
        i2s_channel_enable(tx_) != ESP_OK) return false;
    tx_enabled_ = true;

    audio_codec_i2s_cfg_t i2s{};
    i2s.port = I2S_NUM_0;
    i2s.tx_handle = tx_;
    data_ = audio_codec_new_i2s_data(&i2s);
    audio_codec_i2c_cfg_t i2c{};
    i2c.port = I2C_NUM_0;
    i2c.addr = ES8311_CODEC_DEFAULT_ADDR;
    i2c.bus_handle = board_.i2c_bus();
    control_ = audio_codec_new_i2c_ctrl(&i2c);
    gpio_ = audio_codec_new_gpio();
    if (!data_ || !control_ || !gpio_) return false;

    es8311_codec_cfg_t config{};
    config.ctrl_if = control_;
    config.gpio_if = gpio_;
    config.codec_mode = ESP_CODEC_DEV_WORK_MODE_DAC;
    config.pa_pin = ZECTRIX_AUDIO_PA;
    config.use_mclk = true;
    config.hw_gain.pa_voltage = 5.0;
    config.hw_gain.codec_dac_voltage = 3.3;
    codec_ = es8311_codec_new(&config);
    if (!codec_) return false;

    esp_codec_dev_cfg_t device_config{ESP_CODEC_DEV_TYPE_OUT, codec_, data_};
    device_ = esp_codec_dev_new(&device_config);
    if (!device_) return false;
    esp_codec_dev_sample_info_t format{};
    format.bits_per_sample = 16;
    format.channel = 1;
    format.sample_rate = kSampleRate;
    opened_ = esp_codec_dev_open(device_, &format) == ESP_OK;
    return opened_ && esp_codec_dev_set_out_vol(device_, 100) == ESP_OK;
}

Speaker::~Speaker() {
    if (opened_) esp_codec_dev_close(device_);
    if (device_) esp_codec_dev_delete(device_);
    if (tx_enabled_) i2s_channel_disable(tx_);
    if (codec_) audio_codec_delete_codec_if(codec_);
    if (control_) audio_codec_delete_ctrl_if(control_);
    if (gpio_) audio_codec_delete_gpio_if(gpio_);
    if (data_) audio_codec_delete_data_if(data_);
    if (tx_) i2s_del_channel(tx_);
    board_.SetAudioPower(false);
}

bool Speaker::WriteBuffer(size_t samples) {
    const size_t bytes = samples * sizeof(int16_t);
    size_t written = 0;
    const auto status = i2s_channel_write(tx_, buffer_.data(), bytes, &written, 1000);
    if (status == ESP_OK && written == bytes) return true;
    ESP_LOGE("monica_audio", "Speaker write incomplete: %u of %u bytes (%s)",
        static_cast<unsigned>(written), static_cast<unsigned>(bytes), esp_err_to_name(status));
    return false;
}

bool Speaker::Write(Pcm pcm, SpeechCancelled cancelled, void* context) {
    for (size_t offset = 0; offset < pcm.samples;) {
        if (cancelled(context)) return false;
        const auto chunk = std::min(buffer_.size(), pcm.samples - offset);
        for (size_t i = 0; i < chunk; ++i) {
            buffer_[i] = pcm.Sample(offset + i) * 3 / 4;
        }
        if (!WriteBuffer(chunk)) return false;
        offset += chunk;
    }
    return true;
}

bool Speaker::Silence(size_t samples, SpeechCancelled cancelled, void* context) {
    buffer_.fill(0);
    while (samples) {
        if (cancelled(context)) return false;
        const auto chunk = std::min(buffer_.size(), samples);
        if (!WriteBuffer(chunk)) return false;
        samples -= chunk;
    }
    return true;
}

}  // namespace

bool Speak(ZectrixBoard& board, const Deck& deck, Card card, unsigned month,
           ShowCaption show_caption, SpeechCancelled cancelled, void* context) {
    const std::array<Pcm, 3> clips = {deck.Clip(card, Language::English, month),
        deck.Clip(card, Language::Korean, month), deck.Clip(card, Language::Vietnamese, month)};
    if (std::any_of(clips.begin(), clips.end(), [](Pcm clip) { return !clip.data; })) return false;

    Speaker speaker(board);
    if (!speaker.Open() || cancelled(context) ||
        !speaker.Silence(kSpeakerLeadIn * kSampleRate / 1000, cancelled, context)) return false;
    for (const auto step : deck.Speech()) {
        if (cancelled(context)) return false;
        if (deck.HasCaptions() && !show_caption(context, step.language)) return false;
        if (!speaker.Write(clips[static_cast<unsigned>(step.language)], cancelled, context) ||
            !speaker.Silence(step.pause_ms * kSampleRate / 1000, cancelled, context)) return false;
    }
    if (cancelled(context)) return false;
    // A checked write larger than the DMA ring can complete only after the last speech sample exits it.
    return speaker.Silence(kDrainSamples, cancelled, context) && !cancelled(context);
}

}  // namespace monica
