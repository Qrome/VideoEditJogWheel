#include "buttons.h"

constexpr uint16_t DEBOUNCE_MS = 30;
constexpr uint16_t LONG_PRESS_MS = 600;

uint8_t updateButton(ButtonState &btn) {
  uint32_t now = millis();
  bool rawState = digitalRead(btn.pin);

  if (rawState != btn.lastReadState) {
    btn.lastReadState = rawState;
    btn.lastChangeTime = now;
  }

  if ((now - btn.lastChangeTime) >= DEBOUNCE_MS) {
    if (rawState != btn.lastStableState) {
      btn.lastStableState = rawState;

      if (rawState == LOW) {
        btn.pressStartTime = now;
      } else {
        uint32_t pressDuration = now - btn.pressStartTime;
        return (pressDuration >= LONG_PRESS_MS) ? 2 : 1;
      }
    }
  }

  return 0;
}