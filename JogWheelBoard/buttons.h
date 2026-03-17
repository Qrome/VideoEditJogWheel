#pragma once
#include <Arduino.h>

struct ButtonState {
  uint8_t pin;
  bool    lastStableState;
  bool    lastReadState;
  uint32_t lastChangeTime;
  uint32_t pressStartTime;
};

uint8_t updateButton(ButtonState &btn);