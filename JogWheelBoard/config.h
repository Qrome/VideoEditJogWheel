#pragma once
#include <stdint.h>

constexpr char FIRMWARE_VERSION[] = "1.1.0";
constexpr bool DEFAULT_MAC_MODE = false;
constexpr bool REVERSE_ENCODER = false;
constexpr int8_t COUNTS_PER_DETENT = 4;
constexpr uint16_t DEBOUNCE_MS = 30;
constexpr uint16_t LONG_PRESS_MS = 600;

// Time between consecutive clicks in the same direction.
constexpr bool ACCELERATED_JOG = true;
constexpr uint16_t FAST_MS = 45;
constexpr uint16_t MEDIUM_MS = 100;
constexpr int8_t FAST_FRAMES = 10;
constexpr int8_t MEDIUM_FRAMES = 5;
static_assert(FAST_MS < MEDIUM_MS && FAST_FRAMES >= MEDIUM_FRAMES && MEDIUM_FRAMES > 0);

// -----------------------------
// Hardware configuration
// -----------------------------

constexpr uint8_t LED_PIN   = 16;
constexpr uint8_t LED_COUNT = 1;

constexpr uint8_t ENC_PIN_A   = 3;
constexpr uint8_t ENC_PIN_B   = 2;
constexpr uint8_t ENC_BTN_PIN = 4;

constexpr uint8_t KEY1_PIN = 11;
constexpr uint8_t KEY2_PIN = 12;
constexpr uint8_t KEY3_PIN = 9;
constexpr uint8_t KEY4_PIN = 10;

// -----------------------------
// LED parameters
// -----------------------------

constexpr uint8_t AMBIENT_BRIGHTNESS = 5;
constexpr uint8_t ACTION_BRIGHTNESS  = 80;
constexpr uint16_t FADE_DURATION_MS  = 300;

constexpr uint8_t AMBIENT_COLOR_R = 0;
constexpr uint8_t AMBIENT_COLOR_G = 50;
constexpr uint8_t AMBIENT_COLOR_B = 255;

struct RGB {
  uint8_t r, g, b;
};

constexpr RGB COLOR_JOG_FORWARD      = {  0, 255, 180 };
constexpr RGB COLOR_JOG_REVERSE      = {255,   0, 100 };
constexpr RGB COLOR_PLAY_STOP        = {  0, 255,   0 };
constexpr RGB COLOR_SELECT_FORWARD   = {255, 200,   0 };
constexpr RGB COLOR_DELETE           = {255,   0,   0 };
constexpr RGB COLOR_DELETE_CLOSE_GAP = {255, 120,   0 };
constexpr RGB COLOR_SLICE            = {180,   0, 255 };
constexpr RGB COLOR_UNDO             = {  0, 180, 255 };
constexpr RGB COLOR_DESELECT_ALL     = {255, 255, 255 };
