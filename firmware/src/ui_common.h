#pragma once

#include <TFT_eSPI.h>
#include "config.h"
#include "state.h"

struct Rect {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;

    bool contains(int px, int py) const {
        return px >= x && px < (x + w) && py >= y && py < (y + h);
    }
};

inline String formatTokens(uint32_t t) {
    if (t >= 1000000) {
        return String(t / 1000000.0f, 1) + "M";
    }
    if (t >= 1000) {
        return String(t / 1000.0f, 1) + "k";
    }
    return String(t);
}

inline String formatTimer(int sec) {
    if (sec < 0) sec = 0;
    int m = sec / 60;
    int s = sec % 60;
    char buf[8];
    snprintf(buf, sizeof(buf), "%02d:%02d", m, s);
    return String(buf);
}

inline String truncateStr(const String& s, int maxLen) {
    if ((int)s.length() <= maxLen) return s;
    return s.substring(0, maxLen - 2) + "..";
}

inline void drawCard(TFT_eSprite& tft, Rect r, uint16_t bg = COL_SURFACE, uint16_t border = COL_BORDER) {
    tft.fillRect(r.x, r.y, r.w, r.h, bg);
    tft.drawRect(r.x, r.y, r.w, r.h, border);
    tft.drawFastHLine(r.x + 2, r.y + 2, 16, COL_TEXT);
    tft.drawFastHLine(r.x + r.w - 18, r.y + r.h - 3, 16, border);
}

inline void drawButton(TFT_eSprite& tft, Rect r, const String& label, uint16_t bg, uint16_t fg = COL_TEXT, uint8_t font = 2, uint16_t border = COL_BORDER) {
    const int cut = 5;
    tft.fillRect(r.x, r.y, r.w - cut, r.h, bg);
    tft.fillRect(r.x, r.y, r.w, r.h - cut, bg);
    tft.fillTriangle(r.x + r.w - cut - 1, r.y + r.h - cut - 1,
                     r.x + r.w - 1, r.y + r.h - cut - 1,
                     r.x + r.w - cut - 1, r.y + r.h - 1, bg);
    tft.drawFastHLine(r.x, r.y, r.w, border);
    tft.drawFastVLine(r.x, r.y, r.h, border);
    tft.drawFastHLine(r.x, r.y + r.h - 1, r.w - cut, border);
    tft.drawFastVLine(r.x + r.w - 1, r.y, r.h - cut, border);
    tft.drawLine(r.x + r.w - cut - 1, r.y + r.h - 1, r.x + r.w - 1, r.y + r.h - cut - 1, border);
    tft.drawFastHLine(r.x + 2, r.y + 2, r.w - 5, COL_MUTED);
    String legend = label;
    legend.toUpperCase();
    tft.setTextColor(fg, bg);
    tft.setTextDatum(MC_DATUM);
    tft.drawString(legend, r.x + r.w / 2, r.y + r.h / 2, font);
    tft.setTextDatum(TL_DATUM);
}

inline void drawTimerAlertProgress(TFT_eSprite& tft, const AppState& state) {
    tft.fillRect(32, 118, 256, 32, COL_SURFACE2);
    tft.setTextColor(COL_TEXT, COL_SURFACE2);
    tft.drawString(state.pomo.finished ? "Timer stopped" : String(state.pomo.mode == PomoMode::WORK ? "Focus " : "Break ") + formatTimer(state.pomo.remainingSec) + (state.pomo.running ? " RUNNING" : " PAUSED"), 36, 118, 2);
    unsigned age = std::min(uint32_t(60), uint32_t(millis() - state.timerAlert.started) / 1000);
    tft.setTextColor(COL_MUTED, COL_SURFACE2);
    tft.drawString(age < 60 ? "Reminders stop in " + String(60 - age) + "s" : "Reminders finished", 36, 140, 1);
}

inline void drawTimerAlert(TFT_eSprite& tft, const AppState& state) {
    drawCard(tft, {16, 42, 288, 154}, COL_SURFACE2, COL_YELLOW);
    tft.setTextColor(COL_YELLOW, COL_SURFACE2);
    tft.drawString(state.timerAlert.dayEnded ? "DAY COMPLETE" : state.timerAlert.mode == PomoMode::WORK ? "FOCUS COMPLETE" : "BREAK COMPLETE", 36, 56, 2);
    tft.setTextColor(COL_MUTED, COL_SURFACE2);
    tft.drawString(state.pomo.running ? "Next phase continues behind this alert." : "Dismiss when ready to continue.", 36, 91, 1);
    drawTimerAlertProgress(tft, state);
    drawButton(tft, {36, 158, 248, 30}, "Dismiss", COL_GREEN, COL_TEXT, 2);
}

inline void drawTapeReel(TFT_eSprite& tft, int x, int y, int radius, uint16_t color) {
    tft.drawCircle(x, y, radius, color);
    tft.drawCircle(x, y, radius - 3, COL_BORDER);
    tft.drawLine(x - radius + 3, y, x + radius - 3, y, color);
    tft.drawLine(x, y - radius + 3, x, y + radius - 3, color);
    tft.fillCircle(x, y, 3, COL_SURFACE);
    tft.drawCircle(x, y, 3, color);
}

inline void drawSegmentMeter(TFT_eSprite& tft, int x, int y, int width, int height, int filled, uint16_t color) {
    tft.fillRect(x, y, width, height, COL_SURFACE);
    for (int offset = 0; offset < width; offset += 8) {
        int segmentWidth = min(6, width - offset);
        tft.fillRect(x + offset, y, segmentWidth, height, COL_SURFACE2);
        int lit = constrain(filled - offset, 0, segmentWidth);
        if (lit > 0) tft.fillRect(x + offset, y, lit, height, color);
    }
}

inline void drawHeaderTimer(TFT_eSprite& tft, const AppState& state) {
    tft.fillRect(HEADER_TIMER_X, 0, HEADER_TIMER_W, HEADER_H - 1, COL_SURFACE2);
    if (state.pomo.running) {
        uint16_t pCol = (state.pomo.mode == PomoMode::WORK) ? COL_YELLOW : COL_CODEX;
        tft.setTextColor(pCol, COL_SURFACE2);
        tft.drawString(formatTimer(state.pomo.remainingSec), HEADER_TIMER_X + 4, 5, 2);
    }
}

inline void drawBattery(TFT_eSprite& tft, const BatteryState& battery) {
    if (!battery.supported) return;
    uint16_t color = battery.percent < 0 ? COL_MUTED : battery.percent <= 15 ? COL_YELLOW : COL_TEXT;
    tft.drawFastVLine(HEADER_BATTERY_X - 2, 4, 15, COL_BORDER);
    tft.drawRect(255, 8, 15, 9, color);
    tft.fillRect(270, 10, 2, 5, color);
    if (battery.percent >= 0) {
        int filled = (battery.percent * 11 + 50) / 100;
        if (filled > 0) tft.fillRect(257, 10, filled, 5, color);
    }
    tft.setTextColor(color, COL_SURFACE2);
    String label = battery.percent >= 0 ? "~" + String(battery.percent) + "%" : "--%";
    tft.drawString(label, 276, 9, 1);
    if (battery.usbHostDetected) {
        // Plug silhouette (not a charging bolt).
        tft.fillRect(310, 9, 7, 6, COL_CODEX);
        tft.drawFastVLine(311, 6, 3, COL_CODEX);
        tft.drawFastVLine(315, 6, 3, COL_CODEX);
        tft.drawFastVLine(313, 15, 4, COL_CODEX);
    }
}

inline void drawBatteryDetails(TFT_eSprite& tft, const AppState& state) {
    const BatteryState& battery = state.battery;
    drawCard(tft, {20, 28, 280, 180}, COL_SURFACE2, COL_TEXT);
    tft.setTextColor(COL_TEXT, COL_SURFACE2);
    tft.drawString("POWER / SOUND", 34, 36, 2);
    String percentage = battery.percent >= 0 ? "~" + String(battery.percent) + "%" : "Unknown";
    tft.drawString(percentage, 34, 58, 4);
    tft.setTextColor(COL_CODEX, COL_SURFACE2);
    tft.drawString(String(battery.volts, 2) + " V", 174, 65, 2);
    tft.setTextColor(COL_MUTED, COL_SURFACE2);
    tft.drawString("Voltage estimate. Charger status not wired.", 34, 92, 1);
    tft.setTextColor(COL_YELLOW, COL_SURFACE2);
    tft.drawString("CHARGING: NOT AVAILABLE", 34, 106, 1);
    tft.setTextColor(COL_MUTED, COL_SURFACE2);
    tft.drawString(battery.usbHostDetected ? "USB HOST: DETECTED" : "USB HOST: NOT DETECTED", 34, 120, 1);
    tft.drawString(state.audioSupported ? "SOUND / " + String(state.audioVolume) + "%" : "SOUND UNAVAILABLE", 34, 135, 1);
    if (state.audioSupported) {
        drawButton(tft, {34, 148, 50, 27}, "-", COL_SURFACE, COL_TEXT, 2);
        drawButton(tft, {92, 148, 50, 27}, "+", COL_SURFACE, COL_TEXT, 2);
        drawButton(tft, {150, 148, 136, 27}, state.audioMuted ? "Unmute" : "Mute", COL_SURFACE, COL_TEXT, 2);
    }
    drawButton(tft, {34, 182, 252, 22}, "Close", COL_GREEN, COL_TEXT, 2);
}

inline void drawHeader(TFT_eSprite& tft, const AppState& state) {
    tft.fillRect(0, 0, SCREEN_W, HEADER_H, COL_SURFACE2);
    tft.drawFastHLine(0, HEADER_H - 1, SCREEN_W, COL_TEXT);
    tft.fillRect(0, 0, 3, HEADER_H - 1, COL_YELLOW);

    // Connection pill
    uint16_t connCol = COL_RED;
    const char* connTxt = "OFFLINE";
    if (state.bleConnected) {
        connCol = COL_CODEX;
        connTxt = "BLE";
    } else if (state.usbConnected) {
        connCol = COL_GREEN;
        connTxt = "USB";
    }
    tft.fillCircle(12, HEADER_H / 2, 4, connCol);
    tft.setTextColor(COL_TEXT, COL_SURFACE2);
    tft.drawString(connTxt, 21, 9, 1);

    // Mini Claude & Codex active badges
    char agentBuf[24];
    snprintf(agentBuf, sizeof(agentBuf), "C:%d X:%d", state.claude.activeCount, state.codex.activeCount);
    tft.setTextColor(COL_MUTED, COL_SURFACE2);
    tft.drawString(agentBuf, 68, 9, 1);

    drawHeaderTimer(tft, state);

    // Time on right
    tft.setTextColor(COL_TEXT, COL_SURFACE2);
    tft.setTextDatum(MR_DATUM);
    tft.drawString(state.timeStr, state.battery.supported ? 245 : SCREEN_W - 8, HEADER_H / 2, 2);
    tft.setTextDatum(TL_DATUM);
    drawBattery(tft, state.battery);
}

inline void drawTabBar(TFT_eSprite& tft, const char* titles[], int count, int activeIdx) {
    int y = SCREEN_H - TABBAR_H;
    tft.fillRect(0, y, SCREEN_W, TABBAR_H, COL_SURFACE2);
    tft.drawFastHLine(0, y, SCREEN_W, COL_BORDER);

    int tabW = SCREEN_W / count;
    for (int i = 0; i < count; i++) {
        int tx = i * tabW;
        bool active = (i == activeIdx);
        uint16_t bg = active ? COL_TEXT : COL_SURFACE2;
        uint16_t fg = active ? COL_BG : COL_MUTED;
        if (active) {
            tft.fillRect(tx + 2, y + 2, tabW - 4, TABBAR_H - 4, bg);
            tft.fillRect(tx + 6, y + 2, tabW - 12, 2, COL_RED);
        }
        tft.setTextColor(fg, bg);
        tft.setTextDatum(MC_DATUM);
        tft.drawString(titles[i], tx + tabW / 2, y + TABBAR_H / 2 + 1, 2);
    }
    tft.setTextDatum(TL_DATUM);
}

inline void drawToast(TFT_eSprite& tft, const ToastState& toast) {
    if (!toast.active) return;
    Rect r = {20, CONTENT_Y + 8, SCREEN_W - 40, 44};
    uint16_t accent = COL_CODEX;
    if (toast.level == "warn") accent = COL_YELLOW;
    else if (toast.level == "error") accent = COL_RED;
    else if (toast.level == "ok") accent = COL_GREEN;

    tft.fillRect(r.x, r.y, r.w, r.h, COL_SURFACE2);
    tft.drawRect(r.x, r.y, r.w, r.h, accent);
    tft.fillRect(r.x + 2, r.y + 4, 4, r.h - 8, accent);

    tft.setTextColor(COL_TEXT, COL_SURFACE2);
    tft.drawString(truncateStr(toast.title, 26), r.x + 12, r.y + 5, 2);
    tft.setTextColor(COL_MUTED, COL_SURFACE2);
    tft.drawString(truncateStr(toast.body, 34), r.x + 12, r.y + 23, 2);
}
