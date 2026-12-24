#pragma once

#include "../page.h"
#include "../ui_common.h"
#include "../sound.h"

class PomodoroPage : public Page {
public:
    const char* title() const override { return "Pomo"; }

    void onDraw(TFT_eSprite& tft, const AppState& state) override {
        tft.fillRect(0, CONTENT_Y, SCREEN_W, CONTENT_H, COL_BG);

        // Mode selector pills
        _workBtn  = {12, CONTENT_Y + 8, 92, 26};
        _shortBtn = {114, CONTENT_Y + 8, 92, 26};
        _longBtn  = {216, CONTENT_Y + 8, 92, 26};

        if (state.pomo.config.daily) { drawDayLine(tft, state); } else {
        drawButton(tft, _workBtn, "Work " + String(state.pomo.config.focus / 60), state.pomo.mode == PomoMode::WORK ? COL_YELLOW : COL_SURFACE, state.pomo.mode == PomoMode::WORK ? COL_BG : COL_TEXT, 2);
        drawButton(tft, _shortBtn, "Break " + String(state.pomo.config.breaks[0] / 60), state.pomo.mode == PomoMode::SHORT_BREAK ? COL_GREEN : COL_SURFACE, COL_TEXT, 2);
        drawButton(tft, _longBtn, "Long " + String(state.pomo.config.breaks[2] / 60), state.pomo.mode == PomoMode::LONG_BREAK ? COL_GREEN : COL_SURFACE, COL_TEXT, 2);

        }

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
        if (state.pomo.config.daily) {
            drawDayLine(tft, state);
            tft.pushSprite(12, CONTENT_Y + 8, 12, CONTENT_Y + 8, 296, 26);
        }
        // Copy completed pixels; never expose the clear-and-draw sequence.
        tft.pushSprite(28, CONTENT_Y + 52, 28, CONTENT_Y + 52, 264, 56);
        tft.pushSprite(28, CONTENT_Y + 112, 28, CONTENT_Y + 112, 264, 8);
    }

    bool onTouch(int x, int y, AppState& state, TransportManager& transport) override {
        if (!state.pomo.config.daily && _workBtn.contains(x, y)) {
            setMode(state, PomoMode::WORK, state.pomo.config.focus);
            transport.sendPomoEvent("reset", state.pomo.remainingSec, state.pomo.completedCount);
            return true;
        }
        if (!state.pomo.config.daily && _shortBtn.contains(x, y)) {
            setMode(state, PomoMode::SHORT_BREAK, state.pomo.config.breaks[0]);
            transport.sendPomoEvent("reset", state.pomo.remainingSec, state.pomo.completedCount);
            return true;
        }
        if (!state.pomo.config.daily && _longBtn.contains(x, y)) {
            setMode(state, PomoMode::LONG_BREAK, state.pomo.config.breaks[2]);
            transport.sendPomoEvent("reset", state.pomo.remainingSec, state.pomo.completedCount);
            return true;
        }
        if (_startBtn.contains(x, y)) {
            if (state.pomo.running) state.pomo.running = false;
            else Timer::start(state.pomo, millis());
            if (state.pomo.running) DeviceAudio::play(Sound::TimerStart);
            state.pomo.lastTickMs = millis();
            transport.sendPomoEvent(state.pomo.running ? "work" : "paused", state.pomo.remainingSec, state.pomo.completedCount);
            state.dirtyHeader = true;
            state.dirtyContent = true;
            return true;
        }
        if (_resetBtn.contains(x, y)) {
            Timer::reset(state.pomo);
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
        state.pomo.phase = m == PomoMode::WORK ? 0 : m == PomoMode::SHORT_BREAK ? 1 : 5;
        state.pomo.finished = false;
        state.pomo.running = false;
        state.pomo.totalSec = sec;
        state.pomo.remainingSec = sec;
        state.dirtyHeader = true;
        state.dirtyContent = true;
    }

    static void advancePhase(AppState& state, TransportManager& transport, bool completedNaturally) {
        Timer::advance(state.pomo, completedNaturally);
        state.dirtyHeader = true; state.dirtyContent = true;
        transport.sendPomoEvent(completedNaturally ? "done" : "skip", state.pomo.remainingSec, state.pomo.completedCount);
    }

private:
    void drawDayLine(TFT_eSprite& tft, const AppState& state) {
        tft.fillRect(12, CONTENT_Y + 8, 296, 26, COL_BG);
        tft.setTextColor(COL_CODEX, COL_BG);
        auto elapsed = state.pomo.elapsed / 60;
        auto target = state.pomo.config.day_seconds / 60;
        char text[48];
        snprintf(text, sizeof(text), "DAY %02u:%02u / %02u:%02u  STEP %u", unsigned(elapsed / 60), unsigned(elapsed % 60), unsigned(target / 60), unsigned(target % 60), state.pomo.phase + 1);
        tft.drawString(text, 12, CONTENT_Y + 14, 1);
    }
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
