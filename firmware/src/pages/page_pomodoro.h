#pragma once

#include "../page.h"
#include "../ui_common.h"

class PomodoroPage : public Page {
public:
    const char* title() const override { return "Pomo"; }

    void onDraw(TFT_eSprite& tft, const AppState& state) override {
        tft.fillRect(0, CONTENT_Y, SCREEN_W, CONTENT_H, COL_BG);

        // Mode selector pills
        _workBtn  = {12, CONTENT_Y + 8, 92, 26};
        _shortBtn = {114, CONTENT_Y + 8, 92, 26};
        _longBtn  = {216, CONTENT_Y + 8, 92, 26};

        drawButton(tft, _workBtn, "Work 25", state.pomo.mode == PomoMode::WORK ? COL_YELLOW : COL_SURFACE, state.pomo.mode == PomoMode::WORK ? COL_BG : COL_TEXT, 2);
        drawButton(tft, _shortBtn, "Break 5", state.pomo.mode == PomoMode::SHORT_BREAK ? COL_GREEN : COL_SURFACE, COL_TEXT, 2);
        drawButton(tft, _longBtn, "Long 15", state.pomo.mode == PomoMode::LONG_BREAK ? COL_GREEN : COL_SURFACE, COL_TEXT, 2);

        // Big timer card
        Rect card = {12, CONTENT_Y + 42, SCREEN_W - 24, 88};
        uint16_t accent = (state.pomo.mode == PomoMode::WORK) ? COL_YELLOW : COL_CODEX;
        drawCard(tft, card, COL_SURFACE, accent);

        drawTimer(tft, state);

        // Controls
        _startBtn = {12, CONTENT_Y + 138, 118, 38};
        _resetBtn = {138, CONTENT_Y + 138, 82, 38};
        _skipBtn  = {228, CONTENT_Y + 138, 80, 38};

        drawButton(tft, _startBtn, state.pomo.running ? "Pause" : "Start",
                   state.pomo.running ? COL_YELLOW : COL_GREEN, state.pomo.running ? COL_BG : COL_TEXT, 2);
        drawButton(tft, _resetBtn, "Reset", COL_SURFACE2, COL_TEXT, 2);
        drawButton(tft, _skipBtn, "Skip (" + String(state.pomo.completedCount) + ")", COL_SURFACE2, COL_MUTED, 2);
    }

    void onTick(TFT_eSprite& tft, AppState& state, TransportManager&) override {
        drawTimer(tft, state);
        // Copy completed pixels; never expose the clear-and-draw sequence.
        tft.pushSprite(28, CONTENT_Y + 52, 28, CONTENT_Y + 52, 264, 56);
        tft.pushSprite(28, CONTENT_Y + 112, 28, CONTENT_Y + 112, 264, 8);
    }

    bool onTouch(int x, int y, AppState& state, TransportManager& transport) override {
        if (_workBtn.contains(x, y)) {
            setMode(state, PomoMode::WORK, 25 * 60);
            transport.sendPomoEvent("reset", state.pomo.remainingSec, state.pomo.completedCount);
            return true;
        }
        if (_shortBtn.contains(x, y)) {
            setMode(state, PomoMode::SHORT_BREAK, 5 * 60);
            transport.sendPomoEvent("reset", state.pomo.remainingSec, state.pomo.completedCount);
            return true;
        }
        if (_longBtn.contains(x, y)) {
            setMode(state, PomoMode::LONG_BREAK, 15 * 60);
            transport.sendPomoEvent("reset", state.pomo.remainingSec, state.pomo.completedCount);
            return true;
        }
        if (_startBtn.contains(x, y)) {
            state.pomo.running = !state.pomo.running;
            state.pomo.lastTickMs = millis();
            transport.sendPomoEvent(state.pomo.running ? "work" : "paused", state.pomo.remainingSec, state.pomo.completedCount);
            state.dirtyHeader = true;
            state.dirtyContent = true;
            return true;
        }
        if (_resetBtn.contains(x, y)) {
            state.pomo.running = false;
            state.pomo.remainingSec = state.pomo.totalSec;
            transport.sendPomoEvent("paused", state.pomo.remainingSec, state.pomo.completedCount);
            state.dirtyHeader = true;
            state.dirtyContent = true;
            return true;
        }
        if (_skipBtn.contains(x, y)) {
            advancePhase(state, transport, false);
            return true;
        }
        return false;
    }

    static void setMode(AppState& state, PomoMode m, int sec) {
        state.pomo.mode = m;
        state.pomo.running = false;
        state.pomo.totalSec = sec;
        state.pomo.remainingSec = sec;
        state.dirtyHeader = true;
        state.dirtyContent = true;
    }

    static void advancePhase(AppState& state, TransportManager& transport, bool completedNaturally) {
        if (state.pomo.mode == PomoMode::WORK) {
            if (completedNaturally) state.pomo.completedCount++;
            bool isLong = (state.pomo.completedCount > 0 && (state.pomo.completedCount % 4 == 0));
            setMode(state, isLong ? PomoMode::LONG_BREAK : PomoMode::SHORT_BREAK, isLong ? 15 * 60 : 5 * 60);
        } else {
            setMode(state, PomoMode::WORK, 25 * 60);
        }
        transport.sendPomoEvent(completedNaturally ? "done" : "skip", state.pomo.remainingSec, state.pomo.completedCount);
    }

private:
    void drawTimer(TFT_eSprite& tft, const AppState& state) {
        tft.fillRect(28, CONTENT_Y + 52, 264, 56, COL_SURFACE);
        drawTapeReel(tft, 50, CONTENT_Y + 76, 13, COL_BORDER);
        drawTapeReel(tft, 270, CONTENT_Y + 76, 13, COL_BORDER);
        tft.setTextColor(COL_TEXT, COL_SURFACE);
        tft.setTextDatum(MC_DATUM);
        tft.drawString(formatTimer(state.pomo.remainingSec), SCREEN_W / 2, CONTENT_Y + 76, 7);
        tft.setTextDatum(TL_DATUM);
        const int barW = 264;
        float pct = state.pomo.totalSec > 0
            ? (float)(state.pomo.totalSec - state.pomo.remainingSec) / state.pomo.totalSec : 0.0f;
        int fillW = (int)(barW * constrain(pct, 0.0f, 1.0f));
        uint16_t accent = state.pomo.mode == PomoMode::WORK ? COL_YELLOW : COL_CODEX;
        drawSegmentMeter(tft, 28, CONTENT_Y + 112, barW, 8, fillW, accent);
    }

    Rect _workBtn, _shortBtn, _longBtn, _startBtn, _resetBtn, _skipBtn;
};
