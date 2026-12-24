#include <Arduino.h>
#include <SPI.h>
#include <TFT_eSPI.h>
#ifdef BOARD_ES3C28P
#include <Wire.h>
#include <Preferences.h>
#include <cmath>
#include "ips_init.h"
#else
#include <XPT2046_Touchscreen.h>
#endif
#include <ArduinoJson.h>

#include "config.h"
#include "state.h"
#include "transport.h"
#include "ui_common.h"
#include "page.h"
#include "power.h"
#include "battery.h"
#include "sound.h"
#include "timer_protocol.h"
#include "pages/page_home.h"
#include "pages/page_sessions.h"
#include "pages/page_pomodoro.h"
#include "pages/page_macros.h"

TFT_eSPI tft = TFT_eSPI();
TFT_eSprite canvas(&tft);
#ifndef BOARD_ES3C28P
SPIClass touchSPI(VSPI);
XPT2046_Touchscreen ts(CYD_TOUCH_CS, CYD_TOUCH_IRQ);
#endif

AppState appState;
TransportManager transport;
PowerManager power;
BatteryMonitor battery;

constexpr int PAGE_COUNT = 5;
int activeTab = 0;
unsigned long lastTouchMs = 0;
bool wasScreenTouched = false;
unsigned long ledOffAtMs = 0;

void switchTab(int idx);

HomePage homePage(switchTab);
SessionsPage claudePage("Claude", "claude", COL_CLAUDE, true);
SessionsPage codexPage("Codex", "codex", COL_CODEX, false);
PomodoroPage pomoPage;
MacrosPage macrosPage;

Page* pages[PAGE_COUNT] = {&homePage, &claudePage, &codexPage, &pomoPage, &macrosPage};
const char* tabTitles[PAGE_COUNT] = {"Home", "Claude", "Codex", "Pomo", "Macros"};

void setRgbLed(bool r, bool g, bool b) {
#ifdef BOARD_ES3C28P
    neopixelWrite(NEOPIXEL_PIN, r ? 24 : 0, g ? 24 : 0, b ? 24 : 0);
#else
    digitalWrite(LED_R_PIN, r ? LOW : HIGH);
    digitalWrite(LED_G_PIN, g ? LOW : HIGH);
    digitalWrite(LED_B_PIN, b ? LOW : HIGH);
#endif
}

#ifdef BOARD_ES3C28P
// Reuse the board's existing, measured TAPE calibration without rewriting it.
// Its NVS partition remains at the same offset when updating the firmware.
float touchMapping[6] = {0, -1, 319, 1, 0, 0};

void loadTouchCalibration() {
    Preferences settings;
    if (!settings.begin("tape-touch", true)) return;
    if (settings.getUInt("version", 0) == 1) {
        float candidate[6];
        const char* keys[] = {"a", "b", "c", "d", "e", "f"};
        bool valid = true;
        for (int i = 0; i < 6; ++i) {
            candidate[i] = settings.getFloat(keys[i], touchMapping[i]);
            valid = valid && std::isfinite(candidate[i]);
        }
        float determinant = candidate[0] * candidate[4] - candidate[1] * candidate[3];
        valid = valid && fabsf(determinant) > 0.000001f;
        valid = valid && fabsf(candidate[0]) < 50 && fabsf(candidate[1]) < 50;
        valid = valid && fabsf(candidate[3]) < 50 && fabsf(candidate[4]) < 50;
        valid = valid && fabsf(candidate[2]) < 10000 && fabsf(candidate[5]) < 10000;
        if (valid) {
            for (int i = 0; i < 6; ++i) touchMapping[i] = candidate[i];
            Serial.println("[touch] loaded saved ES3C28P calibration");
        }
    }
    settings.end();
}

bool readFt6336Touch(int& tx, int& ty) {
    Wire.beginTransmission(FT6336_ADDR);
    Wire.write(0x02);
    if (Wire.endTransmission(false) != 0) {
        return false;
    }
    if (Wire.requestFrom(FT6336_ADDR, (uint8_t)5) != 5) {
        return false;
    }
    uint8_t touches = Wire.read() & 0x0F;
    uint8_t xh = Wire.read();
    uint8_t xl = Wire.read();
    uint8_t yh = Wire.read();
    uint8_t yl = Wire.read();
    if (touches == 0 || touches > 2 || ((xh >> 6) & 3) == 1) {
        return false;
    }
    int rx = ((xh & 0x0F) << 8) | xl;
    int ry = ((yh & 0x0F) << 8) | yl;
    tx = constrain((int)lroundf(touchMapping[0] * rx + touchMapping[1] * ry + touchMapping[2]), 0, SCREEN_W - 1);
    ty = constrain((int)lroundf(touchMapping[3] * rx + touchMapping[4] * ry + touchMapping[5]), 0, SCREEN_H - 1);
    return true;
}
#endif

void flashLed(bool r, bool g, bool b, unsigned long durationMs = 600) {
    setRgbLed(r, g, b);
    ledOffAtMs = millis() + durationMs;
}

uint16_t parseHexColor(const char* hex) {
    if (!hex || hex[0] != '#' || strlen(hex) < 7) return COL_CODEX;
    uint32_t rgb = strtoul(hex + 1, nullptr, 16);
    uint8_t r = (rgb >> 16) & 0xFF;
    uint8_t g = (rgb >> 8) & 0xFF;
    uint8_t b = rgb & 0xFF;
    return tft.color565(r, g, b);
}

void parseAgentSummary(JsonObjectConst obj, AgentSummary& out) {
    out.activeCount = obj["active"] | 0;
    out.tokensToday = obj["tokens_today"] | 0;
    out.sessionCount = 0;
    out.usage = PlanUsage{};
    JsonObjectConst usage = obj["usage"].as<JsonObjectConst>();
    out.usage.stale = usage["stale"] | false;
    out.usage.checkedAt = usage["as_of_label"] | "";
    out.usage.status = usage["status"] | "loading";
    for (const char* key : {"primary", "secondary"}) {
        JsonObjectConst window = usage[key].as<JsonObjectConst>();
        int duration = window["window_minutes"] | 0;
        int remaining = window["remaining_percent"].is<int>() ? window["remaining_percent"].as<int>() : -1;
        if (remaining < 0 || remaining > 100) remaining = -1;
        if (!(usage["available"] | false)) continue;
        if (duration == 300) {
            out.usage.fiveHourLeft = remaining;
            out.usage.fiveHourReset = window["reset_label"] | "Unknown";
            out.usage.available = true;
        } else if (duration == 10080) {
            out.usage.weeklyLeft = remaining;
            out.usage.weeklyReset = window["reset_label"] | "Unknown";
            out.usage.available = true;
        }
    }
    JsonArrayConst arr = obj["sessions"].as<JsonArrayConst>();
    if (!arr.isNull()) {
        for (JsonObjectConst s : arr) {
            if (out.sessionCount >= MAX_SESSIONS) break;
            AgentSession& dst = out.sessions[out.sessionCount++];
            dst.id = s["id"] | "";
            dst.name = s["name"] | "session";
            dst.status = s["status"] | "idle";
            dst.tokens = s["tokens"] | 0;
            dst.pid = s["pid"] | 0;
            dst.extra = s["model"] | (s["branch"] | "");
        }
    }
}

void sendTimerStatus() {
    JsonDocument doc;
    doc["type"] = "pomo_status";
    doc["mode"] = appState.pomo.mode == PomoMode::WORK ? "work" :
                  appState.pomo.mode == PomoMode::SHORT_BREAK ? "short_break" : "long_break";
    doc["running"] = appState.pomo.running;
    doc["remaining"] = appState.pomo.remainingSec;
    doc["total"] = appState.pomo.totalSec;
    doc["completed"] = appState.pomo.completedCount;
    doc["elapsed"] = appState.pomo.elapsed;
    doc["phase"] = appState.pomo.phase;
    doc["finished"] = appState.pomo.finished;
    doc["alert"] = appState.timerAlert.active ? timerModeName(appState.timerAlert.mode) : "";
    doc["alert_day"] = appState.timerAlert.dayEnded;
    doc["alert_age"] = appState.timerAlert.active ? std::min(uint32_t(60), uint32_t(millis() - appState.timerAlert.started) / 1000) : 0;
    writeTimerConfig(doc["config"].to<JsonObject>(), appState.pomo.config);
    transport.sendJson(doc);
}

void dismissTimerAlert() {
    appState.timerAlert.dismiss();
    DeviceAudio::stopCompletion();
    appState.dirtyContent = true;
}

void playTimerAlert() {
    DeviceAudio::play(appState.timerAlert.mode == PomoMode::WORK ? Sound::FocusEnd :
                      appState.timerAlert.mode == PomoMode::SHORT_BREAK ? Sound::ShortBreakEnd : Sound::LongBreakEnd);
}

void syncAudioSettings() {
    appState.audioSupported = DeviceAudio::ready();
    appState.audioMuted = DeviceAudio::muted();
    appState.audioVolume = DeviceAudio::volume();
}

void sendAudioStatus() {
    syncAudioSettings();
    JsonDocument status;
    status["type"] = "audio_status";
    status["supported"] = appState.audioSupported;
    status["muted"] = appState.audioMuted;
    status["volume"] = appState.audioVolume;
    status["played"] = DeviceAudio::playedCount();
    status["failures"] = DeviceAudio::failureCount();
    status["last_cue"] = soundName(DeviceAudio::lastCue());
    status["busy"] = DeviceAudio::busy();
    status["amplifier_on"] = DeviceAudio::amplifierEnabled();
    transport.sendJson(status);
}

void handleMessage(const JsonDocument& doc) {
    const char* type = doc["type"] | "";

    if (strcmp(type, "state") == 0) {
        if (!doc["time"].isNull()) {
            appState.timeStr = doc["time"].as<String>();
        }
        if (!doc["claude"].isNull()) {
            parseAgentSummary(doc["claude"].as<JsonObjectConst>(), appState.claude);
        }
        if (!doc["codex"].isNull()) {
            parseAgentSummary(doc["codex"].as<JsonObjectConst>(), appState.codex);
        }
        if (!doc["macros"].isNull()) {
            JsonArrayConst marr = doc["macros"].as<JsonArrayConst>();
            appState.macroCount = 0;
            for (JsonObjectConst m : marr) {
                if (appState.macroCount >= MAX_MACROS) break;
                MacroButton& btn = appState.macros[appState.macroCount];
                btn.id = m["id"] | appState.macroCount;
                btn.label = m["label"] | "Macro";
                btn.color = parseHexColor(m["color"] | "#3B82F6");
                btn.enabled = true;
                appState.macroCount++;
            }
        }
        appState.lastSyncMs = millis();
        appState.dirtyHeader = true;
        // Agent snapshots do not change the standalone timer page.
        if (activeTab != 3) appState.dirtyContent = true;
        // Allow the companion and hardware checks to distinguish an open port
        // from a dashboard update that this firmware actually accepted.
        JsonDocument ack;
        ack["type"] = "state_ack";
        ack["fw"] = FW_VERSION;
        ack["board"] = BOARD_NAME;
        ack["claude_sessions"] = appState.claude.sessionCount;
        ack["codex_sessions"] = appState.codex.sessionCount;
        ack["macros"] = appState.macroCount;
        ack["plan_usage"] = appState.codex.usage.available;
        if (appState.codex.usage.fiveHourLeft >= 0) ack["plan_5h_left"] = appState.codex.usage.fiveHourLeft;
        else ack["plan_5h_left"] = nullptr;
        if (appState.codex.usage.weeklyLeft >= 0) ack["plan_week_left"] = appState.codex.usage.weeklyLeft;
        else ack["plan_week_left"] = nullptr;
        ack["claude_plan_usage"] = appState.claude.usage.available;
        if (appState.claude.usage.fiveHourLeft >= 0) ack["claude_5h_left"] = appState.claude.usage.fiveHourLeft;
        else ack["claude_5h_left"] = nullptr;
        if (appState.claude.usage.weeklyLeft >= 0) ack["claude_week_left"] = appState.claude.usage.weeklyLeft;
        else ack["claude_week_left"] = nullptr;
        transport.sendJson(ack);
        sendTimerStatus();
    } else if (strcmp(type, "ping") == 0) {
        transport.sendHello();
    } else if (strcmp(type, "get_transport") == 0) {
        transport.sendDiagnostics();
    } else if (strcmp(type, "get_audio") == 0) {
        sendAudioStatus();
    } else if (strcmp(type, "set_audio") == 0) {
        if (doc["volume"].is<int>()) DeviceAudio::setVolume(constrain(doc["volume"].as<int>(), 0, 100));
        if (doc["muted"].is<bool>()) DeviceAudio::setMuted(doc["muted"].as<bool>());
        sendAudioStatus();
        appState.dirtyContent = true;
    } else if (strcmp(type, "preview_audio") == 0) {
        const char* cue = doc["cue"] | "";
        for (unsigned i = 0; i < unsigned(Sound::Count); ++i) {
            if (strcmp(cue, soundName(i)) == 0) { DeviceAudio::play(Sound(i)); break; }
        }
        sendAudioStatus();
    } else if (strcmp(type, "get_battery") == 0) {
        JsonDocument status;
        status["type"] = "battery_status";
        status["supported"] = appState.battery.supported;
        status["volts"] = appState.battery.volts;
        if (appState.battery.percent >= 0) status["percent"] = appState.battery.percent;
        else status["percent"] = nullptr;
        status["estimated"] = true;
        status["charging"] = nullptr; // TP4054 CHRG is not connected to a GPIO.
        status["usb_host_detected"] = appState.battery.usbHostDetected;
        transport.sendJson(status);
    } else if (strcmp(type, "toast") == 0) {
        appState.toast.active = true;
        appState.toast.title = doc["title"] | "Notice";
        appState.toast.body = doc["body"] | "";
        appState.toast.level = doc["level"] | "info";
        appState.toast.expiresAtMs = millis() + 3000;
        appState.dirtyContent = true;
        if (appState.toast.level == "error") flashLed(true, false, false, 1000);
        else if (appState.toast.level == "warn") flashLed(true, true, false, 1000);
        else flashLed(false, true, false, 600);
        if (appState.toast.level == "error") DeviceAudio::play(Sound::Error);
    } else if (strcmp(type, "pomo_config") == 0) {
        Timer::Config config;
        const char* error = nullptr;
        if (appState.pomo.running) error = "Pause the timer before applying a plan";
        else if (!parseTimerConfig(doc["config"].as<JsonObjectConst>(), config)) error = "Invalid timer plan";
        else {
            PomoState previous = appState.pomo;
            appState.pomo.config = config;
            Timer::reset(appState.pomo);
            if (!power.saveTimer(appState)) { appState.pomo = previous; error = "Could not save timer plan"; }
            else dismissTimerAlert();
        }
        JsonDocument result;
        result["type"] = "pomo_config_status"; result["accepted"] = error == nullptr;
        if (error) result["error"] = error;
        writeTimerConfig(result["config"].to<JsonObject>(), appState.pomo.config);
        transport.sendJson(result);
        sendTimerStatus();
        appState.dirtyHeader = true; appState.dirtyContent = true;
    } else if (strcmp(type, "pomo_sync") == 0) {
        const char* cmd = doc["cmd"] | "";
        if (!strcmp(cmd, "start")) {
            if (!appState.pomo.running) DeviceAudio::play(Sound::TimerStart);
            Timer::start(appState.pomo, millis());
        } else if (!strcmp(cmd, "pause")) appState.pomo.running = false;
        else if (!strcmp(cmd, "stop")) { Timer::stop(appState.pomo); dismissTimerAlert(); }
        else if (!strcmp(cmd, "reset")) { Timer::reset(appState.pomo); dismissTimerAlert(); }
        else if (!strcmp(cmd, "skip")) { Timer::advance(appState.pomo, false); dismissTimerAlert(); }
        else if (!strcmp(cmd, "dismiss")) dismissTimerAlert();
        else if (!strcmp(cmd, "restore") && !appState.pomo.running) {
            PomoState restored = appState.pomo;
            if (!restoreTimerSnapshot(doc["timer"].as<JsonObjectConst>(), restored)) return;
            appState.pomo = restored; appState.pomo.lastTickMs = millis(); dismissTimerAlert();
        }
        if (strcmp(cmd, "get")) power.saveTimer(appState);
        sendTimerStatus();
        appState.dirtyHeader = true; appState.dirtyContent = true;
    }
}

void switchTab(int idx) {
    if (idx < 0 || idx >= PAGE_COUNT || idx == activeTab) return;
    activeTab = idx;
    DeviceAudio::play(Sound::Touch);
    pages[activeTab]->onEnter(appState);
    drawTabBar(canvas, tabTitles, PAGE_COUNT, activeTab);
    canvas.pushSprite(0, SCREEN_H - TABBAR_H, 0, SCREEN_H - TABBAR_H, SCREEN_W, TABBAR_H);
    appState.dirtyContent = true;
}

void handleScreenTouch(int x, int y) {
    if (appState.sleepPrompt) {
        if (power.touch(x, y, appState, tft, transport)) DeviceAudio::play(Sound::Touch);
        return;
    }
    if (appState.timerAlert.active) {
        if (Rect{36, 158, 248, 30}.contains(x, y)) { dismissTimerAlert(); sendTimerStatus(); }
        return;
    }
    bool batteryHeader = appState.battery.supported && y < HEADER_H && x >= HEADER_BATTERY_X;
    if (appState.batteryDetails) {
        if (appState.audioSupported && Rect{34, 148, 252, 27}.contains(x, y)) {
            if (x < 90) DeviceAudio::setVolume(appState.audioVolume >= 10 ? appState.audioVolume - 10 : 0);
            else if (x < 148) DeviceAudio::setVolume(std::min(100, int(appState.audioVolume) + 10));
            else DeviceAudio::setMuted(!appState.audioMuted);
            syncAudioSettings();
            DeviceAudio::play(Sound::Confirmation);
            appState.dirtyContent = true;
        } else if (batteryHeader || Rect{34, 182, 252, 22}.contains(x, y)) {
            appState.batteryDetails = false;
            appState.dirtyContent = true;
            DeviceAudio::play(Sound::Touch);
        }
        return;
    }
    if (batteryHeader) {
        appState.batteryDetails = true;
        appState.dirtyContent = true;
        DeviceAudio::play(Sound::Touch);
    } else if (y >= SCREEN_H - TABBAR_H) {
        switchTab(constrain(x / (SCREEN_W / PAGE_COUNT), 0, PAGE_COUNT - 1));
    } else if (y >= CONTENT_Y) {
        int previousTab = activeTab;
        bool accepted = pages[activeTab]->onTouch(x, y, appState, transport);
        // Tab navigation already played its cue in switchTab. Timer-start and
        // confirmation cues take priority over this generic button feedback.
        if (accepted && activeTab == previousTab) DeviceAudio::play(Sound::Touch);
    }
}

void setup() {
    power.begin();
#ifdef BOARD_ES3C28P
    Serial.setRxBufferSize(16384);
    Serial.setTxTimeoutMs(0);
    // The onboard speaker amplifier is active LOW; mute until audio is ready.
    digitalWrite(1, HIGH);
    pinMode(1, OUTPUT);
#endif
    Serial.setTxBufferSize(1024);
    Serial.begin(115200);
    delay(1200);

#ifndef BOARD_ES3C28P
    pinMode(LED_R_PIN, OUTPUT);
    pinMode(LED_G_PIN, OUTPUT);
    pinMode(LED_B_PIN, OUTPUT);
#endif
    setRgbLed(false, false, false);

    // Backlight on
    pinMode(TFT_BL, OUTPUT);
    digitalWrite(TFT_BL, HIGH);

    // Display init (Landscape)
    tft.init();
#ifdef BOARD_ES3C28P
    initIPS(tft);
#endif
    tft.setRotation(1);
#ifdef BOARD_ES3C28P
    tft.writecommand(0x36);
    tft.writedata(0x68);
#endif
    tft.fillScreen(COL_BG);
    canvas.setColorDepth(ESP.getPsramSize() > 0 ? 16 : 8);
    if (!canvas.createSprite(SCREEN_W, SCREEN_H)) {
        // A smaller framebuffer also supports the original ESP32 without PSRAM.
        canvas.setColorDepth(8);
        if (!canvas.createSprite(SCREEN_W, SCREEN_H)) {
            Serial.println("[display] framebuffer allocation failed");
            while (true) delay(1000);
        }
    }
    canvas.fillSprite(COL_BG);
    Serial.printf("[display] buffered rendering: %d-bit, PSRAM=%u bytes\n", canvas.getColorDepth(), ESP.getPsramSize());

#ifdef BOARD_ES3C28P
    // FT6336G capacitive touch init on I2C
    pinMode(TP_RST, OUTPUT);
    digitalWrite(TP_RST, LOW);
    delay(20);
    digitalWrite(TP_RST, HIGH);
    delay(200);
    pinMode(TP_INT, INPUT_PULLUP);
    Wire.begin(TP_SDA, TP_SCL);
    Wire.setClock(100000);
    Wire.setTimeOut(100);
    loadTouchCalibration();
#else
    // Touch init on VSPI
    touchSPI.begin(CYD_TOUCH_CLK, CYD_TOUCH_MISO, CYD_TOUCH_MOSI, CYD_TOUCH_CS);
    ts.begin(touchSPI);
    ts.setRotation(1);
#endif

    appState.initDefaults();
    DeviceAudio::begin();
    syncAudioSettings();
    battery.begin(appState);
    power.restoreTimer(appState);
    transport.begin(handleMessage);
    transport.sendHello();
    Serial.println("[boot] ready: " BOARD_NAME " ble=" BLE_DEVICE_NAME);

    drawHeader(canvas, appState);
    pages[activeTab]->onDraw(canvas, appState);
    drawTabBar(canvas, tabTitles, PAGE_COUNT, activeTab);
    canvas.pushSprite(0, 0);
    appState.dirtyHeader = false;
    appState.dirtyContent = false;

    flashLed(false, false, true, 500);
    DeviceAudio::play(Sound::Startup);
}

void loop() {
    transport.loop();

    // Track transport connection state changes
    bool bleNow = transport.isBleConnected();
    bool usbNow = transport.isUsbConnected();
    if (bleNow != appState.bleConnected || usbNow != appState.usbConnected) {
        if (!(appState.bleConnected || appState.usbConnected) && (bleNow || usbNow)) DeviceAudio::play(Sound::Connected);
        appState.bleConnected = bleNow;
        appState.usbConnected = usbNow;
        appState.dirtyHeader = true;
    }

    // Pomodoro 1-second tick
    unsigned long now = millis();
    for (AgentSummary* agent : {&appState.claude, &appState.codex}) {
        if (agent->usage.available && !agent->usage.stale && now - appState.lastSyncMs >= 120000) {
            agent->usage.stale = true;
            appState.dirtyContent = true;
        }
    }
    battery.tick(appState, now);
    power.tick(appState);
    auto timerResult = Timer::tick(appState.pomo, now);
    if (timerResult.changed) appState.dirtyTimer = true;
    if (timerResult.ended) {
        appState.timerAlert.begin(timerResult.endedMode, timerResult.dayEnded, now);
        playTimerAlert();
        transport.sendPomoEvent("done", appState.pomo.remainingSec, appState.pomo.completedCount);
        appState.dirtyHeader = true; appState.dirtyContent = true;
        flashLed(false, true, false, 1500);
        power.saveTimer(appState);
    }
    if (appState.timerAlert.reminder(now)) playTimerAlert();
    static unsigned lastAlertAge = 0;
    unsigned alertAge = appState.timerAlert.active ? std::min(uint32_t(60), uint32_t(now - appState.timerAlert.started) / 1000) : 0;
    if (alertAge != lastAlertAge) { appState.dirtyTimer = true; lastAlertAge = alertAge; }
    static bool previousRunning = false;
    static uint32_t lastCheckpoint = 0;
    if (previousRunning != appState.pomo.running ||
        (appState.pomo.config.daily && appState.pomo.running && now - lastCheckpoint >= 60000)) {
        power.saveTimer(appState); lastCheckpoint = now;
    }
    previousRunning = appState.pomo.running;

    // Toast expiry
    if (appState.toast.active && now >= appState.toast.expiresAtMs) {
        appState.toast.active = false;
        appState.dirtyContent = true;
    }

    // RGB LED auto-off
    if (ledOffAtMs > 0 && now >= ledOffAtMs) {
        ledOffAtMs = 0;
        setRgbLed(false, false, false);
    }

    // Touch handling
#ifdef BOARD_ES3C28P
    int tx = 0;
    int ty = 0;
    bool touched = readFt6336Touch(tx, ty);
    power.noteTouch(touched);
    if (touched && !wasScreenTouched && now - lastTouchMs > 150) {
        lastTouchMs = now;
        handleScreenTouch(tx, ty);
    }
    wasScreenTouched = touched;
#else
    bool touched = ts.tirqTouched() && ts.touched();
    power.noteTouch(touched);
    if (touched && !wasScreenTouched && (now - lastTouchMs > 150)) {
        TS_Point p = ts.getPoint();
        int tx = map(p.x, TOUCH_MIN_X, TOUCH_MAX_X, 0, SCREEN_W);
        int ty = map(p.y, TOUCH_MIN_Y, TOUCH_MAX_Y, 0, SCREEN_H);
        tx = constrain(tx, 0, SCREEN_W - 1);
        ty = constrain(ty, 0, SCREEN_H - 1);
        lastTouchMs = now;

        handleScreenTouch(tx, ty);
    }
    wasScreenTouched = touched;
#endif

    // The display owns the timer; publish its real state to the Mac UI.
    static bool publishedTimer = false;
    static PomoState lastPublishedTimer;
    const PomoState& pomo = appState.pomo;
    static bool lastAlertActive = false;
    static unsigned lastPublishedAlertAge = 0;
    if (!publishedTimer || appState.timerAlert.active != lastAlertActive || alertAge != lastPublishedAlertAge || pomo.elapsed != lastPublishedTimer.elapsed || pomo.finished != lastPublishedTimer.finished || pomo.mode != lastPublishedTimer.mode ||
        pomo.running != lastPublishedTimer.running || pomo.remainingSec != lastPublishedTimer.remainingSec ||
        pomo.totalSec != lastPublishedTimer.totalSec || pomo.completedCount != lastPublishedTimer.completedCount) {
        sendTimerStatus();
        lastPublishedTimer = pomo;
        lastAlertActive = appState.timerAlert.active; lastPublishedAlertAge = alertAge;
        publishedTimer = true;
    }

    // Compose in RAM, then transfer only finished regions to the display.
    bool redrewHeader = appState.dirtyHeader;
    bool redrewContent = appState.dirtyContent;
    if (appState.dirtyHeader) {
        drawHeader(canvas, appState);
        canvas.pushSprite(0, 0, 0, 0, SCREEN_W, HEADER_H);
        appState.dirtyHeader = false;
    }
    if (appState.dirtyContent) {
        pages[activeTab]->onDraw(canvas, appState);
        if (appState.sleepPrompt) {
            power.draw(canvas);
        } else if (appState.timerAlert.active) {
            drawTimerAlert(canvas, appState);
        } else if (appState.batteryDetails) {
            drawBatteryDetails(canvas, appState);
        } else if (appState.toast.active) {
            drawToast(canvas, appState.toast);
        }
        canvas.pushSprite(0, CONTENT_Y, 0, CONTENT_Y, SCREEN_W, CONTENT_H);
        appState.dirtyContent = false;
    }
    if (appState.dirtyTimer) {
        if (!redrewHeader) {
            drawHeaderTimer(canvas, appState);
            canvas.pushSprite(HEADER_TIMER_X, 0, HEADER_TIMER_X, 0, HEADER_TIMER_W, HEADER_H - 1);
        }
        if (!redrewContent && !appState.sleepPrompt) {
            if (appState.timerAlert.active) {
                drawTimerAlertProgress(canvas, appState);
                canvas.pushSprite(32, 118, 32, 118, 256, 32);
            } else if (!appState.batteryDetails) pages[activeTab]->onTick(canvas, appState, transport);
        }
        appState.dirtyTimer = false;
    }

    delay(10);
}
