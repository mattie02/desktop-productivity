#pragma once

#include <Arduino.h>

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

struct AgentSummary {
    int activeCount = 0;
    uint32_t tokensToday = 0;
    int sessionCount = 0;
    AgentSession sessions[MAX_SESSIONS];
};

struct MacroButton {
    int id = 0;
    String label;
    uint16_t color = 0x3C5F;
    bool enabled = false;
};

enum class PomoMode : uint8_t {
    WORK = 0,
    SHORT_BREAK = 1,
    LONG_BREAK = 2
};

struct PomoState {
    PomoMode mode = PomoMode::WORK;
    bool running = false;
    int remainingSec = 25 * 60;
    int totalSec = 25 * 60;
    int completedCount = 0;
    unsigned long lastTickMs = 0;
};

struct ToastState {
    bool active = false;
    String title;
    String body;
    String level;
    unsigned long expiresAtMs = 0;
};

struct AppState {
    bool bleConnected = false;
    bool usbConnected = false;
    String timeStr = "--:--";
    unsigned long lastSyncMs = 0;

    AgentSummary claude;
    AgentSummary codex;

    MacroButton macros[MAX_MACROS];
    int macroCount = 0;

    PomoState pomo;
    ToastState toast;

    bool dirtyHeader = true;
    bool dirtyContent = true;
    bool dirtyTimer = false;
    bool sleepPrompt = false;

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
