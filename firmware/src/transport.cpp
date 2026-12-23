#include "transport.h"
#include "config.h"
#include <NimBLEDevice.h>
#include <vector>

static NimBLEServer* pServer = nullptr;
static NimBLECharacteristic* pTxChar = nullptr;
static portMUX_TYPE rxMux = portMUX_INITIALIZER_UNLOCKED;
static std::vector<String> bleRxQueue;
static String bleRxBuf;
static volatile bool bleClientConnected = false;
static volatile bool bleJustConnected = false;
static volatile bool bleStopping = false;

class ServerCallbacks : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer* s, NimBLEConnInfo& connInfo) override {
        bleClientConnected = true;
        bleJustConnected = true;
        s->updateConnParams(connInfo.getConnHandle(), 12, 24, 0, 200);
    }
    void onDisconnect(NimBLEServer* s, NimBLEConnInfo& connInfo, int reason) override {
        bleClientConnected = false;
        if (!bleStopping) NimBLEDevice::startAdvertising();
    }
};

class RxCallbacks : public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic* c, NimBLEConnInfo& connInfo) override {
        std::string val = c->getValue();
        if (val.empty()) return;
        portENTER_CRITICAL(&rxMux);
        for (char ch : val) {
            if (ch == '\n') {
                if (bleRxBuf.length() > 0) {
                    bleRxQueue.push_back(bleRxBuf);
                    bleRxBuf = "";
                }
            } else if (ch != '\r') {
                if (bleRxBuf.length() < 4096) {
                    bleRxBuf += ch;
                }
            }
        }
        portEXIT_CRITICAL(&rxMux);
    }
};

void TransportManager::begin(MessageHandler handler) {
    bleStopping = false;
    _handler = handler;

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
    _bleConnected = bleClientConnected;
    if (bleJustConnected) {
        bleJustConnected = false;
        sendHello();
    }

    // Drain BLE RX queue
    std::vector<String> pending;
    portENTER_CRITICAL(&rxMux);
    if (!bleRxQueue.empty()) {
        pending.swap(bleRxQueue);
    }
    portEXIT_CRITICAL(&rxMux);

    for (const auto& line : pending) {
        processLine(line);
    }

    // Read USB Serial
    while (Serial.available()) {
        char c = (char)Serial.read();
        if (c == '\n') {
            if (_serialBuf.length() > 0) {
                _usbActive = true;
                _lastUsbRxMs = millis();
                processLine(_serialBuf);
                _serialBuf = "";
            }
        } else if (c != '\r') {
            if (_serialBuf.length() < 4096) {
                _serialBuf += c;
            }
        }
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

void TransportManager::processLine(const String& line) {
    if (!_handler) return;
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, line);
    if (!err) {
        _handler(doc);
    }
}

void TransportManager::sendRaw(const String& line) {
    String payload = line + "\n";

    // Always write to USB Serial
    Serial.print(payload);

    // Notify over BLE in safe MTU chunks
    if (_bleConnected && pTxChar != nullptr) {
        const size_t len = payload.length();
        const size_t chunk = 180;
        for (size_t i = 0; i < len; i += chunk) {
            size_t n = min(chunk, len - i);
            pTxChar->setValue((const uint8_t*)(payload.c_str() + i), n);
            pTxChar->notify();
            delay(4);
        }
    }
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
