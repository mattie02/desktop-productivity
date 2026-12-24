#pragma once
#include <ArduinoJson.h>
#include "timer_engine.h"

inline const char* timerModeName(PomoMode mode) {
    return mode == PomoMode::WORK ? "work" : mode == PomoMode::SHORT_BREAK ? "short_break" : "long_break";
}
inline bool parseTimerConfig(JsonObjectConst obj, Timer::Config& c) {
    if (!obj["focus"].is<int>() || !obj["day_seconds"].is<int>() || !obj["daily"].is<bool>()) return false;
    JsonArrayConst breaks = obj["breaks"].as<JsonArrayConst>();
    if (breaks.size() != 6) return false;
    c.focus = obj["focus"].as<int>(); c.day_seconds = obj["day_seconds"].as<int>(); c.daily = obj["daily"].as<bool>();
    for (int i = 0; i < 6; ++i) { if (!breaks[i].is<int>()) return false; c.breaks[i] = breaks[i].as<int>(); }
    return Timer::valid(c);
}
inline void writeTimerConfig(JsonObject obj, const Timer::Config& c) {
    obj["focus"] = c.focus; obj["day_seconds"] = c.day_seconds; obj["daily"] = c.daily;
    JsonArray breaks = obj["breaks"].to<JsonArray>();
    for (auto value : c.breaks) breaks.add(value);
}
inline bool restoreTimerSnapshot(JsonObjectConst obj, Timer::State& result) {
    const char* mode = obj["mode"] | "";
    if (!strcmp(mode, "work")) result.mode = PomoMode::WORK;
    else if (!strcmp(mode, "short_break")) result.mode = PomoMode::SHORT_BREAK;
    else if (!strcmp(mode, "long_break")) result.mode = PomoMode::LONG_BREAK;
    else return false;
    if (!obj["total"].is<int>() || !obj["remaining"].is<int>() || !obj["completed"].is<int>()) return false;
    result.totalSec = obj["total"].as<int>(); result.remainingSec = obj["remaining"].as<int>(); result.completedCount = obj["completed"].as<int>();
    result.running = false; result.finished = false; result.elapsed = 0;
    result.phase = result.mode == PomoMode::WORK ? 0 : result.mode == PomoMode::SHORT_BREAK ? 1 : 5;
    if (!obj["config"].isNull()) {
        if (!parseTimerConfig(obj["config"].as<JsonObjectConst>(), result.config) ||
            !obj["elapsed"].is<int>() || !obj["phase"].is<int>()) return false;
        int phase = obj["phase"].as<int>();
        if (phase < 0 || phase >= 12 || obj["elapsed"].as<int>() < 0) return false;
        result.elapsed = obj["elapsed"].as<int>(); result.phase = phase; result.finished = obj["finished"] | false;
    } else { result.config = Timer::Config{}; }
    return Timer::valid(result);
}
