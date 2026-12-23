#pragma once

#include "../page.h"
#include "../ui_common.h"

class HomePage : public Page {
public:
    using TabSwitchCallback = std::function<void(int tabIndex)>;

    HomePage(TabSwitchCallback onSwitchTab) : _switchTab(onSwitchTab) {}

    const char* title() const override { return "Home"; }

    void onDraw(TFT_eSprite& tft, const AppState& state) override {
        tft.fillRect(0, CONTENT_Y, SCREEN_W, CONTENT_H, COL_BG);

        // Claude Card (top-left)
        _claudeCard = {8, CONTENT_Y + 6, 148, 84};
        drawCard(tft, _claudeCard, COL_SURFACE, COL_CLAUDE);
        tft.fillRect(_claudeCard.x + 2, _claudeCard.y + 6, 4, _claudeCard.h - 12, COL_CLAUDE);
        tft.setTextColor(COL_CLAUDE, COL_SURFACE);
        tft.drawString("A / CLAUDE", _claudeCard.x + 12, _claudeCard.y + 8, 1);
        tft.setTextColor(COL_TEXT, COL_SURFACE);
        tft.drawString(String(state.claude.activeCount), _claudeCard.x + 12, _claudeCard.y + 24, 4);
        tft.setTextColor(COL_MUTED, COL_SURFACE);
        tft.drawString("ACTIVE", _claudeCard.x + 48, _claudeCard.y + 35, 1);
        tft.setTextColor(COL_MUTED, COL_SURFACE);
        tft.drawString("TOK " + formatTokens(state.claude.tokensToday), _claudeCard.x + 12, _claudeCard.y + 59, 2);

        // Codex Card (top-right)
        _codexCard = {164, CONTENT_Y + 6, 148, 84};
        drawCard(tft, _codexCard, COL_SURFACE, COL_CODEX);
        tft.fillRect(_codexCard.x + 2, _codexCard.y + 6, 4, _codexCard.h - 12, COL_CODEX);
        tft.setTextColor(COL_CODEX, COL_SURFACE);
        tft.drawString("B / CODEX", _codexCard.x + 12, _codexCard.y + 8, 1);
        tft.setTextColor(COL_TEXT, COL_SURFACE);
        tft.drawString(String(state.codex.activeCount), _codexCard.x + 12, _codexCard.y + 24, 4);
        tft.setTextColor(COL_MUTED, COL_SURFACE);
        tft.drawString("ACTIVE", _codexCard.x + 48, _codexCard.y + 35, 1);
        tft.setTextColor(COL_MUTED, COL_SURFACE);
        tft.drawString("TOK " + formatTokens(state.codex.tokensToday), _codexCard.x + 12, _codexCard.y + 59, 2);

        // Pomodoro Mini Card (bottom-left)
        _pomoCard = {8, CONTENT_Y + 98, 148, 80};
        drawCard(tft, _pomoCard, COL_SURFACE, COL_BORDER);
        tft.setTextColor(COL_MUTED, COL_SURFACE);
        const char* modeLbl = (state.pomo.mode == PomoMode::WORK) ? "SIDE A / FOCUS" : "SIDE B / BREAK";
        tft.drawString(modeLbl, _pomoCard.x + 10, _pomoCard.y + 8, 1);
        tft.setTextColor(state.pomo.running ? COL_YELLOW : COL_TEXT, COL_SURFACE);
        tft.drawString(formatTimer(state.pomo.remainingSec), _pomoCard.x + 10, _pomoCard.y + 28, 4);
        _pomoToggleBtn = {_pomoCard.x + 92, _pomoCard.y + 32, 48, 30};
        drawButton(tft, _pomoToggleBtn, state.pomo.running ? "II" : ">", state.pomo.running ? COL_YELLOW : COL_GREEN, state.pomo.running ? COL_BG : COL_TEXT, 2);
        tft.drawFastHLine(_pomoCard.x + 24, _pomoCard.y + 70, 35, COL_BORDER);
        drawTapeReel(tft, _pomoCard.x + 20, _pomoCard.y + 70, 6, COL_CLAUDE);
        drawTapeReel(tft, _pomoCard.x + 63, _pomoCard.y + 70, 6, COL_CLAUDE);

        // Quick Actions Card (bottom-right)
        _syncCard = {164, CONTENT_Y + 98, 148, 80};
        drawCard(tft, _syncCard, COL_SURFACE, COL_BORDER);
        tft.setTextColor(COL_MUTED, COL_SURFACE);
        tft.drawString("SYSTEM / CONTROL", _syncCard.x + 10, _syncCard.y + 8, 1);
        _syncBtn = {_syncCard.x + 10, _syncCard.y + 32, 60, 34};
        drawButton(tft, _syncBtn, "Sync", COL_SURFACE2, COL_TEXT, 2);
        _macroBtn = {_syncCard.x + 76, _syncCard.y + 32, 62, 34};
        drawButton(tft, _macroBtn, "Keys", COL_GREEN, COL_TEXT, 2);
        tft.setTextColor(COL_MUTED, COL_SURFACE);
        tft.drawString("BOOT 2s = SLEEP", _syncCard.x + 10, _syncCard.y + 70, 1);
    }

    bool onTouch(int x, int y, AppState& state, TransportManager& transport) override {
        if (_claudeCard.contains(x, y)) {
            if (_switchTab) _switchTab(1);
            return true;
        }
        if (_codexCard.contains(x, y)) {
            if (_switchTab) _switchTab(2);
            return true;
        }
        if (_pomoToggleBtn.contains(x, y)) {
            state.pomo.running = !state.pomo.running;
            state.pomo.lastTickMs = millis();
            transport.sendPomoEvent(state.pomo.running ? "work" : "paused", state.pomo.remainingSec, state.pomo.completedCount);
            state.dirtyHeader = true;
            state.dirtyContent = true;
            return true;
        }
        if (_pomoCard.contains(x, y)) {
            if (_switchTab) _switchTab(3);
            return true;
        }
        if (_syncBtn.contains(x, y)) {
            transport.sendAction("system", "refresh");
            return true;
        }
        if (_macroBtn.contains(x, y)) {
            if (_switchTab) _switchTab(4);
            return true;
        }
        return false;
    }

    void onTick(TFT_eSprite& tft, AppState& state, TransportManager&) override {
        const int x = _pomoCard.x + 10;
        const int y = _pomoCard.y + 28;
        tft.fillRect(x, y, 80, 30, COL_SURFACE);
        tft.setTextColor(state.pomo.running ? COL_YELLOW : COL_TEXT, COL_SURFACE);
        tft.drawString(formatTimer(state.pomo.remainingSec), x, y, 4);
        tft.pushSprite(x, y, x, y, 80, 30);
    }

private:
    TabSwitchCallback _switchTab;
    Rect _claudeCard, _codexCard, _pomoCard, _pomoToggleBtn, _syncCard, _syncBtn, _macroBtn;
};
