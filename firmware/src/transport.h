#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <functional>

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

    bool isBleConnected() const { return _bleConnected; }
    bool isUsbConnected() const { return _usbActive; }

private:
    MessageHandler _handler;
    bool _bleConnected = false;
    bool _usbActive = false;
    unsigned long _lastUsbRxMs = 0;

    String _serialBuf;

    void processLine(const String& line);
    void sendRaw(const String& line);
};
