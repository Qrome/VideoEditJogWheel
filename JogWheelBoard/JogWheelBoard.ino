/*
  Jog Wheel Keypad by David Payne 2026
  RP2040-Zero Jog Wheel Keypad for DaVinci Resolve
  ------------------------------------------------
  - Board: RP2040-Zero (Pico SDK USB stack)
  - Uses: EC11 (detented) rotary encoder + push button
  - 4 mechanical keys in a row above the jog wheel
  - Built-in WS2812 RGB LED on GPIO 16 for feedback
*/
#include "buttons.h"
#include <Adafruit_TinyUSB.h>
#include <Adafruit_NeoPixel.h>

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

constexpr RGB COLOR_PLAY_STOP        = {  0, 255,   0 };
constexpr RGB COLOR_SELECT_FORWARD   = {255, 200,   0 };
constexpr RGB COLOR_DELETE           = {255,   0,   0 };
constexpr RGB COLOR_DELETE_CLOSE_GAP = {255, 120,   0 };
constexpr RGB COLOR_SLICE            = {180,   0, 255 };
constexpr RGB COLOR_UNDO             = {  0, 180, 255 };
constexpr RGB COLOR_DESELECT_ALL     = {255, 255, 255 };

uint8_t const desc_hid_report[] = {
  TUD_HID_REPORT_DESC_KEYBOARD()
};
Adafruit_USBD_HID usb_hid(desc_hid_report, sizeof(desc_hid_report));

// -----------------------------
// OS Auto-Detection (timing-based only)
// -----------------------------

enum class OSMode {
  UNKNOWN,
  WINDOWS,
  MAC
};

OSMode currentOS = OSMode::UNKNOWN;
bool firstReportSent = false;
uint32_t firstReportTime = 0;

void startOSDetectionTimer() {
  if (!firstReportSent) {
    firstReportSent = true;
    firstReportTime = millis();
  }
}

// -----------------------------
// Input timing / debounce
// -----------------------------

constexpr uint16_t DEBOUNCE_MS = 30;
constexpr uint16_t LONG_PRESS_MS = 600;

// -----------------------------
// Globals
// -----------------------------

Adafruit_NeoPixel pixel(LED_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);

volatile int32_t encoderCount = 0;
volatile uint8_t lastEncState = 0;

constexpr int8_t COUNTS_PER_DETENT = 4;

ButtonState encButton { ENC_BTN_PIN, true, true, 0, 0 };
ButtonState key1      { KEY1_PIN,   true, true, 0, 0 };
ButtonState key2      { KEY2_PIN,   true, true, 0, 0 };
ButtonState key3      { KEY3_PIN,   true, true, 0, 0 };
ButtonState key4      { KEY4_PIN,   true, true, 0, 0 };

enum class LedMode {
  AMBIENT,
  ACTION_FADE
};

LedMode ledMode = LedMode::AMBIENT;

uint32_t lastAmbientUpdate = 0;
uint8_t  ambientBaseBrightness = AMBIENT_BRIGHTNESS;

bool     actionActive       = false;
uint32_t actionStartTime    = 0;
RGB      actionColor        = {0, 0, 0};

// -----------------------------
// Modifier helpers
// -----------------------------

uint8_t CMD() {
  return (currentOS == OSMode::MAC) ? KEYBOARD_MODIFIER_LEFTGUI
                                    : KEYBOARD_MODIFIER_LEFTCTRL;
}

uint8_t OPT() {
  return KEYBOARD_MODIFIER_LEFTALT;
}

uint8_t SHIFT() {
  return KEYBOARD_MODIFIER_LEFTSHIFT;
}

// -----------------------------
// Encoder ISR
// -----------------------------

void encoderISR() {
  uint8_t a = digitalRead(ENC_PIN_A);
  uint8_t b = digitalRead(ENC_PIN_B);
  uint8_t state = (a << 1) | b;

  if ((lastEncState == 0b00 && state == 0b01) ||
      (lastEncState == 0b01 && state == 0b11) ||
      (lastEncState == 0b11 && state == 0b10) ||
      (lastEncState == 0b10 && state == 0b00)) {
    encoderCount++;
  } else if ((lastEncState == 0b00 && state == 0b10) ||
             (lastEncState == 0b10 && state == 0b11) ||
             (lastEncState == 0b11 && state == 0b01) ||
             (lastEncState == 0b01 && state == 0b00)) {
    encoderCount--;
  }

  lastEncState = state;
}

// -----------------------------
// LED helpers
// -----------------------------

uint32_t colorToPixel(const RGB &c, uint8_t brightness) {
  uint16_t r = (uint16_t)c.r * brightness / 255;
  uint16_t g = (uint16_t)c.g * brightness / 255;
  uint16_t b = (uint16_t)c.b * brightness / 255;
  return pixel.Color(r, g, b);
}

void setLedColor(const RGB &c, uint8_t brightness) {
  pixel.setPixelColor(0, colorToPixel(c, brightness));
  pixel.show();
}

void triggerActionFade(const RGB &c) {
  actionColor     = c;
  actionStartTime = millis();
  actionActive    = true;
  ledMode         = LedMode::ACTION_FADE;
}

void updateLed() {
  uint32_t now = millis();

  if (ledMode == LedMode::ACTION_FADE && actionActive) {
    uint32_t elapsed = now - actionStartTime;
    if (elapsed >= FADE_DURATION_MS) {
      actionActive = false;
      ledMode      = LedMode::AMBIENT;
    } else {
      float t = 1.0f - (float)elapsed / (float)FADE_DURATION_MS;
      uint8_t currentBrightness = (uint8_t)(ACTION_BRIGHTNESS * t);
      setLedColor(actionColor, currentBrightness);
      return;
    }
  }

  if (ledMode == LedMode::AMBIENT) {
    RGB ambientColor = { AMBIENT_COLOR_R, AMBIENT_COLOR_G, AMBIENT_COLOR_B };
    setLedColor(ambientColor, AMBIENT_BRIGHTNESS);
  }
}

// -----------------------------
// Command actions
// -----------------------------

void sendKey(uint8_t mods, uint8_t key) {
  uint8_t keys[6] = { key, 0, 0, 0, 0, 0 };
  usb_hid.keyboardReport(0, mods, keys);
  delay(5);
  usb_hid.keyboardRelease(0);
}

void sendNextFrame() { sendKey(0, HID_KEY_ARROW_RIGHT); }
void sendPrevFrame() { sendKey(0, HID_KEY_ARROW_LEFT); }

void sendSliceHead() {
  triggerActionFade(COLOR_SLICE);
  sendKey(CMD(), HID_KEY_BACKSLASH);
}

void sendPlayStop() {
  triggerActionFade(COLOR_PLAY_STOP);
  sendKey(0, HID_KEY_SPACE);
}

void undoLastAction() {
  triggerActionFade(COLOR_UNDO);
  sendKey(CMD(), HID_KEY_Z);
}

void sendSelectForward() {
  triggerActionFade(COLOR_SELECT_FORWARD);
  sendKey(OPT(), HID_KEY_Y);
}

void sendSelectPreviousClip() {
  triggerActionFade(COLOR_SELECT_FORWARD);
  sendKey(0, HID_KEY_ARROW_LEFT);
  delay(150);
  sendKey(CMD(), HID_KEY_ARROW_LEFT);
}

void deselectAll() {
  triggerActionFade(COLOR_DESELECT_ALL);
  sendKey(CMD() | SHIFT(), HID_KEY_A);
}

void sendDeleteSelected() {
  triggerActionFade(COLOR_DELETE);
  sendKey(HID_KEY_NONE, HID_KEY_BACKSPACE);
}

void sendDeleteCloseGap() {
  triggerActionFade(COLOR_DELETE_CLOSE_GAP);
  sendKey(KEYBOARD_MODIFIER_LEFTSHIFT, HID_KEY_BACKSPACE);
}

// -----------------------------
// Setup
// -----------------------------

void setup() {
  pixel.begin();
  pixel.setBrightness(255);
  pixel.show();

  Serial.begin(115200);

  usb_hid.begin();
  delay(500);

  pinMode(ENC_PIN_A, INPUT_PULLUP);
  pinMode(ENC_PIN_B, INPUT_PULLUP);

  uint8_t a = digitalRead(ENC_PIN_A);
  uint8_t b = digitalRead(ENC_PIN_B);
  lastEncState = (a << 1) | b;

  attachInterrupt(digitalPinToInterrupt(ENC_PIN_A), encoderISR, CHANGE);
  attachInterrupt(digitalPinToInterrupt(ENC_PIN_B), encoderISR, CHANGE);

  pinMode(encButton.pin, INPUT_PULLUP);
  pinMode(key1.pin,      INPUT_PULLUP);
  pinMode(key2.pin,      INPUT_PULLUP);
  pinMode(key3.pin,      INPUT_PULLUP);
  pinMode(key4.pin,      INPUT_PULLUP);

  lastAmbientUpdate = millis();
}

// -----------------------------
// Loop
// -----------------------------

void loop() {

  // -------------------------
  // OS Detection (timing-based)
  // -------------------------
  if (currentOS == OSMode::UNKNOWN && firstReportSent) {
    uint32_t elapsed = millis() - firstReportTime;

    if (elapsed < 120) {
      currentOS = OSMode::WINDOWS;
      pixel.setPixelColor(0, pixel.Color(0, 0, 255)); // blue
    } else {
      currentOS = OSMode::MAC;
      pixel.setPixelColor(0, pixel.Color(255, 255, 255)); // white
    }
    pixel.show();
  }

  // -------------------------
  // 1. Handle encoder movement
  // -------------------------
  static int32_t lastDetentCount = 0;

  noInterrupts();
  int32_t count = encoderCount;
  interrupts();

  int32_t detents = count / COUNTS_PER_DETENT;

  if (detents != lastDetentCount) {
    startOSDetectionTimer();

    int32_t delta = detents - lastDetentCount;
    lastDetentCount = detents;

    if (delta > 0) {
      for (int32_t i = 0; i < delta; i++) sendNextFrame();
    } else if (delta < 0) {
      for (int32_t i = 0; i < -delta; i++) sendPrevFrame();
    }
  }

  // -------------------------
  // 2. Handle encoder button
  // -------------------------
  uint8_t encEvent = updateButton(encButton);
  if (encEvent == 1) {
    startOSDetectionTimer();
    sendSliceHead();
  }

  // -------------------------
  // 3. Handle key switches
  // -------------------------
  uint8_t k1Event = updateButton(key1);
  if (k1Event == 1) {
    startOSDetectionTimer();
    sendPlayStop();
  } else if (k1Event == 2) {
    startOSDetectionTimer();
    undoLastAction();
  }

  uint8_t k2Event = updateButton(key2);
  if (k2Event == 1) {
    startOSDetectionTimer();
    sendSelectPreviousClip();
  } else if (k2Event == 2) {
    startOSDetectionTimer();
    deselectAll();
  }

  uint8_t k3Event = updateButton(key3);
  if (k3Event == 1) {
    startOSDetectionTimer();
    sendDeleteSelected();
  }

  uint8_t k4Event = updateButton(key4);
  if (k4Event == 1) {
    startOSDetectionTimer();
    sendDeleteCloseGap();
  }

  // -------------------------
  // 4. Update LED engine
  // -------------------------
  updateLed();

  delay(1);
}