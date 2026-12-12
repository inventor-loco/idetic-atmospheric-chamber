// state_machine.h — per-module operating states (PROJECT_SEED §5).
#pragma once

enum class State {
  IDLE,         // booted, heater 0%, awaiting first setpoint
  HEATING,      // ramping toward setpoint
  STEADY_STATE, // PID holding setpoint
  PURGING,      // outlet fans on, heater off, discharging gases
  SETTLING,     // post-purge, outlet fans off, waiting for thermal settle
  READY,        // settled, ready to resume
  SAFE_OFF,     // heater 0%, outlet fans on (commanded stop or MQTT loss)
  FAULT         // latched fault; needs manual reset
};

const char* stateName(State s);
