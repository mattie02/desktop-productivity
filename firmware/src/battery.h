#pragma once
#include "state.h"
#include "battery_curve.h"
#ifdef BOARD_ES3C28P
#include <HWCDC.h>
#endif

class BatteryMonitor {
public:
    void begin(AppState& state) {
#ifdef BOARD_ES3C28P
        state.battery.supported = true;
        pinMode(9, INPUT);
        analogSetPinAttenuation(9, ADC_11db);
        updateVoltage(state);
        updateUsb(state);
        _sampledAt = millis();
#endif
    }

    void tick(AppState& state, unsigned long now) {
#ifdef BOARD_ES3C28P
        if (now - _usbCheckedAt >= 1000) {
            _usbCheckedAt = now;
            updateUsb(state);
        }
        if (now - _sampledAt >= 10000) {
            _sampledAt = now;
            updateVoltage(state);
        }
#endif
    }

private:
    unsigned long _sampledAt = 0;
    unsigned long _usbCheckedAt = 0;
    bool _hasValidReading = false;
    uint8_t _missedUsbChecks = 0;

#ifdef BOARD_ES3C28P
    void updateVoltage(AppState& state) {
        uint32_t millivolts = 0;
        analogReadMilliVolts(9); // Discard the first ADC conversion.
        for (int i = 0; i < 32; ++i) millivolts += analogReadMilliVolts(9);
        // Manufacturer schematic: 200k / 200k divider from BAT+ to GPIO9.
        float reading = millivolts / 32.0f * 2.0f / 1000.0f;
        bool valid = Battery::percent(reading) >= 0;
        if (valid && _hasValidReading) reading = state.battery.volts * 0.75f + reading * 0.25f;
        int percent = valid ? Battery::percent(reading) : -1;
        bool changed = percent != state.battery.percent;
        state.battery.volts = reading;
        state.battery.percent = percent;
        _hasValidReading = valid;
        if (changed) state.dirtyHeader = true;
        if (state.batteryDetails) state.dirtyContent = true;
    }

    void updateUsb(AppState& state) {
        // SOF detection confirms an attached USB host, not VBUS from a wall
        // charger. Neither this nor rising voltage proves active charging.
        bool detected = HWCDC::isPlugged();
        if (detected) _missedUsbChecks = 0;
        else if (_missedUsbChecks < 2) ++_missedUsbChecks;
        // Ignore a single missed SOF check rather than flickering the plug icon.
        if (!detected && _missedUsbChecks < 2) return;
        if (detected != state.battery.usbHostDetected) {
            state.battery.usbHostDetected = detected;
            state.dirtyHeader = true;
            if (state.batteryDetails) state.dirtyContent = true;
        }
    }
#endif
};
