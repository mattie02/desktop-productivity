#pragma once
#include <stddef.h>
#include <stdint.h>

template <size_t Capacity>
struct LineFrame {
    uint16_t length = 0;
    char bytes[Capacity + 1]{};
};

// Allocation-free NDJSON framing. Once a line overflows, discard everything
// through its newline; never interpret a suffix as a fresh command.
template <size_t Capacity>
class LineFramer {
public:
    template <typename Deliver>
    void append(char value, Deliver deliver) {
        if (value == '\n') {
            if (!_discarding && _frame.length > 0) {
                _frame.bytes[_frame.length] = '\0';
                deliver(_frame);
            }
            reset();
        } else if (value != '\r' && !_discarding) {
            if (_frame.length < Capacity) _frame.bytes[_frame.length++] = value;
            else {
                _discarding = true;
                _frame.length = 0;
                ++oversizedFrames;
            }
        }
    }

    void reset() { _frame.length = 0; _discarding = false; }
    uint32_t oversizedFrames = 0;

private:
    LineFrame<Capacity> _frame;
    bool _discarding = false;
};
