#pragma once

#include <Arduino.h>
#include "timer_engine.h"

constexpr int MAX_SESSIONS = 4;
constexpr int MAX_MACROS = 8;

struct AgentSession {
    String id;
    String name;
    String status; // "active", "idle", "waiting"
    uint32_t tokens = 0;
    uint32_t pid = 0;
    String extra;  // model or branch
};

struct PlanUsage {
    bool available = false;
    bool stale = false;
    int fiveHourLeft = -1;
    int weeklyLeft = -1;
    String fiveHourReset;
    String weeklyReset;
    String checkedAt;
    String status;
};

struct AgentSummary {
    int activeCount = 0;
    uint32_t tokensToday = 0;
    int sessionCount = 0;
    AgentSession sessions[MAX_SESSIONS];
    PlanUsage usage;
};

struct MacroButton {
    int id = 0;
    String label;
    uint16_t color = 0x3C5F;
    bool enabled = false;
};

using PomoState = Timer::State;

struct ToastState {
    bool active = false;
    String title;
    String body;
    String level;
    unsigned long expiresAtMs = 0;
};

struct BatteryState {
    bool supported = false;
    float volts = 0;
    int percent = -1;
    bool usbHostDetected = false;
};

struct AppState {
    bool audioSupported = false;
    bool audioMuted = false;
    uint8_t audioVolume = 40;
    bool bleConnected = false;
    bool usbConnected = false;
    String timeStr = "--:--";
    unsigned long lastSyncMs = 0;

    AgentSummary claude;
    AgentSummary codex;

    MacroButton macros[MAX_MACROS];
    int macroCount = 0;

    PomoState pomo;
    Timer::Alert timerAlert;
    ToastState toast;
    BatteryState battery;

    bool dirtyHeader = true;
    bool dirtyContent = true;
    bool dirtyTimer = false;
    bool sleepPrompt = false;
    bool batteryDetails = false;

    void initDefaults() {
        const char* defaultLabels[4] = {"Terminal", "New Claude", "New Codex", "Lock Mac"};
        const uint16_t defaultColors[4] = {0x3C5F, 0xEA64, 0x2668, 0x9B5F};
        macroCount = 4;
        for (int i = 0; i < 4; i++) {
            macros[i].id = i;
            macros[i].label = defaultLabels[i];
            macros[i].color = defaultColors[i];
            macros[i].enabled = true;
        }
    }
};
