#pragma once

#include <Preferences.h>
#include <esp_sleep.h>
#include <driver/gpio.h>
#include <driver/rtc_io.h>
#include "ui_common.h"
#include "transport.h"
#include "sound.h"

// Sleep is requested and confirmed on the device. Host commands cannot put it
// to sleep. BOOT must be released first because it is the active-low wake pin.
class PowerManager {
public:
    void begin() {
        gpio_deep_sleep_hold_dis();
#ifdef BOARD_ES3C28P
        releasePin(GPIO_NUM_1, HIGH);       // Speaker amplifier muted.
        releasePin((gpio_num_t)TP_RST, LOW);
#else
        releasePin((gpio_num_t)LED_R_PIN, HIGH);
        releasePin((gpio_num_t)LED_G_PIN, HIGH);
        releasePin((gpio_num_t)LED_B_PIN, HIGH);
#endif
        releasePin((gpio_num_t)TFT_BL, LOW);
        rtc_gpio_deinit(GPIO_NUM_0);
        pinMode(0, INPUT_PULLUP);
        // A wake press must be released before it can become a new long press.
        _armed = digitalRead(0) == HIGH;
    }

    void restoreTimer(AppState& state) {
        Preferences settings;
        if (!settings.begin("prod-power", true)) return;
        Checkpoint checkpoint{};
        if (settings.getBytesLength("timer2") == sizeof(checkpoint) &&
            settings.getBytes("timer2", &checkpoint, sizeof(checkpoint)) == sizeof(checkpoint) &&
            checkpoint.version == 2 && Timer::valid(checkpoint.timer)) {
            state.pomo = checkpoint.timer;
            state.pomo.running = false;
            state.pomo.lastTickMs = millis();
            settings.end();
            return;
        }
        SavedTimer saved{};
        if (settings.getBytesLength("timer") == sizeof(saved) &&
            settings.getBytes("timer", &saved, sizeof(saved)) == sizeof(saved) &&
            saved.version == 1 && saved.mode <= 2 && saved.total > 0 &&
            saved.total <= 7200 && saved.remaining <= saved.total && saved.completed <= 1000000) {
            state.pomo.mode = (PomoMode)saved.mode;
            state.pomo.phase = saved.mode == 0 ? 0 : saved.mode == 1 ? 1 : 5;
            state.pomo.totalSec = saved.total;
            state.pomo.remainingSec = saved.remaining;
            state.pomo.completedCount = saved.completed;
            state.pomo.running = false;
            Serial.println("[power] restored paused timer from sleep checkpoint");
        }
        settings.end();
    }

    bool saveTimer(const AppState& state) {
        Checkpoint checkpoint{2, state.pomo};
        checkpoint.timer.running = false;
        checkpoint.timer.lastTickMs = 0;
        if (!Timer::valid(checkpoint.timer)) return false;
        Preferences settings;
        if (!settings.begin("prod-power", false)) return false;
        bool saved = settings.putBytes("timer2", &checkpoint, sizeof(checkpoint)) == sizeof(checkpoint);
        settings.end();
        return saved;
    }

    void tick(AppState& state) {
        if (digitalRead(0) == HIGH) {
            _armed = true;
            _pressedAt = 0;
            return;
        }
        if (!_armed) return;
        if (_pressedAt == 0) _pressedAt = millis();
        if (millis() - _pressedAt >= 2000) {
            _armed = false;
            _confirmArmed = false;
            state.sleepPrompt = true;
            state.dirtyContent = true;
        }
    }

    void noteTouch(bool pressed) {
        if (!pressed) _confirmArmed = true;
    }

    void draw(TFT_eSprite& canvas) {
        Rect card = {20, 58, 280, 136};
        drawCard(canvas, card, COL_SURFACE2, COL_BORDER);
        canvas.setTextColor(COL_TEXT, COL_SURFACE2);
        canvas.drawString("Sleep device?", 34, 70, 4);
        canvas.setTextColor(COL_MUTED, COL_SURFACE2);
        canvas.drawString("Timer saves paused. Screen + BLE off.", 34, 104, 1);
        canvas.drawString("Release BOOT. Press BOOT to wake.", 34, 120, 1);
        drawButton(canvas, _cancelButton, "Cancel", COL_SURFACE, COL_TEXT, 2);
        drawButton(canvas, _sleepButton, "Sleep", COL_GREEN, COL_TEXT, 2);
    }

    bool touch(int x, int y, AppState& state, TFT_eSPI& screen, TransportManager& transport) {
        if (!_confirmArmed) return false;
        _confirmArmed = false;
        if (_cancelButton.contains(x, y)) {
            state.sleepPrompt = false;
            state.dirtyContent = true;
            return true;
        } else if (_sleepButton.contains(x, y) && digitalRead(0) == HIGH) {
            sleep(state, screen, transport);
            return true;
        }
        return false;
    }

private:
    struct Checkpoint { uint32_t version; PomoState timer; };
    struct SavedTimer {
        uint32_t version, mode, total, remaining, completed;
    };
    bool _armed = false;
    bool _confirmArmed = false;
    unsigned long _pressedAt = 0;
    Rect _cancelButton{34, 145, 118, 34};
    Rect _sleepButton{168, 145, 118, 34};

    static void releasePin(gpio_num_t pin, int level) {
        pinMode((int)pin, OUTPUT);
        digitalWrite((int)pin, level);
        gpio_hold_dis(pin);
    }

    void sleep(AppState& state, TFT_eSPI& screen, TransportManager& transport) {
        bool stored = saveTimer(state);
        if (!stored || esp_sleep_enable_ext0_wakeup(GPIO_NUM_0, 0) != ESP_OK) {
            state.sleepPrompt = false;
            state.toast = {true, "Sleep unavailable", "Could not save timer or enable wake", "error", millis() + 4000};
            state.dirtyContent = true;
            return;
        }
        state.pomo.running = false;
        transport.sendPomoEvent("paused", state.pomo.remainingSec, state.pomo.completedCount);
        DeviceAudio::shutdown(); // Finish shutdown.mp3 before disabling BLE/LCD.
        Serial.println("[power] entering deep sleep; press BOOT to wake");
        Serial.flush();
        transport.end();

#ifdef BOARD_ES3C28P
        digitalWrite(1, HIGH);
        neopixelWrite(NEOPIXEL_PIN, 0, 0, 0);
        digitalWrite(TP_RST, LOW);
        gpio_hold_en(GPIO_NUM_1);
        gpio_hold_en((gpio_num_t)TP_RST);
#else
        digitalWrite(LED_R_PIN, HIGH);
        digitalWrite(LED_G_PIN, HIGH);
        digitalWrite(LED_B_PIN, HIGH);
        gpio_hold_en((gpio_num_t)LED_R_PIN);
        gpio_hold_en((gpio_num_t)LED_G_PIN);
        gpio_hold_en((gpio_num_t)LED_B_PIN);
#endif
        screen.writecommand(0x28); // Display off.
        screen.writecommand(0x10); // Controller sleep.
        delay(120);
        digitalWrite(TFT_BL, LOW);
        gpio_hold_en((gpio_num_t)TFT_BL);
        gpio_deep_sleep_hold_en();
        rtc_gpio_pullup_en(GPIO_NUM_0);
        rtc_gpio_pulldown_dis(GPIO_NUM_0);
        esp_deep_sleep_start();
    }
};
