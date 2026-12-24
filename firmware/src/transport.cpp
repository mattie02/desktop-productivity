#include "transport.h"
#include "config.h"
#include <NimBLEDevice.h>
#include <atomic>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <esp_system.h>

static NimBLEServer* pServer = nullptr;
static NimBLECharacteristic* pTxChar = nullptr;
static constexpr size_t RX_QUEUE_DEPTH = 4;
static StaticQueue_t rxQueueControl;
static uint8_t rxQueueStorage[RX_QUEUE_DEPTH * sizeof(LineFrame<4096>)];
static QueueHandle_t bleRxQueue = nullptr;
static LineFramer<4096> bleFramer;
static std::atomic<bool> bleClientConnected{false};
static std::atomic<bool> bleJustConnected{false};
static std::atomic<bool> bleStopping{false};
static std::atomic<bool> bleSubscribed{false};
static std::atomic<bool> restartAdvertising{false};
static std::atomic<uint32_t> bleRxDropped{0};
static std::atomic<uint32_t> bleRxOversized{0};
static std::atomic<uint32_t> lastBleRxMs{0};

class ServerCallbacks : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer* s, NimBLEConnInfo& connInfo) override {
        bleClientConnected = true;
        lastBleRxMs = millis();
        bleSubscribed = false;
        bleFramer.reset();
        s->updateConnParams(connInfo.getConnHandle(), 12, 24, 0, 200);
    }
    void onDisconnect(NimBLEServer* s, NimBLEConnInfo& connInfo, int reason) override {
        bleClientConnected = false;
        bleSubscribed = false;
        bleFramer.reset();
        xQueueReset(bleRxQueue);
        if (!bleStopping) restartAdvertising = true;
    }
};

class RxCallbacks : public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic* c, NimBLEConnInfo& connInfo) override {
        // NimBLE invokes these callbacks serially on its host task. No heap
        // allocations occur with interrupts disabled or an application lock held.
        const auto val = c->getValue();
        uint32_t previousOversized = bleFramer.oversizedFrames;
        for (size_t i = 0; i < val.size(); ++i) {
            bleFramer.append((char)val.data()[i], [](const LineFrame<4096>& frame) {
                if (xQueueSend(bleRxQueue, &frame, 0) != pdTRUE) ++bleRxDropped;
            });
        }
        bleRxOversized.fetch_add(bleFramer.oversizedFrames - previousOversized);
    }
};

class TxCallbacks : public NimBLECharacteristicCallbacks {
    void onSubscribe(NimBLECharacteristic*, NimBLEConnInfo&, uint16_t value) override {
        bleSubscribed = (value & 1) != 0;
        if (bleSubscribed) bleJustConnected = true;
    }
};

void TransportManager::begin(MessageHandler handler) {
    bleStopping = false;
    _handler = handler;
    bleRxQueue = xQueueCreateStatic(RX_QUEUE_DEPTH, sizeof(LineFrame<4096>), rxQueueStorage, &rxQueueControl);

    NimBLEDevice::init(BLE_DEVICE_NAME);
    NimBLEDevice::setMTU(247);
    NimBLEDevice::setPower(ESP_PWR_LVL_P9);

    pServer = NimBLEDevice::createServer();
    pServer->setCallbacks(new ServerCallbacks());

    NimBLEService* pService = pServer->createService(NUS_SERVICE_UUID);
    pTxChar = pService->createCharacteristic(
        NUS_TX_UUID,
        NIMBLE_PROPERTY::NOTIFY
    );
    pTxChar->setCallbacks(new TxCallbacks());
    NimBLECharacteristic* pRxChar = pService->createCharacteristic(
        NUS_RX_UUID,
        NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR
    );
    pRxChar->setCallbacks(new RxCallbacks());

    pServer->start();

    NimBLEAdvertising* pAdv = NimBLEDevice::getAdvertising();
    pAdv->setName(BLE_DEVICE_NAME);
    pAdv->addServiceUUID(NUS_SERVICE_UUID);
    pAdv->enableScanResponse(true);
    pAdv->start();
}

void TransportManager::loop() {
    unsigned long now = millis();
    if (_lastLoopMs) _maxLoopGapMs = max(_maxLoopGapMs, (uint32_t)(now - _lastLoopMs));
    _lastLoopMs = now;
    _bleConnected = bleClientConnected && (uint32_t)(now - lastBleRxMs.load()) <= 15000;
    if (restartAdvertising.exchange(false) && !bleStopping) NimBLEDevice::startAdvertising();
    if (bleJustConnected.exchange(false)) {
        _bleNeedsNewline = false;
        sendHello();
    }

    // Bounded work per loop leaves time for touch and the standalone timer.
    for (int handled = 0; handled < 2 && xQueueReceive(bleRxQueue, &_pendingFrame, 0) == pdTRUE; ++handled) {
        processLine(_pendingFrame.bytes, _pendingFrame.length);
    }

    int byteBudget = 512;
    int lineBudget = 4;
    if (now - _lastUsbByteMs > 2000) _serialFramer.reset();
    while (byteBudget-- > 0 && lineBudget > 0 && Serial.available() > 0) {
        char c = (char)Serial.read();
        _lastUsbByteMs = millis();
        _serialFramer.append(c, [&](const LineFrame<4096>& frame) {
            --lineBudget;
            processLine(frame.bytes, frame.length, true);
        });
    }

    if (_usbActive && (millis() - _lastUsbRxMs > 15000)) {
        _usbActive = false;
    }
}

void TransportManager::end() {
    bleStopping = true;
    NimBLEDevice::deinit(true);
    _bleConnected = false;
    _usbActive = false;
}

void TransportManager::processLine(const char* line, size_t length, bool viaUsb) {
    if (!_handler) return;
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, line, length);
    if (!err && doc.is<JsonObject>() && doc["type"].is<const char*>()) {
        if (viaUsb) {
            _usbActive = true;
            _lastUsbRxMs = millis();
        } else lastBleRxMs = millis();
        _handler(doc);
    }
}

void TransportManager::sendRaw(const String& line) {
    if (line.length() > 512) { ++_usbDropped; ++_bleDropped; return; }
    String payload = line + "\n";

    // Never broadcast to an idle USB host. An asleep Mac may leave the cable
    // and USB controller present while it no longer consumes serial bytes.
    bool usbWritable = _usbActive && millis() - _lastUsbRxMs <= 15000;
#ifdef BOARD_ES3C28P
    usbWritable = usbWritable && HWCDC::isPlugged();
#endif
    if (usbWritable) {
        size_t required = payload.length() + (_usbNeedsNewline ? 1 : 0);
        if (Serial.availableForWrite() >= (int)required) {
            if (_usbNeedsNewline) {
                _usbNeedsNewline = Serial.write((uint8_t)'\n') != 1;
            }
            if (!_usbNeedsNewline) {
                size_t written = Serial.write((const uint8_t*)payload.c_str(), payload.length());
                _usbNeedsNewline = written != payload.length();
                if (_usbNeedsNewline) ++_usbDropped;
            }
        } else ++_usbDropped;
    }

    // Notify over BLE in safe MTU chunks
    if (bleClientConnected && bleSubscribed && pTxChar != nullptr &&
        (uint32_t)(millis() - lastBleRxMs.load()) <= 15000) {
        if (_bleNeedsNewline) {
            const uint8_t newline = '\n';
            if (!pTxChar->notify(&newline, 1)) { ++_bleDropped; return; }
            _bleNeedsNewline = false;
        }
        const size_t len = payload.length();
        const size_t chunk = 180;
        for (size_t i = 0; i < len; i += chunk) {
            size_t n = min(chunk, len - i);
            if (!bleClientConnected || !bleSubscribed ||
                !pTxChar->notify((const uint8_t*)(payload.c_str() + i), n)) {
                _bleNeedsNewline = true;
                ++_bleDropped;
                break;
            }
            delay(4);
        }
    }
}

void TransportManager::sendDiagnostics() {
    JsonDocument doc;
    doc["type"] = "transport_status";
    doc["fw"] = FW_VERSION;
    doc["uptime_ms"] = millis();
    doc["max_loop_gap_ms"] = _maxLoopGapMs;
    doc["usb_tx_dropped"] = _usbDropped;
    doc["ble_tx_dropped"] = _bleDropped;
    doc["ble_rx_dropped"] = bleRxDropped.load();
    doc["oversized_frames"] = _serialFramer.oversizedFrames + bleRxOversized.load();
    doc["reset_reason"] = (int)esp_reset_reason();
    doc["free_heap"] = ESP.getFreeHeap();
    doc["min_free_heap"] = ESP.getMinFreeHeap();
    sendJson(doc);
}

void TransportManager::sendJson(const JsonDocument& doc) {
    String out;
    serializeJson(doc, out);
    sendRaw(out);
}

void TransportManager::sendAction(const char* target, const char* cmd, const char* id) {
    JsonDocument doc;
    doc["type"] = "action";
    doc["target"] = target;
    doc["cmd"] = cmd;
    if (id && id[0] != '\0') {
        doc["id"] = id;
    }
    sendJson(doc);
}

void TransportManager::sendPomoEvent(const char* state, int remaining, int completed) {
    JsonDocument doc;
    doc["type"] = "pomo_event";
    doc["state"] = state;
    doc["remaining"] = remaining;
    doc["completed"] = completed;
    sendJson(doc);
}

void TransportManager::sendHello() {
    JsonDocument doc;
    doc["type"] = "hello";
    doc["fw"] = FW_VERSION;
    doc["board"] = BOARD_NAME;
    sendJson(doc);
}
