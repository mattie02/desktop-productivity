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

inline void drawCard(TFT_eSPI& tft, Rect r, uint16_t bg = COL_SURFACE, uint16_t border = COL_BORDER) {
    tft.fillRoundRect(r.x, r.y, r.w, r.h, 6, bg);
    tft.drawRoundRect(r.x, r.y, r.w, r.h, 6, border);
}

inline void drawButton(TFT_eSPI& tft, Rect r, const String& label, uint16_t bg, uint16_t fg = COL_TEXT, uint8_t font = 2, uint16_t border = COL_BORDER) {
    tft.fillRoundRect(r.x, r.y, r.w, r.h, 5, bg);
    if (border != bg) {
        tft.drawRoundRect(r.x, r.y, r.w, r.h, 5, border);
    }
    tft.setTextColor(fg, bg);
    tft.setTextDatum(MC_DATUM);
    tft.drawString(label, r.x + r.w / 2, r.y + r.h / 2, font);
    tft.setTextDatum(TL_DATUM);
}

inline void drawHeader(TFT_eSPI& tft, const AppState& state) {
    tft.fillRect(0, 0, SCREEN_W, HEADER_H, COL_SURFACE2);
    tft.drawFastHLine(0, HEADER_H - 1, SCREEN_W, COL_BORDER);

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
    tft.drawString(connTxt, 21, 5, 2);

    // Mini Claude & Codex active badges
    char agentBuf[24];
    snprintf(agentBuf, sizeof(agentBuf), "C:%d  X:%d", state.claude.activeCount, state.codex.activeCount);
    tft.setTextColor(COL_MUTED, COL_SURFACE2);
    tft.drawString(agentBuf, 82, 5, 2);

    // Mini Pomodoro if running
    if (state.pomo.running) {
        uint16_t pCol = (state.pomo.mode == PomoMode::WORK) ? COL_RED : COL_GREEN;
        tft.setTextColor(pCol, COL_SURFACE2);
        tft.drawString(formatTimer(state.pomo.remainingSec), 188, 5, 2);
    }

    // Time on right
    tft.setTextColor(COL_TEXT, COL_SURFACE2);
    tft.setTextDatum(MR_DATUM);
    tft.drawString(state.timeStr, SCREEN_W - 8, HEADER_H / 2, 2);
    tft.setTextDatum(TL_DATUM);
}

inline void drawTabBar(TFT_eSPI& tft, const char* titles[], int count, int activeIdx) {
    int y = SCREEN_H - TABBAR_H;
    tft.fillRect(0, y, SCREEN_W, TABBAR_H, COL_SURFACE2);
    tft.drawFastHLine(0, y, SCREEN_W, COL_BORDER);

    int tabW = SCREEN_W / count;
    for (int i = 0; i < count; i++) {
        int tx = i * tabW;
        bool active = (i == activeIdx);
        uint16_t bg = active ? COL_SURFACE : COL_SURFACE2;
        uint16_t fg = active ? COL_TEXT : COL_MUTED;
        if (active) {
            tft.fillRect(tx + 2, y + 2, tabW - 4, TABBAR_H - 4, bg);
            tft.fillRect(tx + 6, y + 2, tabW - 12, 2, COL_CODEX);
        }
        tft.setTextColor(fg, bg);
        tft.setTextDatum(MC_DATUM);
        tft.drawString(titles[i], tx + tabW / 2, y + TABBAR_H / 2 + 1, 2);
    }
    tft.setTextDatum(TL_DATUM);
}

inline void drawToast(TFT_eSPI& tft, const ToastState& toast) {
    if (!toast.active) return;
    Rect r = {20, CONTENT_Y + 8, SCREEN_W - 40, 44};
    uint16_t accent = COL_CODEX;
    if (toast.level == "warn") accent = COL_YELLOW;
    else if (toast.level == "error") accent = COL_RED;
    else if (toast.level == "ok") accent = COL_GREEN;

    tft.fillRoundRect(r.x, r.y, r.w, r.h, 6, COL_SURFACE2);
    tft.drawRoundRect(r.x, r.y, r.w, r.h, 6, accent);
    tft.fillRect(r.x + 2, r.y + 4, 4, r.h - 8, accent);

    tft.setTextColor(COL_TEXT, COL_SURFACE2);
    tft.drawString(truncateStr(toast.title, 26), r.x + 12, r.y + 5, 2);
    tft.setTextColor(COL_MUTED, COL_SURFACE2);
    tft.drawString(truncateStr(toast.body, 34), r.x + 12, r.y + 23, 2);
}
