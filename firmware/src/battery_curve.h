#pragma once
#include <cmath>

namespace Battery {
// Approximate rested single-cell LiPo curve. Invalid readings remain unknown;
// voltage alone does not establish battery presence or charger activity.
inline int percent(float volts) {
    if (!std::isfinite(volts) || volts < 2.5f || volts > 4.5f) return -1;
    const float voltage[] = {3.30f, 3.50f, 3.60f, 3.70f, 3.75f, 3.80f, 3.85f, 3.90f, 4.00f, 4.10f, 4.20f};
    const int charge[] = {0, 5, 10, 20, 30, 40, 50, 60, 75, 90, 100};
    if (volts <= voltage[0]) return 0;
    for (unsigned i = 1; i < 11; ++i) {
        if (volts < voltage[i]) {
            return (int)std::lround(charge[i - 1] + (charge[i] - charge[i - 1]) *
                                  (volts - voltage[i - 1]) / (voltage[i] - voltage[i - 1]));
        }
    }
    return 100;
}
}
