#pragma once

#include <Arduino.h>

// Firmware metadata
#define FW_VERSION "1.0.0"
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

// Modern dark theme (RGB565)
constexpr uint16_t COL_BG        = 0x0841; // Deep slate #080A0C
constexpr uint16_t COL_SURFACE   = 0x18E3; // Card bg #181C1F
constexpr uint16_t COL_SURFACE2  = 0x2145; // Elevated bg
constexpr uint16_t COL_BORDER    = 0x31A6; // Subtle border
constexpr uint16_t COL_TEXT      = 0xFFFF; // White
constexpr uint16_t COL_MUTED     = 0x9CD3; // Muted gray
constexpr uint16_t COL_CLAUDE    = 0xEA64; // Warm amber/orange
constexpr uint16_t COL_CODEX     = 0x3C5F; // Electric blue
constexpr uint16_t COL_GREEN     = 0x2668; // Emerald green
constexpr uint16_t COL_RED       = 0xE227; // Coral red
constexpr uint16_t COL_YELLOW    = 0xFE40; // Amber yellow
constexpr uint16_t COL_PURPLE    = 0x9B5F; // Soft purple
