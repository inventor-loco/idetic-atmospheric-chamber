#include "heater.h"
#include "board_config.h"
#include <Arduino.h>

void Heater::writePwm_(float duty01) {
  if (duty01 < 0.0f) duty01 = 0.0f;
  if (duty01 > 1.0f) duty01 = 1.0f;
  const uint32_t max_duty = (1u << HEATER_PWM_RES_BITS) - 1u;
  const uint32_t duty = static_cast<uint32_t>(duty01 * static_cast<float>(max_duty));
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(pins::HEATER_PWM, duty);
#else
  ledcWrite(HEATER_LEDC_CHANNEL, duty);
#endif
}

// PWM first, then the contact. A cut has already stored pwm == 0 and an open
// contact, so the pin falls only after the MOSFET command is zero.
void Heater::applyOutputs_() {
  writePwm_(machine_.pwm);
  digitalWrite(pins::RELAY4_HEATER_24V, relayLevel(machine_.relay_closed));
}

void Heater::begin() {
  machine_ = {};
  timing_ = {SUPPLY_WARMUP_MS, RELAY_HOLDOFF_MS, RELAY_MIN_OFF_MS};
  digitalWrite(pins::RELAY4_HEATER_24V, RELAY_LEVEL_OFF);
  pinMode(pins::RELAY4_HEATER_24V, OUTPUT);
  digitalWrite(pins::RELAY4_HEATER_24V, RELAY_LEVEL_OFF);
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(pins::HEATER_PWM, HEATER_PWM_FREQ_HZ, HEATER_PWM_RES_BITS);
#else
  ledcSetup(HEATER_LEDC_CHANNEL, HEATER_PWM_FREQ_HZ, HEATER_PWM_RES_BITS);
  ledcAttachPin(pins::HEATER_PWM, HEATER_LEDC_CHANNEL);
#endif
  writePwm_(0.0f);
}

void Heater::setTiming(const Relay4Timing& timing) { timing_ = timing; }

void Heater::setDuty(float duty01, uint32_t now) {
  relay4Command(machine_, timing_, duty01, now);
  applyOutputs_();
}

void Heater::tick(uint32_t now) {
  const Relay4Phase phase = machine_.phase;
  const float pwm = machine_.pwm;
  const bool closed = machine_.relay_closed;
  relay4Tick(machine_, timing_, now);
  if (machine_.phase != phase || machine_.pwm != pwm || machine_.relay_closed != closed) {
    applyOutputs_();
  }
}

void Heater::cut(uint32_t now) {
  relay4Cut(machine_, now);
  applyOutputs_();
}
