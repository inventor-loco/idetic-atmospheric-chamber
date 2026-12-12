#include "fan.h"
#include "board_config.h"
#include <Arduino.h>

namespace {
void configOff(int pin) {
  digitalWrite(pin, relayLevel(false));
  pinMode(pin, OUTPUT);
  digitalWrite(pin, relayLevel(false));
}
}  // namespace

void Fan::begin() {
  configOff(pins::RELAY2_INLET_FANS);
  configOff(pins::RELAY3_OUTLET_FANS);
  on_ = false;
}

void Fan::set(bool on) {
  on_ = on;
  const int level = relayLevel(on);
  digitalWrite(pins::RELAY2_INLET_FANS, level);
  digitalWrite(pins::RELAY3_OUTLET_FANS, level);
}
