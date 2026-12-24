#pragma once

#include "../page.h"
#include "../ui_common.h"

class SessionsPage : public Page {
public:
    SessionsPage(const char* title, const char* targetKey, uint16_t accent, bool isClaude)
        : _title(title), _targetKey(targetKey), _accent(accent), _isClaude(isClaude) {}

    const char* title() const override { return _title; }

    void onDraw(TFT_eSprite& tft, const AppState& state) override {
        tft.fillRect(0, CONTENT_Y, SCREEN_W, CONTENT_H, COL_BG);

        const AgentSummary& summary = _isClaude ? state.claude : state.codex;

        // Top summary & action bar
        tft.setTextColor(_accent, COL_BG);
        tft.drawString(String(_title), 10, CONTENT_Y + 5, 2);
        tft.setTextColor(COL_MUTED, COL_BG);
        bool showPlan = summary.usage.available;
        if (showPlan) {
            const PlanUsage& plan = summary.usage;
            String five = plan.fiveHourLeft >= 0 ? String(plan.fiveHourLeft) + "%" : "--";
            String week = plan.weeklyLeft >= 0 ? String(plan.weeklyLeft) + "%" : "--";
            tft.setTextColor(plan.stale ? COL_MUTED : _accent, COL_BG);
            tft.drawString("5H " + five + " LEFT / WK " + week + " LEFT", 10, CONTENT_Y + 26, 1);
            tft.setTextColor(COL_MUTED, COL_BG);
            tft.drawString("5H RESET " + plan.fiveHourReset, 10, CONTENT_Y + 38, 1);
            tft.drawString("WK RESET " + plan.weeklyReset, 10, CONTENT_Y + 50, 1);
        } else {
            tft.drawString(String(summary.activeCount) + " ACTIVE / " + formatTokens(summary.tokensToday) + " TOK", 10, CONTENT_Y + 26, 1);
        }

        _newBtn = {216, CONTENT_Y + 4, 48, 24};
        _syncBtn = {268, CONTENT_Y + 4, 44, 24};
        drawButton(tft, _newBtn, "+New", _accent, COL_BG, 2);
        drawButton(tft, _syncBtn, "Sync", COL_SURFACE2, COL_TEXT, 2);

        if (summary.sessionCount == 0) {
            Rect emptyBox = {10, CONTENT_Y + (showPlan ? 64 : 38), SCREEN_W - 20, showPlan ? 108 : 130};
            drawCard(tft, emptyBox);
            tft.setTextColor(COL_MUTED, COL_SURFACE);
            tft.setTextDatum(MC_DATUM);
            tft.drawString("No recent sessions", SCREEN_W / 2, CONTENT_Y + (showPlan ? 112 : 95), 2);
            tft.drawString("Tap Sync or connect Mac", SCREEN_W / 2, CONTENT_Y + (showPlan ? 132 : 115), 2);
            tft.setTextDatum(TL_DATUM);
            return;
        }

        int visible = min(summary.sessionCount, showPlan ? 2 : 3);
        int rowY = CONTENT_Y + (showPlan ? 64 : 40);
        int rowH = 44;
        for (int i = 0; i < visible; i++) {
            const AgentSession& s = summary.sessions[i];
            Rect row = {8, rowY, SCREEN_W - 16, rowH};
            drawCard(tft, row, COL_SURFACE, COL_BORDER);

            // Status dot
            uint16_t stCol = COL_MUTED;
            if (s.status == "active") stCol = COL_GREEN;
            else if (s.status == "waiting") stCol = COL_YELLOW;
            tft.fillCircle(row.x + 12, row.y + 16, 4, stCol);

            // Session name & tokens
            tft.setTextColor(COL_TEXT, COL_SURFACE);
            tft.drawString(truncateStr(s.name, 16), row.x + 22, row.y + 6, 2);
            tft.setTextColor(COL_MUTED, COL_SURFACE);
            String sub = s.status + "  " + formatTokens(s.tokens);
            if (s.extra.length() > 0) sub += " " + truncateStr(s.extra, 8);
            tft.drawString(truncateStr(sub, 26), row.x + 22, row.y + 25, 1);

            // Focus & Stop buttons
            _focusBtns[i] = {row.x + row.w - 102, row.y + 8, 48, 30};
            _stopBtns[i]  = {row.x + row.w - 50, row.y + 8, 44, 30};
            drawButton(tft, _focusBtns[i], "Go", COL_SURFACE2, COL_TEXT, 2);
            drawButton(tft, _stopBtns[i], "Stop", COL_RED, COL_TEXT, 2);

            rowY += rowH + 5;
        }
    }

    bool onTouch(int x, int y, AppState& state, TransportManager& transport) override {
        if (_newBtn.contains(x, y)) {
            transport.sendAction(_targetKey, "new");
            return true;
        }
        if (_syncBtn.contains(x, y)) {
            transport.sendAction("system", "refresh");
            return true;
        }

        const AgentSummary& summary = _isClaude ? state.claude : state.codex;
        int visible = min(summary.sessionCount, summary.usage.available ? 2 : 3);
        for (int i = 0; i < visible; i++) {
            if (_focusBtns[i].contains(x, y)) {
                transport.sendAction(_targetKey, "focus", summary.sessions[i].id.c_str());
                return true;
            }
            if (_stopBtns[i].contains(x, y)) {
                transport.sendAction(_targetKey, "stop", summary.sessions[i].id.c_str());
                return true;
            }
        }
        return false;
    }

private:
    const char* _title;
    const char* _targetKey;
    uint16_t _accent;
    bool _isClaude;

    Rect _newBtn, _syncBtn;
    Rect _focusBtns[3], _stopBtns[3];
};
