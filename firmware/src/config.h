#pragma once

#include <Arduino.h>

// Firmware metadata
#define FW_VERSION "1.5.0"
#ifdef BOARD_ES3C28P
#define BOARD_NAME "ES3C28P-S3"
#else
#define BOARD_NAME "ESP32-2432S028R"
#endif
#define BLE_DEVICE_NAME "CYD-Productivity"

// Nordic UART Service UUIDs for BLE
#define NUS_SERVICE_UUID "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define NUS_RX_UUID      "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"
#define NUS_TX_UUID      "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"

// Screen dimensions (Landscape)
constexpr int SCREEN_W = 320;
constexpr int SCREEN_H = 240;
constexpr int HEADER_H = 24;
constexpr int TABBAR_H = 30;
constexpr int CONTENT_Y = HEADER_H;
constexpr int CONTENT_H = SCREEN_H - HEADER_H - TABBAR_H;
constexpr int HEADER_TIMER_X = 124;
constexpr int HEADER_TIMER_W = 65;
constexpr int HEADER_BATTERY_X = 252;

#ifdef BOARD_ES3C28P
// Capacitive touch controller (FT6336G on I2C)
constexpr int TP_SDA = 16;
constexpr int TP_SCL = 15;
constexpr int TP_INT = 17;
constexpr int TP_RST = 18;
constexpr uint8_t FT6336_ADDR = 0x38;

// Onboard WS2812 RGB LED
constexpr int NEOPIXEL_PIN = 42;
#else
// Touch controller pins (XPT2046 on VSPI)
constexpr int CYD_TOUCH_CLK  = 25;
constexpr int CYD_TOUCH_MISO = 39;
constexpr int CYD_TOUCH_MOSI = 32;
constexpr int CYD_TOUCH_CS   = 33;
constexpr int CYD_TOUCH_IRQ  = 36;

// Touch calibration for landscape (rotation 1: USB on right or left)
// If touch feels inverted, adjust TOUCH_MIN_X/MAX_X/MIN_Y/MAX_Y
constexpr int TOUCH_MIN_X = 240;
constexpr int TOUCH_MAX_X = 3800;
constexpr int TOUCH_MIN_Y = 260;
constexpr int TOUCH_MAX_Y = 3750;

// CYD RGB LED (active LOW)
constexpr int LED_R_PIN = 4;
constexpr int LED_G_PIN = 16;
constexpr int LED_B_PIN = 17;

// LDR Light Sensor
constexpr int LDR_PIN = 34;
#endif

// Cassette console palette (RGB565)
constexpr uint16_t COL_BG       = 0x10C3; // Charcoal housing
constexpr uint16_t COL_SURFACE  = 0x1944; // Petrol display well
constexpr uint16_t COL_SURFACE2 = 0x29C6; // Raised key face
constexpr uint16_t COL_BORDER   = 0x84D1; // Panel keyline
constexpr uint16_t COL_TEXT     = 0xF717; // Warm phosphor / cream
constexpr uint16_t COL_MUTED    = 0xA594; // Muted printed legends
constexpr uint16_t COL_CLAUDE   = 0xED87; // Channel A amber
constexpr uint16_t COL_CODEX    = 0x44F2; // Channel B teal
constexpr uint16_t COL_GREEN    = 0x2B6C; // Dark teal controls
constexpr uint16_t COL_RED      = 0xCA65; // Burnt orange warning
constexpr uint16_t COL_YELLOW   = 0xED87; // Amber transport key
constexpr uint16_t COL_PURPLE   = 0x63F0; // Steel blue auxiliary
