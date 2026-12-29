// heater.h — open-loop NiChrome duty and relay 4 sequencing.
// Relay 4 switches the 220 VAC input of this module's 24 V supply.
// No PID. The Pi chooses the duty. ARCHITECTURE.md.
#pragma once
#include <stdint.h>
#include "board_config.h"
#include "relay4_sm.h"

class Heater {
 public:
  // Relay 4 OFF before pinMode, LEDC at duty 0, phase OFF. Call once from setup().
  void begin();

  // Copy the effective warm-up, holdoff, and minimum off-time.
  void setTiming(const Relay4Timing& timing);

  // duty > 0 starts or updates the relay-4 sequence. duty == 0 forces PWM 0
  // and, from warm-up or on, enters holdoff. The contact is not opened here.
  void setDuty(float duty01, uint32_t now);

  // Advance warm-up, holdoff, and a deferred minimum-off close. No delay().
  void tick(uint32_t now);

  // Safety cut: PWM 0, then open relay 4 immediately. Counts as an opening.
  void cut(uint32_t now);

  float pwm() const { return machine_.pwm; }
  float duty() const { return machine_.pwm; }
  float pendingDuty() const { return machine_.pending_duty; }
  bool supplyOn() const { return machine_.relay_closed; }
  Relay4Phase relay4Phase() const { return machine_.phase; }
  const char* relay4Name() const { return relay4PhaseName(machine_.phase); }
  uint32_t relay4Closures() const { return machine_.closures; }
  bool relay4WaitMinOff() const { return machine_.wait_min_off; }

 private:
  void writePwm_(float duty01);
  void applyOutputs_();

  Relay4Machine machine_{};
  Relay4Timing timing_{SUPPLY_WARMUP_MS, RELAY_HOLDOFF_MS, RELAY_MIN_OFF_MS};
};
