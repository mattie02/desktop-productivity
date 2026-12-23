#pragma once

#include "../page.h"
#include "../ui_common.h"

class MacrosPage : public Page {
public:
    const char* title() const override { return "Macros"; }

    void onDraw(TFT_eSprite& tft, const AppState& state) override {
        tft.fillRect(0, CONTENT_Y, SCREEN_W, CONTENT_H, COL_BG);

        const int cols = 2;
        const int rows = 4;
        const int padX = 8;
        const int padY = 6;
        const int btnW = (SCREEN_W - padX * (cols + 1)) / cols;
        const int btnH = (CONTENT_H - padY * (rows + 1)) / rows;

        for (int i = 0; i < MAX_MACROS; i++) {
            int c = i % cols;
            int r = i / cols;
            _btns[i] = {padX + c * (btnW + padX), CONTENT_Y + padY + r * (btnH + padY), btnW, btnH};

            if (i < state.macroCount && state.macros[i].enabled) {
                drawButton(tft, _btns[i], truncateStr(state.macros[i].label, 14),
                           COL_SURFACE2, COL_TEXT, 2, state.macros[i].color);
                tft.fillRect(_btns[i].x + 3, _btns[i].y + 6, 3, _btns[i].h - 12, state.macros[i].color);
            } else {
                drawButton(tft, _btns[i], "---", COL_SURFACE, COL_MUTED, 2, COL_BORDER);
            }
        }
    }

    bool onTouch(int x, int y, AppState& state, TransportManager& transport) override {
        for (int i = 0; i < state.macroCount && i < MAX_MACROS; i++) {
            if (state.macros[i].enabled && _btns[i].contains(x, y)) {
                String idStr = String(state.macros[i].id);
                transport.sendAction("macro", "run", idStr.c_str());

                // Visual flash feedback
                state.toast.active = true;
                state.toast.title = "Macro Triggered";
                state.toast.body = state.macros[i].label;
                state.toast.level = "ok";
                state.toast.expiresAtMs = millis() + 1200;
                state.dirtyContent = true;
                return true;
            }
        }
        return false;
    }

private:
    Rect _btns[MAX_MACROS];
};
