#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <functional>
#include "line_framer.h"

using MessageHandler = std::function<void(const JsonDocument& doc)>;

class TransportManager {
public:
    void begin(MessageHandler handler);
    void end();
    void loop();

    void sendJson(const JsonDocument& doc);
    void sendAction(const char* target, const char* cmd, const char* id = "");
    void sendPomoEvent(const char* state, int remaining, int completed);
    void sendHello();
    void sendDiagnostics();

    bool isBleConnected() const { return _bleConnected; }
    bool isUsbConnected() const { return _usbActive; }

private:
    MessageHandler _handler;
    bool _bleConnected = false;
    bool _usbActive = false;
    unsigned long _lastUsbRxMs = 0;

    LineFramer<4096> _serialFramer;
    LineFrame<4096> _pendingFrame;
    bool _usbNeedsNewline = false;
    bool _bleNeedsNewline = false;
    uint32_t _usbDropped = 0;
    uint32_t _bleDropped = 0;
    uint32_t _maxLoopGapMs = 0;
    unsigned long _lastLoopMs = 0;
    unsigned long _lastUsbByteMs = 0;

    void processLine(const char* line, size_t length, bool viaUsb = false);
    void sendRaw(const String& line);
};
