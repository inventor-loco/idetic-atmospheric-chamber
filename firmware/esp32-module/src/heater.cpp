#include "heater.h"
#include "board_config.h"
#include <Arduino.h>

namespace {
void writeSupply(bool on) {
  digitalWrite(pins::RELAY4_HEATER_24V, relayLevel(on));
}
}  // namespace

void Heater::begin() {
  writeSupply(false);
  pinMode(pins::RELAY4_HEATER_24V, OUTPUT);
  writeSupply(false);
  supply_on_ = false;
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(pins::HEATER_PWM, HEATER_PWM_FREQ_HZ, HEATER_PWM_RES_BITS);
#else
  ledcSetup(HEATER_LEDC_CHANNEL, HEATER_PWM_FREQ_HZ, HEATER_PWM_RES_BITS);
  ledcAttachPin(pins::HEATER_PWM, HEATER_LEDC_CHANNEL);
#endif
  cutoff();
}

void Heater::writePwm_(float duty01) {
  const uint32_t max_duty = (1u << HEATER_PWM_RES_BITS) - 1u;
  const uint32_t duty = static_cast<uint32_t>(duty01 * max_duty);
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(pins::HEATER_PWM, duty);
#else
  ledcWrite(HEATER_LEDC_CHANNEL, duty);
#endif
}

void Heater::applyDuty_(float duty01) {
  if (duty01 < 0.0f) duty01 = 0.0f;
  if (duty01 > 1.0f) duty01 = 1.0f;
  if (duty01 > 0.0f) {
    if (!supply_on_) {
      writeSupply(true);
      supply_on_ = true;
    }
    duty_ = duty01;
    writePwm_(duty01);
    return;
  }
  duty_ = 0.0f;
  writePwm_(0.0f);
  writeSupply(false);
  supply_on_ = false;
}

void Heater::setDuty(float duty01) { applyDuty_(duty01); }

void Heater::cutoff() { applyDuty_(0.0f); }
