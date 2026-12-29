// safety_policy.h — pure decisions for the ESP32 hard safety layer.
// No Arduino types. Host tests include this header directly.
#pragma once

#include <stdint.h>
#include "board_config.h"

struct HardLimits {
  float temp_max_c;
  float max_duty;
  uint32_t max_heater_on_ms;
  uint32_t heartbeat_timeout_ms;
  uint32_t sensor_loss_timeout_ms;
  uint32_t supply_warmup_ms;
  uint32_t relay_min_off_ms;
  uint32_t relay_holdoff_ms;
};

struct LimitRequest {
  bool has_temp;
  float temp_max_c;
  bool has_duty;
  float max_duty;
  bool has_on_ms;
  uint32_t max_heater_on_ms;
  bool has_heartbeat;
  uint32_t heartbeat_timeout_ms;
  bool has_sensor_loss;
  uint32_t sensor_loss_timeout_ms;
  bool has_warmup;
  uint32_t supply_warmup_ms;
  bool has_min_off;
  uint32_t relay_min_off_ms;
  bool has_holdoff;
  uint32_t relay_holdoff_ms;
};

struct LimitUpdate {
  HardLimits effective;
  bool clamped;
};

enum FaultBit : uint32_t {
  FAULT_NONE        = 0,
  FAULT_OVERTEMP    = 1u << 0,
  FAULT_HEARTBEAT   = 1u << 1,
  FAULT_SENSOR_LOSS = 1u << 2,
  FAULT_ON_TIME     = 1u << 3,
};

struct SafetyView {
  bool any_valid;
  float max_valid_c;
  uint32_t ms_since_valid;
  uint32_t ms_since_heartbeat;
  uint32_t heater_on_ms;
  bool heater_on;
  uint32_t latched;
};

struct SafetyDecision {
  bool cut_heater;
  uint32_t active;
  uint32_t latch;
};

inline float clampDuty(float requested, float max_duty) {
  if (requested < 0.0f) return 0.0f;
  if (requested > max_duty) return max_duty;
  return requested;
}

inline LimitUpdate applyLimits(const HardLimits& hard, const HardLimits& current,
                               const LimitRequest& req) {
  LimitUpdate out;
  out.effective = current;
  out.clamped = false;

  if (req.has_temp) {
    if (req.temp_max_c <= 0.0f || req.temp_max_c > hard.temp_max_c) {
      out.effective.temp_max_c = hard.temp_max_c;
      out.clamped = true;
    } else {
      out.effective.temp_max_c = req.temp_max_c;
    }
  }
  if (req.has_duty) {
    if (req.max_duty <= 0.0f || req.max_duty > hard.max_duty) {
      out.effective.max_duty = hard.max_duty;
      out.clamped = true;
    } else {
      out.effective.max_duty = req.max_duty;
    }
  }
  if (req.has_on_ms) {
    if (req.max_heater_on_ms == 0 || req.max_heater_on_ms > hard.max_heater_on_ms) {
      out.effective.max_heater_on_ms = hard.max_heater_on_ms;
      out.clamped = true;
    } else {
      out.effective.max_heater_on_ms = req.max_heater_on_ms;
    }
  }
  if (req.has_heartbeat) {
    if (req.heartbeat_timeout_ms == 0 ||
        req.heartbeat_timeout_ms > hard.heartbeat_timeout_ms) {
      out.effective.heartbeat_timeout_ms = hard.heartbeat_timeout_ms;
      out.clamped = true;
    } else {
      out.effective.heartbeat_timeout_ms = req.heartbeat_timeout_ms;
    }
  }
  if (req.has_sensor_loss) {
    if (req.sensor_loss_timeout_ms == 0 ||
        req.sensor_loss_timeout_ms > hard.sensor_loss_timeout_ms) {
      out.effective.sensor_loss_timeout_ms = hard.sensor_loss_timeout_ms;
      out.clamped = true;
    } else {
      out.effective.sensor_loss_timeout_ms = req.sensor_loss_timeout_ms;
    }
  }
  // Longer warm-up and longer minimum off-time are the safe direction.
  // A request below the compiled value is clamped up to that value.
  if (req.has_warmup) {
    if (req.supply_warmup_ms < hard.supply_warmup_ms) {
      out.effective.supply_warmup_ms = hard.supply_warmup_ms;
      out.clamped = true;
    } else {
      out.effective.supply_warmup_ms = req.supply_warmup_ms;
    }
  }
  if (req.has_min_off) {
    if (req.relay_min_off_ms < hard.relay_min_off_ms) {
      out.effective.relay_min_off_ms = hard.relay_min_off_ms;
      out.clamped = true;
    } else {
      out.effective.relay_min_off_ms = req.relay_min_off_ms;
    }
  }
  // Holdoff is contact wear, not a safety floor. Either direction is accepted
  // inside [RELAY_HOLDOFF_MIN_MS, RELAY_HOLDOFF_MAX_MS].
  if (req.has_holdoff) {
    if (req.relay_holdoff_ms < RELAY_HOLDOFF_MIN_MS) {
      out.effective.relay_holdoff_ms = RELAY_HOLDOFF_MIN_MS;
      out.clamped = true;
    } else if (req.relay_holdoff_ms > RELAY_HOLDOFF_MAX_MS) {
      out.effective.relay_holdoff_ms = RELAY_HOLDOFF_MAX_MS;
      out.clamped = true;
    } else {
      out.effective.relay_holdoff_ms = req.relay_holdoff_ms;
    }
  }
  return out;
}

inline SafetyDecision evaluateSafetyPolicy(const HardLimits& lim, const SafetyView& v) {
  SafetyDecision d;
  d.cut_heater = false;
  d.active = v.latched;
  d.latch = v.latched;
  if (v.latched != 0) d.cut_heater = true;

  if (v.any_valid && v.max_valid_c > lim.temp_max_c) {
    d.active |= FAULT_OVERTEMP;
    d.latch |= FAULT_OVERTEMP;
    d.cut_heater = true;
  }
  if (v.ms_since_heartbeat > lim.heartbeat_timeout_ms) {
    d.active |= FAULT_HEARTBEAT;
    d.cut_heater = true;
  }
  if (v.ms_since_valid > lim.sensor_loss_timeout_ms) {
    d.active |= FAULT_SENSOR_LOSS;
    d.cut_heater = true;
  }
  if (v.heater_on && v.heater_on_ms > lim.max_heater_on_ms) {
    d.active |= FAULT_ON_TIME;
    d.cut_heater = true;
  }
  return d;
}

// Overtemperature is the latched cause. Reset is allowed only when a valid
// reading is at or under the current hard ceiling.
inline bool resetFaultAllowed(uint32_t latched, const SafetyView& v, const HardLimits& lim) {
  if ((latched & FAULT_OVERTEMP) == 0) return true;
  return v.any_valid && v.max_valid_c <= lim.temp_max_c;
}
