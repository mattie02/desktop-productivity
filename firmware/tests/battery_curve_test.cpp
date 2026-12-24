#include <cassert>
#include <limits>
#include "battery_curve.h"

int main() {
    using Battery::percent;
    assert(percent(0.0f) == -1);
    assert(percent(2.49f) == -1);
    assert(percent(4.51f) == -1);
    assert(percent(std::numeric_limits<float>::quiet_NaN()) == -1);
    assert(percent(std::numeric_limits<float>::infinity()) == -1);
    assert(percent(3.2f) == 0);
    assert(percent(3.3f) == 0);
    assert(percent(3.7f) == 20);
    assert(percent(3.85f) == 50);
    assert(percent(4.2f) == 100);
    assert(percent(4.4f) == 100);
    assert(percent(3.96f) >= 68 && percent(3.96f) <= 70);
    int previous = 0;
    for (int mv = 2500; mv <= 4500; ++mv) {
        int current = percent(mv / 1000.0f);
        assert(current >= previous && current <= 100);
        previous = current;
    }
}
