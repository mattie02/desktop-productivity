#include <cassert>
#include <vector>
#include "timer_engine.h"

int main() {
    Timer::State s;
    s.config.daily = true;
    Timer::reset(s);
    Timer::start(s, 0);
    std::vector<int> durations;
    durations.push_back(s.totalSec);
    for (uint32_t second = 1; second <= 28800; ++second) {
        auto r = Timer::tick(s, second * 1000);
        if (r.ended && !r.dayEnded) durations.push_back(s.totalSec);
    }
    const int pattern[] = {1500,300,1500,300,1500,900,1500,300,1500,300,1500,1800};
    for (int i = 0; i < 24; ++i) assert(durations[i] == pattern[i % 12]);
    assert(durations.size() == 27 && durations.back() == 1200);
    assert(s.elapsed == 28800 && s.remainingSec == 0 && s.totalSec == 1200 && s.finished && !s.running);
    assert(s.completedCount == 14 && Timer::valid(s));
    Timer::tick(s, 30000000); assert(s.elapsed == 28800);

    Timer::State delayed; delayed.config.daily = true;
    Timer::reset(delayed); Timer::start(delayed, 100);
    auto result = Timer::tick(delayed, 28800100);
    assert(result.dayEnded && result.transitions == 27 && delayed.elapsed == 28800);

    Timer::State pause; pause.config.daily = true; Timer::reset(pause);
    Timer::start(pause, 0); Timer::tick(pause, 10000); pause.running = false;
    Timer::tick(pause, 70000); assert(pause.elapsed == 10);
    Timer::start(pause, 70000); Timer::tick(pause, 71000); assert(pause.elapsed == 11);
    Timer::advance(pause, false); assert(pause.phase == 1 && pause.elapsed == 11 && pause.completedCount == 0);

    Timer::State wrap; Timer::start(wrap, UINT32_MAX - 499);
    Timer::tick(wrap, 500); assert(wrap.remainingSec == 1499);
    Timer::State manual; Timer::start(manual, 0); Timer::tick(manual, 1500000);
    assert(!manual.running && manual.mode == PomoMode::SHORT_BREAK && manual.completedCount == 1);

    Timer::State breakEnd; breakEnd.config.daily = true; breakEnd.config.day_seconds = 1560;
    Timer::reset(breakEnd); Timer::start(breakEnd, 0); Timer::tick(breakEnd, 1500000);
    assert(breakEnd.mode == PomoMode::SHORT_BREAK && breakEnd.totalSec == 60);
    Timer::tick(breakEnd, 1560000); assert(breakEnd.finished && breakEnd.elapsed == 1560);

    Timer::Alert alert; alert.begin(PomoMode::WORK, false, 100);
    assert(!alert.reminder(15099)); assert(alert.reminder(15100)); assert(!alert.reminder(15100));
    assert(alert.reminder(30100)); assert(alert.reminder(45100)); assert(!alert.reminder(60100));
    assert(alert.active); alert.dismiss(); assert(!alert.reminder(70000));
    alert.begin(PomoMode::LONG_BREAK, true, UINT32_MAX - 99);
    assert(alert.reminder(14900)); alert.dismiss(); assert(!alert.reminder(29900));
    Timer::Config bad; bad.focus = 0; assert(!Timer::valid(bad));
    for (auto focus : {1500u, 1800u, 3600u}) {
        Timer::State preset; preset.config.daily = true; preset.config.focus = focus;
        Timer::reset(preset); Timer::start(preset, 0); Timer::tick(preset, 28800000);
        assert(preset.finished && preset.elapsed == 28800 && Timer::valid(preset));
    }
    Timer::stop(pause); assert(pause.finished && !pause.running);
    Timer::start(pause, 100000); assert(!pause.finished && pause.elapsed == 0 && pause.phase == 0);
}
