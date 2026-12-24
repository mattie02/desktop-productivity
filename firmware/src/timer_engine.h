#pragma once
#include <cstdint>
#include <algorithm>

enum class PomoMode : uint8_t { WORK = 0, SHORT_BREAK = 1, LONG_BREAK = 2 };

namespace Timer {
struct Config {
    uint32_t focus = 1500;
    uint32_t breaks[6] = {300, 300, 900, 300, 300, 1800};
    uint32_t day_seconds = 28800;
    bool daily = false;
};

inline bool valid(const Config& c) {
    if (c.focus < 60 || c.focus > 10800 || c.focus % 60 || c.day_seconds < 60 || c.day_seconds > 57600 || c.day_seconds % 60) return false;
    for (auto duration : c.breaks) if (duration < 60 || duration > 7200 || duration % 60) return false;
    return true;
}

struct State {
    PomoMode mode = PomoMode::WORK;
    bool running = false;
    int remainingSec = 1500, totalSec = 1500, completedCount = 0;
    uint32_t lastTickMs = 0;
    Config config;
    uint32_t elapsed = 0;
    uint16_t phase = 0;
    bool finished = false;
};

inline PomoMode phaseMode(uint16_t phase) {
    if (phase % 2 == 0) return PomoMode::WORK;
    return phase % 12 == 5 || phase % 12 == 11 ? PomoMode::LONG_BREAK : PomoMode::SHORT_BREAK;
}
inline uint32_t phaseDuration(const State& s) {
    return s.phase % 2 == 0 ? s.config.focus : s.config.breaks[(s.phase % 12) / 2];
}
inline void loadPhase(State& s) {
    s.mode = phaseMode(s.phase);
    uint32_t duration = phaseDuration(s);
    if (s.config.daily) duration = std::min(duration, s.config.day_seconds - std::min(s.elapsed, s.config.day_seconds));
    s.totalSec = s.remainingSec = int(duration);
}
inline void reset(State& s) {
    s.running = false; s.elapsed = 0; s.phase = 0; s.finished = false;
    loadPhase(s);
}
inline void start(State& s, uint32_t now) {
    if (s.finished || s.remainingSec <= 0) reset(s);
    s.running = true; s.lastTickMs = now;
}
inline void stop(State& s) { s.running = false; s.finished = true; }

inline void advance(State& s, bool natural) {
    bool wasRunning = s.running;
    if (natural && s.mode == PomoMode::WORK) ++s.completedCount;
    if (s.config.daily && s.elapsed >= s.config.day_seconds) {
        s.finished = true; s.running = false; s.remainingSec = 0;
        return;
    }
    s.phase = (s.phase + 1) % 12;
    loadPhase(s);
    // Skipping preserves play/pause and never credits unworked time.
    s.running = natural ? (s.config.daily && wasRunning) : wasRunning;
}

struct Result {
    bool changed = false, ended = false, dayEnded = false;
    PomoMode endedMode = PomoMode::WORK;
    unsigned transitions = 0;
};

inline Result tick(State& s, uint32_t now) {
    Result result;
    if (!s.running) return result;
    uint32_t seconds = uint32_t(now - s.lastTickMs) / 1000;
    if (!seconds) return result;
    s.lastTickMs += seconds * 1000;
    while (seconds && s.running) {
        uint32_t chunk = std::min(seconds, uint32_t(std::max(0, s.remainingSec)));
        s.remainingSec -= int(chunk);
        if (s.config.daily) s.elapsed += chunk;
        seconds -= chunk;
        result.changed = true;
        if (s.remainingSec == 0) {
            result.ended = true; result.endedMode = s.mode; ++result.transitions;
            advance(s, true);
            result.dayEnded = s.finished;
        }
    }
    return result;
}

inline bool valid(const State& s) {
    if (!valid(s.config) || unsigned(s.mode) > 2 || s.phase >= 12 || s.totalSec <= 0 || s.totalSec > 10800 ||
        s.remainingSec < 0 || s.remainingSec > s.totalSec || s.completedCount < 0 || s.completedCount > 1000000) return false;
    if (s.config.daily && (s.elapsed > s.config.day_seconds || uint32_t(s.remainingSec) > s.config.day_seconds - s.elapsed ||
                          s.mode != phaseMode(s.phase))) return false;
    return true;
}

struct Alert {
    bool active = false, dayEnded = false;
    PomoMode mode = PomoMode::WORK;
    uint32_t started = 0;
    unsigned slot = 0;
    void begin(PomoMode ended, bool day, uint32_t now) {
        active = true; dayEnded = day; mode = ended; started = now; slot = 0;
    }
    bool reminder(uint32_t now) {
        uint32_t age = now - started;
        unsigned next = age / 15000;
        if (!active || age >= 60000 || next <= slot) return false;
        slot = next; return true;
    }
    void dismiss() { active = false; }
};
}
