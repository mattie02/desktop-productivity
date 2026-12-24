#pragma once
#include <cstdint>

enum class Sound : uint8_t {
    Touch, Startup, TimerStart, FocusEnd, ShortBreakEnd, LongBreakEnd,
    Connected, Confirmation, Error, Shutdown, Count
};

inline const char* soundName(int cue) {
    static const char* names[] = {"touch", "startup", "timer_start", "focus_end", "short_break_end", "long_break_end", "connected", "confirmation", "error", "shutdown"};
    return cue >= 0 && cue < int(Sound::Count) ? names[cue] : "none";
}

// Playback requests return immediately. Samples stream from flash on a worker.
namespace DeviceAudio {
bool begin();
void play(Sound cue);
void stopCompletion();
// Plays the sleep cue, respecting mute/volume, with a bounded 1.5-second wait.
void shutdown();
bool ready();
bool busy();
bool amplifierEnabled();
bool muted();
uint8_t volume();
void setVolume(uint8_t percent);
void setMuted(bool muted);
uint32_t playedCount();
uint32_t failureCount();
int lastCue();
}
