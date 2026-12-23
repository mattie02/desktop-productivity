#pragma once

#include <TFT_eSPI.h>
#include "state.h"
#include "transport.h"

class Page {
public:
    virtual ~Page() = default;
    virtual const char* title() const = 0;
    virtual void onEnter(AppState& state) {}
    virtual void onDraw(TFT_eSprite& tft, const AppState& state) = 0;
    virtual void onTick(TFT_eSprite& tft, AppState& state, TransportManager& transport) {}
    virtual bool onTouch(int x, int y, AppState& state, TransportManager& transport) = 0;
};
