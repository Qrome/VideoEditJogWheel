/*
  Jog Wheel Keypad by David Payne 2026
  RP2040-Zero Jog Wheel Keypad for DaVinci Resolve
  ------------------------------------------------
  - Board: RP2040-Zero (Adafruit TinyUSB stack)
  - Uses: EC11 (detented) rotary encoder + push button
  - 4 mechanical keys in a row above the jog wheel
  - Built-in WS2812 RGB LED on GPIO 16 for feedback
*/
#include <initializer_list>
#include "buttons.h"
#include <EEPROM.h>
#include "config.h"
#include <Adafruit_TinyUSB.h>
#include <Adafruit_NeoPixel.h>

uint8_t const desc_hid_report[] = {
  TUD_HID_REPORT_DESC_KEYBOARD()
};
Adafruit_USBD_HID usb_hid(desc_hid_report, sizeof(desc_hid_report));

// -----------------------------
// Saved shortcut profile
// -----------------------------
enum class OSMode : uint8_t { WINDOWS = 0x57, MAC = 0x4D };
OSMode currentOS = DEFAULT_MAC_MODE ? OSMode::MAC : OSMode::WINDOWS;

struct Shortcuts {
  uint8_t split, undo, previous, deselect;
};
constexpr uint8_t CTRL_MOD = KEYBOARD_MODIFIER_LEFTCTRL;
constexpr uint8_t CMD_MOD = KEYBOARD_MODIFIER_LEFTGUI;
constexpr uint8_t SHIFT_MOD = KEYBOARD_MODIFIER_LEFTSHIFT;
constexpr Shortcuts windowsKeys = {CTRL_MOD, CTRL_MOD, CTRL_MOD, CTRL_MOD | SHIFT_MOD};
constexpr Shortcuts macKeys = {CMD_MOD, CMD_MOD, CMD_MOD, CMD_MOD | SHIFT_MOD};
const Shortcuts &shortcuts() {
  return currentOS == OSMode::MAC ? macKeys : windowsKeys;
}

// Globals
// -----------------------------

Adafruit_NeoPixel pixel(LED_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);

volatile int8_t pendingJog = 0;
volatile int8_t partial = 0, lastDirection = 0;
volatile uint32_t lastClick = 0;
volatile uint8_t lastEncState = 0;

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

bool     actionActive       = false;
uint32_t actionStartTime    = 0;
RGB      actionColor        = {0, 0, 0};

// -----------------------------
// Encoder ISR
// -----------------------------

void encoderISR() {
  uint8_t a = digitalRead(ENC_PIN_A);
  uint8_t b = digitalRead(ENC_PIN_B);
  uint8_t state = (a << 1) | b;

  // Forward sequence 00 -> 01 -> 11 -> 10 -> 00. Bounce cancels.
  static constexpr int8_t transitions[16] = {
     0,  1, -1,  0,
    -1,  0,  0,  1,
     1,  0,  0, -1,
     0, -1,  1,  0
  };
  if ((lastEncState ^ state) == 3) partial = 0; // missed edge
  partial += transitions[(lastEncState << 2) | state];
  lastEncState = state;
  if (partial == COUNTS_PER_DETENT || partial == -COUNTS_PER_DETENT) {
    int8_t direction = (partial > 0) != REVERSE_ENCODER ? 1 : -1;
    uint32_t now = millis();
    uint32_t interval = now - lastClick;
    int frames = 1;
    if (ACCELERATED_JOG && direction == lastDirection) {
      if (interval <= FAST_MS) frames = FAST_FRAMES;
      else if (interval <= MEDIUM_MS) frames = MEDIUM_FRAMES;
    }
    // Drop unsent travel on reversal and limit run-on to one fast burst.
    if (direction != lastDirection) pendingJog = 0;
    int total = direction * pendingJog + frames;
    pendingJog = direction * (total > FAST_FRAMES ? FAST_FRAMES : total);
    lastDirection = direction;
    lastClick = now;
    partial = 0;
  }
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
  uint32_t color = colorToPixel(c, brightness);
  if (pixel.getPixelColor(0) == color) return;
  pixel.setPixelColor(0, color);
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

struct Stroke {
  uint8_t mods, key, pauseAfter;
};
constexpr uint8_t QUEUE_SIZE = 64;
Stroke strokes[QUEUE_SIZE];
uint8_t head = 0, queued = 0;

void sendKey(uint8_t mods, uint8_t key, uint8_t pauseAfter = 0) {
  // An edit takes priority over any remaining accelerated movement.
  noInterrupts();
  pendingJog = lastDirection = 0;
  interrupts();
  strokes[(head + queued) % QUEUE_SIZE] = {mods, key, pauseAfter};
  ++queued;
}

bool pressed = false, releaseRequired = true;
uint32_t since = 0;
uint8_t waitMs = 0, pauseAfterPress = 0;

void serviceKeyboard() {
  if (!usb_hid.ready() || millis() - since < waitMs) return;
  if (pressed || releaseRequired) {
    if (!usb_hid.keyboardRelease(0)) return;
    pressed = releaseRequired = false;
    waitMs = pauseAfterPress;
  } else if (queued) {
    const Stroke &s = strokes[head];
    uint8_t keys[6] = {s.key};
    if (!usb_hid.keyboardReport(0, s.mods, keys)) return;
    pauseAfterPress = s.pauseAfter;
    head = (head + 1) % QUEUE_SIZE;
    --queued;
    pressed = true;
    waitMs = 5;
  } else {
    int8_t direction = pendingJog;
    if (!direction) return;
    uint8_t keys[6] = {};
    keys[0] = direction > 0 ? HID_KEY_ARROW_RIGHT : HID_KEY_ARROW_LEFT;
    if (!usb_hid.keyboardReport(0, 0, keys)) return;
    noInterrupts();
    if (pendingJog > 0 && direction > 0) --pendingJog;
    if (pendingJog < 0 && direction < 0) ++pendingJog;
    interrupts();
    triggerActionFade(direction > 0 ? COLOR_JOG_FORWARD : COLOR_JOG_REVERSE);
    pauseAfterPress = 0;
    pressed = true;
    waitMs = 1;
  }
  since = millis();
}

void sendSliceHead() {
  triggerActionFade(COLOR_SLICE);
  sendKey(shortcuts().split, HID_KEY_BACKSLASH);
}

void sendPlayStop() {
  triggerActionFade(COLOR_PLAY_STOP);
  sendKey(0, HID_KEY_SPACE);
}

void undoLastAction() {
  triggerActionFade(COLOR_UNDO);
  sendKey(shortcuts().undo, HID_KEY_Z);
}

void sendSelectPreviousClip() {
  triggerActionFade(COLOR_SELECT_FORWARD);
  sendKey(0, HID_KEY_ARROW_LEFT, 150);
  sendKey(shortcuts().previous, HID_KEY_ARROW_LEFT);
}

void deselectAll() {
  triggerActionFade(COLOR_DESELECT_ALL);
  sendKey(shortcuts().deselect, HID_KEY_A);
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

  // Each frame needs two USB polls (press and release).
  usb_hid.setPollInterval(1);
  usb_hid.begin();

  pinMode(ENC_PIN_A, INPUT_PULLUP);
  pinMode(ENC_PIN_B, INPUT_PULLUP);

  pinMode(encButton.pin, INPUT_PULLUP);
  pinMode(key1.pin,      INPUT_PULLUP);
  pinMode(key2.pin,      INPUT_PULLUP);
  pinMode(key3.pin,      INPUT_PULLUP);
  pinMode(key4.pin,      INPUT_PULLUP);

  delay(DEBOUNCE_MS);
  EEPROM.begin(4);
  if (EEPROM.read(0) == uint8_t(OSMode::MAC)) currentOS = OSMode::MAC;
  if (EEPROM.read(0) == uint8_t(OSMode::WINDOWS)) currentOS = OSMode::WINDOWS;
  bool windows = digitalRead(KEY1_PIN) == LOW;
  bool mac = digitalRead(KEY2_PIN) == LOW;
  if (windows != mac) {
    OSMode selected = mac ? OSMode::MAC : OSMode::WINDOWS;
    if (selected != currentOS) {
      currentOS = selected;
      EEPROM.write(0, uint8_t(currentOS));
      EEPROM.commit();
    }
  }
  pixel.setPixelColor(0, currentOS == OSMode::MAC ? 0xFFFFFF : 0x0000FF);
  pixel.show();
  delay(500);
  // Consume startup keys so choosing a profile never edits the timeline.
  while (!digitalRead(KEY1_PIN) || !digitalRead(KEY2_PIN)) delay(1);
  lastEncState = (digitalRead(ENC_PIN_A) << 1) | digitalRead(ENC_PIN_B);
  attachInterrupt(digitalPinToInterrupt(ENC_PIN_A), encoderISR, CHANGE);
  attachInterrupt(digitalPinToInterrupt(ENC_PIN_B), encoderISR, CHANGE);
}

// -----------------------------
// Loop
// -----------------------------

void loop() {

  if (!TinyUSBDevice.mounted() || TinyUSBDevice.suspended()) {
    noInterrupts();
    pendingJog = partial = lastDirection = 0;
    lastEncState = (digitalRead(ENC_PIN_A) << 1) | digitalRead(ENC_PIN_B);
    interrupts();
    head = queued = waitMs = pauseAfterPress = 0;
    pressed = false;
    releaseRequired = true;
    for (ButtonState *button : {&encButton, &key1, &key2, &key3, &key4}) {
      *button = {button->pin, true, true, 0, 0};
    }
    updateLed();
    delay(1);
    return;
  }
  static bool serialOpen = false;
  bool connected = bool(Serial);
  if (connected && !serialOpen) {
    Serial.print("JogWheel ");
    Serial.print(FIRMWARE_VERSION);
    Serial.print(currentOS == OSMode::MAC ? " macOS" : " Windows");
    Serial.println(ACCELERATED_JOG ? " accelerated" : " single-frame");
  }
  serialOpen = connected;
  serviceKeyboard();
  // Leave room for all five buttons, including the two-key sequence.
  if (queued > QUEUE_SIZE - 6) {
    updateLed();
    delay(1);
    return;
  }

  // 2. Handle encoder button
  // -------------------------
  uint8_t encEvent = updateButton(encButton);
  if (encEvent == 1) {
    sendSliceHead();
  }

  // -------------------------
  // 3. Handle key switches
  // -------------------------
  uint8_t k1Event = updateButton(key1);
  if (k1Event == 1) {
    sendPlayStop();
  } else if (k1Event == 2) {
    undoLastAction();
  }

  uint8_t k2Event = updateButton(key2);
  if (k2Event == 1) {
    sendSelectPreviousClip();
  } else if (k2Event == 2) {
    deselectAll();
  }

  uint8_t k3Event = updateButton(key3);
  if (k3Event == 1) {
    sendDeleteSelected();
  }

  uint8_t k4Event = updateButton(key4);
  if (k4Event == 1) {
    sendDeleteCloseGap();
  }

  // -------------------------
  // 4. Update LED engine
  // -------------------------
  updateLed();

  delay(1);
}
