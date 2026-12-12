// Host test for the hard safety layer. No Arduino, no network.
#include "safety_policy.h"
#include "board_config.h"

#include <stdio.h>
#include <stdlib.h>

static int failures = 0;

static void expect(bool cond, const char* msg) {
  if (cond) return;
  fprintf(stderr, "FAIL %s\n", msg);
  ++failures;
}

static HardLimits sample() {
  return {60.0f, 1.0f, 1000, 10000, 10000};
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

  if (failures) {
    fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }
  printf("safety policy ok\n");
  return 0;
}
