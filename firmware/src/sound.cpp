#include "sound.h"
#include <Arduino.h>
#include <algorithm>

#ifdef BOARD_ES3C28P
#include <Wire.h>
#include <Preferences.h>
#include <driver/i2s.h>
#include <es8311.h>
#include <atomic>

// The codec shares Arduino's I2C bus with touch. The vendored driver uses these
// adapters rather than installing or invoking a second, legacy I2C driver.
extern "C" esp_err_t productivity_codec_write(uint8_t address, uint8_t reg, uint8_t value) {
    Wire.beginTransmission(address);
    Wire.write(reg);
    Wire.write(value);
    return Wire.endTransmission() == 0 ? ESP_OK : ESP_FAIL;
}
extern "C" esp_err_t productivity_codec_read(uint8_t address, uint8_t reg, uint8_t* value) {
    Wire.beginTransmission(address);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0 || Wire.requestFrom(address, uint8_t(1)) != 1) return ESP_FAIL;
    *value = Wire.read();
    return ESP_OK;
}

namespace {
constexpr int AMP = 1;
constexpr unsigned RATE = 16000;
struct Clip { const uint8_t* start; const uint8_t* end; uint8_t priority; };
#define PCM(name) \
    extern const uint8_t name##_start[] asm("_binary_assets_audio_" #name "_pcm_start"); \
    extern const uint8_t name##_end[] asm("_binary_assets_audio_" #name "_pcm_end")
PCM(touch); PCM(startup); PCM(timer_start); PCM(focus_end);
PCM(short_break_end); PCM(long_break_end); PCM(connected);
PCM(confirmation); PCM(error); PCM(shutdown);
#define CLIP(name, priority) {name##_start, name##_end, priority}
const Clip clips[] = {
    CLIP(touch, 0), CLIP(startup, 1), CLIP(timer_start, 2),
    CLIP(focus_end, 3), CLIP(short_break_end, 3), CLIP(long_break_end, 3),
    CLIP(connected, 1), CLIP(confirmation, 1), CLIP(error, 3), CLIP(shutdown, 4)
};
static_assert(sizeof(clips) / sizeof(Clip) == unsigned(Sound::Count));
std::atomic<bool> enabled{false}, silence{false}, stopping{false}, stopped{true};
std::atomic<bool> shutdownPlayed{false};
std::atomic<bool> cancelCompletion{false};
bool completion(int cue) { return cue >= int(Sound::FocusEnd) && cue <= int(Sound::LongBreakEnd); }
std::atomic<uint8_t> level{40};
std::atomic<int> pending{-1}, playing{-1}, last{-1};
std::atomic<uint32_t> played{0}, failures{0};
TaskHandle_t worker = nullptr;
bool installed = false;
es8311_handle_t codec = nullptr;

void saveSettings() {
    Preferences settings;
    if (settings.begin("prod-audio", false)) {
        settings.putUChar("volume", level.load());
        settings.putBool("muted", silence.load());
        settings.end();
    }
}

void audioTask(void*) {
    int16_t stereo[256 * 2];
    bool amplifierOn = false;
    unsigned long lastAudioAt = 0;
    stopped = false;
    while (!stopping.load()) {
        int cue = pending.exchange(-1);
        if (cue < 0 || silence.load() || level.load() == 0) {
            if (amplifierOn && (silence.load() || level.load() == 0 || millis() - lastAudioAt >= 1500)) {
                digitalWrite(AMP, HIGH);
                amplifierOn = false;
            }
            vTaskDelay(pdMS_TO_TICKS(5));
            continue;
        }
        playing = cue;
        last = cue;
        const Clip& clip = clips[cue];
        size_t frames = size_t(clip.end - clip.start) / 2;
        i2s_zero_dma_buffer(I2S_NUM_0);
        if (!amplifierOn) {
            // This analog amplifier's bypass/bias must settle after shutdown.
            // Keep I2S silent during warmup so a short click isn't swallowed.
            digitalWrite(AMP, LOW);
            amplifierOn = true;
            vTaskDelay(pdMS_TO_TICKS(200));
        }
        bool failed = false;
        for (size_t offset = 0; offset < frames && !stopping.load(); offset += 256) {
            int next = pending.load();
            if (silence.load() || (completion(cue) && cancelCompletion.load()) || (next >= 0 && clips[next].priority >= clip.priority)) break;
            size_t count = std::min(size_t(256), frames - offset);
            int gain = level.load();
            // Keep feedback quieter than completion alerts, using existing PCM.
            if (cue == int(Sound::Touch)) gain = gain * 75 / 100;
            for (size_t j = 0; j < count; ++j) {
                size_t i = (offset + j) * 2;
                int16_t sample = int16_t(uint16_t(clip.start[i]) | uint16_t(clip.start[i + 1]) << 8);
                stereo[2 * j] = stereo[2 * j + 1] = int32_t(sample) * gain / 100;
            }
            size_t written = 0, bytes = count * 2 * sizeof(int16_t);
            if (i2s_write(I2S_NUM_0, stereo, bytes, &written, pdMS_TO_TICKS(40)) != ESP_OK || written != bytes) {
                ++failures;
                failed = true;
                break;
            }
        }
        // Up to 32 ms of samples remain in DMA. Do not cut off a clip's tail.
        if (!stopping.load() && !silence.load()) vTaskDelay(pdMS_TO_TICKS(35));
        lastAudioAt = millis();
        if (failed || stopping.load() || silence.load() || level.load() == 0) {
            digitalWrite(AMP, HIGH);
            amplifierOn = false;
        }
        i2s_zero_dma_buffer(I2S_NUM_0);
        playing = -1;
        // A touch racing the worker's initial claim must not play later.
        int staleTouch = int(Sound::Touch);
        pending.compare_exchange_strong(staleTouch, -1);
        if (failed) { enabled = false; pending = -1; break; }
        ++played;
        if (cue == int(Sound::Shutdown)) shutdownPlayed = true;
    }
    digitalWrite(AMP, HIGH);
    stopped = true;
    vTaskDelete(nullptr);
}
} // namespace

namespace DeviceAudio {
bool begin() {
    digitalWrite(AMP, HIGH);
    pinMode(AMP, OUTPUT);
    Preferences settings;
    if (settings.begin("prod-audio", true)) {
        level = std::min(uint8_t(100), settings.getUChar("volume", 40));
        silence = settings.getBool("muted", false);
        settings.end();
    }
    Wire.beginTransmission(0x18);
    if (Wire.endTransmission() != 0) return false;
    i2s_config_t config{};
    config.mode = i2s_mode_t(I2S_MODE_MASTER | I2S_MODE_TX);
    config.sample_rate = RATE;
    config.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
    config.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
    config.communication_format = I2S_COMM_FORMAT_STAND_I2S;
    config.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
    config.dma_buf_count = 4;
    config.dma_buf_len = 128;
    config.use_apll = false;
    config.tx_desc_auto_clear = true;
    config.fixed_mclk = RATE * 256;
    config.mclk_multiple = I2S_MCLK_MULTIPLE_256;
    config.bits_per_chan = I2S_BITS_PER_CHAN_16BIT;
    if (i2s_driver_install(I2S_NUM_0, &config, 0, nullptr) != ESP_OK) return false;
    installed = true;
    auto fail = []() {
        digitalWrite(AMP, HIGH);
        i2s_driver_uninstall(I2S_NUM_0);
        installed = false;
        if (codec) { es8311_delete(codec); codec = nullptr; }
        ++failures;
        return false;
    };
    i2s_pin_config_t pins{};
    pins.mck_io_num = 4; pins.bck_io_num = 5; pins.ws_io_num = 7;
    pins.data_out_num = 8; pins.data_in_num = I2S_PIN_NO_CHANGE;
    if (i2s_set_pin(I2S_NUM_0, &pins) != ESP_OK) return fail();
    i2s_zero_dma_buffer(I2S_NUM_0);
    codec = es8311_create(I2C_NUM_0, 0x18);
    if (!codec) return fail();
    es8311_clock_config_t clock{};
    clock.mclk_from_mclk_pin = true;
    clock.mclk_frequency = RATE * 256;
    clock.sample_frequency = RATE;
    if (es8311_init(codec, &clock, ES8311_RESOLUTION_16, ES8311_RESOLUTION_16) != ESP_OK) return fail();
    // ES3C28P analog output/bias setup from the board's working TAPE driver.
    const uint8_t output[][2] = {
        {0x0B, 0x00}, {0x0C, 0x00}, {0x0F, 0x44}, {0x10, 0x1F},
        {0x11, 0x7F}, {0x14, 0x1A}, {0x31, 0x00}, {0x45, 0x00}, {0x0A, 0x4C}
    };
    for (const auto& reg : output) {
        uint8_t actual = 0;
        if (productivity_codec_write(0x18, reg[0], reg[1]) != ESP_OK ||
            productivity_codec_read(0x18, reg[0], &actual) != ESP_OK || actual != reg[1]) return fail();
    }
    if (es8311_voice_volume_set(codec, 100, nullptr) != ESP_OK || es8311_voice_mute(codec, false) != ESP_OK) return fail();
    delay(100);
    stopping = false;
    if (xTaskCreate(audioTask, "device-audio", 4096, nullptr, 1, &worker) != pdPASS) return fail();
    enabled = true;
    return true;
}

void play(Sound cue) {
    int candidate = int(cue);
    if (!enabled.load() || stopping.load() || silence.load() || level.load() == 0 || candidate >= int(Sound::Count)) return;
    if (completion(candidate)) cancelCompletion = false;
    int current = playing.load();
    // Touch never queues behind longer sounds; alerts can interrupt feedback.
    if (current >= 0 && clips[current].priority > clips[candidate].priority) return;
    int previous = pending.load();
    while (previous < 0 || clips[previous].priority <= clips[candidate].priority) {
        if (pending.compare_exchange_weak(previous, candidate)) break;
    }
}
void stopCompletion() {
    cancelCompletion = true;
    int cue = pending.load();
    while (completion(cue) && !pending.compare_exchange_weak(cue, -1)) {}
}
void shutdown() {
    // Stop accepting new UI/host cues. The worker remains alive to finish this
    // highest-priority clip before its DMA and amplifier are shut down.
    bool wasReady = enabled.exchange(false);
    if (wasReady && !silence.load() && level.load() > 0) {
        shutdownPlayed = false;
        pending = int(Sound::Shutdown);
        unsigned long cueStarted = millis();
        while (!shutdownPlayed.load() && !stopped.load() && millis() - cueStarted < 1500) delay(1);
    }
    stopping = true;
    pending = -1;
    digitalWrite(AMP, HIGH);
    unsigned long start = millis();
    while (!stopped.load() && millis() - start < 150) delay(1);
    if (installed) i2s_stop(I2S_NUM_0);
}
bool ready() { return enabled.load(); }
bool busy() { return playing.load() >= 0 || pending.load() >= 0; }
bool amplifierEnabled() { return installed && digitalRead(AMP) == LOW; }
bool muted() { return silence.load(); }
uint8_t volume() { return level.load(); }
void setVolume(uint8_t percent) { level = std::min(uint8_t(100), percent); saveSettings(); }
void setMuted(bool value) { silence = value; saveSettings(); }
uint32_t playedCount() { return played.load(); }
uint32_t failureCount() { return failures.load(); }
int lastCue() { return last.load(); }
}
#else
namespace DeviceAudio {
bool begin() { return false; }
void play(Sound) {}
void stopCompletion() {}
void shutdown() {}
bool ready() { return false; }
bool busy() { return false; }
bool amplifierEnabled() { return false; }
bool muted() { return true; }
uint8_t volume() { return 0; }
void setVolume(uint8_t) {}
void setMuted(bool) {}
uint32_t playedCount() { return 0; }
uint32_t failureCount() { return 0; }
int lastCue() { return -1; }
}
#endif
