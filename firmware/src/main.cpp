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

constexpr int PAGE_COUNT = 5;
int activeTab = 0;
unsigned long lastTouchMs = 0;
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
    transport.sendJson(doc);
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
        transport.sendJson(ack);
        sendTimerStatus();
    } else if (strcmp(type, "ping") == 0) {
        transport.sendHello();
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
    } else if (strcmp(type, "pomo_sync") == 0) {
        const char* cmd = doc["cmd"] | "";
        if (strcmp(cmd, "start") == 0) {
            appState.pomo.running = true;
            appState.pomo.lastTickMs = millis();
        } else if (strcmp(cmd, "pause") == 0) {
            appState.pomo.running = false;
        } else if (strcmp(cmd, "reset") == 0) {
            appState.pomo.running = false;
            appState.pomo.remainingSec = appState.pomo.totalSec;
        } else if (strcmp(cmd, "skip") == 0) {
            PomodoroPage::advancePhase(appState, transport, false);
        }
        appState.dirtyHeader = true;
        appState.dirtyContent = true;
    }
}

void switchTab(int idx) {
    if (idx < 0 || idx >= PAGE_COUNT || idx == activeTab) return;
    activeTab = idx;
    pages[activeTab]->onEnter(appState);
    drawTabBar(canvas, tabTitles, PAGE_COUNT, activeTab);
    canvas.pushSprite(0, SCREEN_H - TABBAR_H, 0, SCREEN_H - TABBAR_H, SCREEN_W, TABBAR_H);
    appState.dirtyContent = true;
}

void setup() {
    power.begin();
#ifdef BOARD_ES3C28P
    Serial.setRxBufferSize(16384);
    Serial.setTxBufferSize(1024);
    // The onboard speaker amplifier is active LOW; keep it muted.
    digitalWrite(1, HIGH);
    pinMode(1, OUTPUT);
#endif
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
    canvas.setColorDepth(16);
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
}

void loop() {
    transport.loop();

    // Track transport connection state changes
    bool bleNow = transport.isBleConnected();
    bool usbNow = transport.isUsbConnected();
    if (bleNow != appState.bleConnected || usbNow != appState.usbConnected) {
        appState.bleConnected = bleNow;
        appState.usbConnected = usbNow;
        appState.dirtyHeader = true;
    }

    // Pomodoro 1-second tick
    unsigned long now = millis();
    power.tick(appState);
    if (appState.pomo.running && (now - appState.pomo.lastTickMs >= 1000)) {
        appState.pomo.lastTickMs += 1000;
        if (appState.pomo.remainingSec > 0) {
            appState.pomo.remainingSec--;
            appState.dirtyTimer = true;
        }
        if (appState.pomo.remainingSec <= 0) {
            PomodoroPage::advancePhase(appState, transport, true);
            appState.toast.active = true;
            appState.toast.title = "Pomodoro";
            appState.toast.body = (appState.pomo.mode == PomoMode::WORK) ? "Break over! Back to work" : "Work done! Take a break";
            appState.toast.level = "ok";
            appState.toast.expiresAtMs = now + 4000;
            flashLed(false, true, false, 1500);
        }
    }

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
    if (now - lastTouchMs > 220) {
        int tx = 0;
        int ty = 0;
        bool touched = readFt6336Touch(tx, ty);
        power.noteTouch(touched);
        if (touched) {
            lastTouchMs = now;
            if (appState.sleepPrompt) {
                power.touch(tx, ty, appState, tft, transport);
            } else if (ty >= SCREEN_H - TABBAR_H) {
                int tabIdx = tx / (SCREEN_W / PAGE_COUNT);
                switchTab(constrain(tabIdx, 0, PAGE_COUNT - 1));
            } else if (ty >= CONTENT_Y) {
                pages[activeTab]->onTouch(tx, ty, appState, transport);
            }
        }
    }
#else
    bool touched = ts.tirqTouched() && ts.touched();
    power.noteTouch(touched);
    if (touched && (now - lastTouchMs > 220)) {
        TS_Point p = ts.getPoint();
        int tx = map(p.x, TOUCH_MIN_X, TOUCH_MAX_X, 0, SCREEN_W);
        int ty = map(p.y, TOUCH_MIN_Y, TOUCH_MAX_Y, 0, SCREEN_H);
        tx = constrain(tx, 0, SCREEN_W - 1);
        ty = constrain(ty, 0, SCREEN_H - 1);
        lastTouchMs = now;

        if (appState.sleepPrompt) {
            power.touch(tx, ty, appState, tft, transport);
        } else if (ty >= SCREEN_H - TABBAR_H) {
            int tabIdx = tx / (SCREEN_W / PAGE_COUNT);
            switchTab(constrain(tabIdx, 0, PAGE_COUNT - 1));
        } else if (ty >= CONTENT_Y) {
            pages[activeTab]->onTouch(tx, ty, appState, transport);
        }
    }
#endif

    // The display owns the timer; publish its real state to the Mac UI.
    static bool publishedTimer = false;
    static PomoState lastPublishedTimer;
    const PomoState& pomo = appState.pomo;
    if (!publishedTimer || pomo.mode != lastPublishedTimer.mode ||
        pomo.running != lastPublishedTimer.running || pomo.remainingSec != lastPublishedTimer.remainingSec ||
        pomo.totalSec != lastPublishedTimer.totalSec || pomo.completedCount != lastPublishedTimer.completedCount) {
        sendTimerStatus();
        lastPublishedTimer = pomo;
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
        } else if (appState.toast.active) {
            drawToast(canvas, appState.toast);
        }
        canvas.pushSprite(0, CONTENT_Y, 0, CONTENT_Y, SCREEN_W, CONTENT_H);
        appState.dirtyContent = false;
    }
    if (appState.dirtyTimer) {
        if (!redrewHeader) {
            drawHeaderTimer(canvas, appState);
            canvas.pushSprite(184, 0, 184, 0, 65, HEADER_H - 1);
        }
        if (!redrewContent && !appState.sleepPrompt) pages[activeTab]->onTick(canvas, appState, transport);
        appState.dirtyTimer = false;
    }

    delay(10);
}
