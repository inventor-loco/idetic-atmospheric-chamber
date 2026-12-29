#include "fan.h"
#include "board_config.h"
#include <Arduino.h>

namespace {
void configOff(int pin) {
  digitalWrite(pin, relayLevel(false));
  pinMode(pin, OUTPUT);
  digitalWrite(pin, relayLevel(false));
}

void writePin(int pin, bool on) {
  digitalWrite(pin, relayLevel(on));
}
}  // namespace

void Fan::begin() {
  configOff(pins::RELAY1_SPARE);
  configOff(pins::RELAY2_INLET_FANS);
  configOff(pins::RELAY3_OUTLET_FANS);
  spare_on_ = false;
  inlet_on_ = false;
  outlet_on_ = false;
}

void Fan::setSpare(bool on) {
  spare_on_ = on;
  writePin(pins::RELAY1_SPARE, on);
}

void Fan::setInlet(bool on) {
  inlet_on_ = on;
  writePin(pins::RELAY2_INLET_FANS, on);
}

void Fan::setOutlet(bool on) {
  outlet_on_ = on;
  writePin(pins::RELAY3_OUTLET_FANS, on);
}
