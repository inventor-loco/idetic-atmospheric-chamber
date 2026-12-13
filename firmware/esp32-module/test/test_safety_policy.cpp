// Host test for the hard safety layer. No Arduino, no network.
#include "safety_policy.h"
#include "board_config.h"

#include <stdio.h>
#include <stdlib.h>

static int failures = 0;
static int checks = 0;

static void expect(bool cond, const char* msg) {
  ++checks;
  if (cond) return;
  fprintf(stderr, "FAIL %s\n", msg);
  ++failures;
}

static HardLimits sample() {
  return {60.0f, 1.0f, 1000, 10000, 10000, SUPPLY_WARMUP_MS, RELAY_MIN_OFF_MS,
          RELAY_HOLDOFF_MS};
}

int main() {
  expect(HEARTBEAT_TIMEOUT_MS == 10000, "heartbeat placeholder is 10000");
  expect(RELAY_LEVEL_ON == 0 && RELAY_LEVEL_OFF == 1, "relays are active-low");

  HardLimits hard = sample();
  LimitRequest req = {};
  req.has_temp = true;
  req.temp_max_c = 90.0f;
  req.has_duty = true;
  req.max_duty = 0.4f;
  req.has_heartbeat = true;
  req.heartbeat_timeout_ms = 0;
  LimitUpdate u = applyLimits(hard, hard, req);
  expect(u.clamped, "looser temp and zero timeout are clamped");
  expect(u.effective.temp_max_c == 60.0f, "temp ceiling stays compiled");
  expect(u.effective.max_duty == 0.4f, "tighter duty is accepted");
  expect(u.effective.heartbeat_timeout_ms == 10000, "zero timeout is not a disable");

  SafetyView ok = {};
  ok.any_valid = true;
  ok.max_valid_c = 40.0f;
  ok.ms_since_valid = 100;
  ok.ms_since_heartbeat = 100;
  ok.heater_on = true;
  ok.heater_on_ms = 100;
  SafetyDecision fine = evaluateSafetyPolicy(hard, ok);
  expect(!fine.cut_heater && fine.active == 0, "healthy heater is not cut");

  SafetyView hot = ok;
  hot.max_valid_c = 60.1f;
  SafetyDecision over = evaluateSafetyPolicy(hard, hot);
  expect(over.cut_heater && (over.latch & FAULT_OVERTEMP), "overtemp cuts and latches");
  expect(!resetFaultAllowed(over.latch, hot, hard), "reset refused while hot");
  expect(resetFaultAllowed(over.latch, ok, hard), "reset allowed once cool");

  SafetyView beat = ok;
  beat.ms_since_heartbeat = 10001;
  SafetyDecision hb = evaluateSafetyPolicy(hard, beat);
  expect(hb.cut_heater && (hb.active & FAULT_HEARTBEAT) && hb.latch == 0,
         "heartbeat loss cuts and does not latch");

  SafetyView blind = ok;
  blind.ms_since_valid = 10001;
  SafetyDecision loss = evaluateSafetyPolicy(hard, blind);
  expect(loss.cut_heater && (loss.active & FAULT_SENSOR_LOSS), "sensor loss cuts");

  SafetyView long_on = ok;
  long_on.heater_on_ms = 1001;
  SafetyDecision timed = evaluateSafetyPolicy(hard, long_on);
  expect(timed.cut_heater && (timed.active & FAULT_ON_TIME) && timed.latch == 0,
         "on-time cap cuts without latching");

  expect(clampDuty(1.2f, 0.4f) == 0.4f, "duty cap");
  expect(clampDuty(-1.0f, 0.4f) == 0.0f, "negative duty is off");

  expect(SUPPLY_WARMUP_MS == 1000, "warmup placeholder is 1000");
  expect(RELAY_HOLDOFF_MS == 60000, "holdoff placeholder is 60000");
  expect(RELAY_MIN_OFF_MS == 5000, "min-off placeholder is 5000");
  expect(RELAY_HOLDOFF_MIN_MS == 10000 && RELAY_HOLDOFF_MAX_MS == 600000,
         "holdoff window is 10 s to 10 min");

  LimitRequest timing = {};
  timing.has_warmup = true;
  timing.supply_warmup_ms = 100;
  timing.has_min_off = true;
  timing.relay_min_off_ms = 0;
  timing.has_holdoff = true;
  timing.relay_holdoff_ms = 1000;
  LimitUpdate tight = applyLimits(hard, hard, timing);
  expect(tight.clamped, "short warmup, min-off, and holdoff are clamped");
  expect(tight.effective.supply_warmup_ms == SUPPLY_WARMUP_MS, "warmup floor is compiled");
  expect(tight.effective.relay_min_off_ms == RELAY_MIN_OFF_MS, "min-off floor is compiled");
  expect(tight.effective.relay_holdoff_ms == RELAY_HOLDOFF_MIN_MS, "holdoff clamps up to 10 s");

  timing.supply_warmup_ms = 4000;
  timing.relay_min_off_ms = 20000;
  timing.relay_holdoff_ms = 30000;
  LimitUpdate longer = applyLimits(hard, hard, timing);
  expect(!longer.clamped, "longer warmup and min-off, and in-range holdoff, are accepted");
  expect(longer.effective.supply_warmup_ms == 4000, "warmup may be lengthened");
  expect(longer.effective.relay_min_off_ms == 20000, "min-off may be lengthened");
  expect(longer.effective.relay_holdoff_ms == 30000, "holdoff may be shortened inside the window");

  timing.relay_holdoff_ms = 700000;
  LimitUpdate huge = applyLimits(longer.effective, longer.effective, timing);
  expect(huge.clamped && huge.effective.relay_holdoff_ms == RELAY_HOLDOFF_MAX_MS,
         "holdoff clamps down to 10 min");
  timing.relay_holdoff_ms = RELAY_HOLDOFF_MIN_MS;
  LimitUpdate edge = applyLimits(hard, hard, timing);
  expect(edge.effective.relay_holdoff_ms == RELAY_HOLDOFF_MIN_MS, "10 s holdoff is inside the window");

  if (failures) {
    fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }
  printf("safety policy ok (%d checks)\n", checks);
  return 0;
}
