// heater.h — open-loop NiChrome duty and relay 4 sequencing.
// No PID. The Pi chooses the duty. ARCHITECTURE.md.
#pragma once
#include <stdint.h>

class Heater {
 public:
  // Relay 4 OFF before pinMode, LEDC at duty 0. Call once from setup().
  void begin();

  // duty > 0: close relay 4 if open, then PWM.
  // duty == 0: PWM 0, then open relay 4.
  void setDuty(float duty01);

  // Same path as setDuty(0).
  void cutoff();

  float duty() const { return duty_; }
  bool supplyOn() const { return supply_on_; }

 private:
  void applyDuty_(float duty01);
  void writePwm_(float duty01);

  float duty_ = 0.0f;
  bool supply_on_ = false;
};
