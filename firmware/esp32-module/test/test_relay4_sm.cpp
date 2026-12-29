// Host test for the relay-4 supply state machine. No Arduino, no delay().
#include "relay4_sm.h"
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

static Relay4Timing timing{1000, 60000, 5000};

static void checkInv(const Relay4Machine& m, const Relay4Timing& t, uint32_t now, const char* where) {
  expect(relay4Invariant(m, t, now), where);
  if (m.pwm > 0.0f) {
    expect(m.relay_closed, "pwm > 0 implies the contact is closed");
    expect((now - m.closed_at_ms) >= t.warmup_ms, "pwm > 0 only after warmup_ms");
  }
  if (!m.relay_closed) expect(!(m.pwm > 0.0f), "open contact implies pwm 0");
  if (m.phase != Relay4Phase::On) expect(!(m.pwm > 0.0f), "pwm is 0 outside on");
}

static void cmd(Relay4Machine& m, const Relay4Timing& t, float duty, uint32_t now) {
  relay4Command(m, t, duty, now);
  checkInv(m, t, now, "invariant after command");
}

static void tick(Relay4Machine& m, const Relay4Timing& t, uint32_t now) {
  relay4Tick(m, t, now);
  checkInv(m, t, now, "invariant after tick");
}

static void cut(Relay4Machine& m, const Relay4Timing& t, uint32_t now) {
  relay4Cut(m, now);
  checkInv(m, t, now, "invariant after cut");
}

static void bootIsOff() {
  Relay4Machine m;
  expect(m.phase == Relay4Phase::Off, "boot phase is off");
  expect(m.pwm == 0.0f && m.pending_duty == 0.0f, "boot pwm and pending are 0");
  expect(!m.relay_closed && m.closures == 0 && !m.wait_min_off, "boot contact is open");
  expect(!m.has_opened, "boot does not start the minimum off-time");
  checkInv(m, timing, 0, "invariant at boot");
}

static void offToWarmupRemembersDuty() {
  Relay4Machine m;
  cmd(m, timing, 0.35f, 0);
  expect(m.phase == Relay4Phase::Warmup, "duty > 0 from off closes into warmup");
  expect(m.relay_closed && m.closures == 1, "first close counts one closure");
  expect(m.pwm == 0.0f && m.pending_duty == 0.35f, "warmup holds pwm at 0 and remembers duty");
  expect(!m.wait_min_off, "an immediate close is not a min-off wait");
  tick(m, timing, 999);
  expect(m.phase == Relay4Phase::Warmup && m.pwm == 0.0f, "warmup has not ended at 999 ms");
  tick(m, timing, 1000);
  expect(m.phase == Relay4Phase::On && m.pwm == 0.35f, "warmup end applies the remembered duty");
  expect(m.closures == 1 && m.relay_closed, "entering on does not cycle the contact");
}

static void warmupOnlyUpdatesDuty() {
  Relay4Machine m;
  cmd(m, timing, 0.2f, 0);
  cmd(m, timing, 0.9f, 400);
  expect(m.phase == Relay4Phase::Warmup && m.pwm == 0.0f, "a new duty during warmup does not apply pwm");
  expect(m.pending_duty == 0.9f && m.closures == 1, "warmup keeps the latest duty and the same closure");
  tick(m, timing, 1000);
  expect(m.phase == Relay4Phase::On && m.pwm == 0.9f, "warmup end applies the updated duty");
}

static void onAppliesDirectly() {
  Relay4Machine m;
  cmd(m, timing, 0.2f, 0);
  tick(m, timing, 1000);
  cmd(m, timing, 0.6f, 1500);
  expect(m.phase == Relay4Phase::On && m.pwm == 0.6f && m.pending_duty == 0.6f,
         "on applies a new duty immediately");
  expect(m.closures == 1 && m.relay_closed, "changing duty while on does not cycle the contact");
  cmd(m, timing, 1.5f, 1600);
  expect(m.pwm == 1.0f, "duty above 1 is clamped to 1");
  cmd(m, timing, -0.2f, 1700);
  expect(m.phase == Relay4Phase::Holdoff && m.pwm == 0.0f, "a negative duty is an off command");
}

static void zeroFromOnAndWarmupEntersHoldoff() {
  Relay4Machine on;
  cmd(on, timing, 0.5f, 0);
  tick(on, timing, 1000);
  cmd(on, timing, 0.0f, 1100);
  expect(on.phase == Relay4Phase::Holdoff && on.pwm == 0.0f, "duty 0 from on enters holdoff");
  expect(on.relay_closed && on.pending_duty == 0.0f && on.closures == 1,
         "holdoff keeps the contact closed");
  tick(on, timing, 1100 + 59999);
  expect(on.phase == Relay4Phase::Holdoff && on.relay_closed, "holdoff has not expired one ms early");
  tick(on, timing, 1100 + 60000);
  expect(on.phase == Relay4Phase::Off && !on.relay_closed && on.pwm == 0.0f,
         "holdoff expiry opens the contact");
  expect(on.has_opened && on.opened_at_ms == 1100 + 60000, "a normal open stamps the off-time");

  Relay4Machine warm;
  cmd(warm, timing, 0.5f, 10);
  cmd(warm, timing, 0.0f, 20);
  expect(warm.phase == Relay4Phase::Holdoff && warm.pwm == 0.0f && warm.relay_closed,
         "duty 0 from warmup enters holdoff with the contact still closed");
  cmd(warm, timing, 0.0f, 5000);
  expect(warm.phase_entered_ms == 20, "a repeated zero does not restart holdoff");
  tick(warm, timing, 20 + 60000);
  expect(warm.phase == Relay4Phase::Off && !warm.relay_closed, "holdoff from warmup still opens");
}

static void holdoffCancelAppliesImmediatelyAfterWarmup() {
  Relay4Machine m;
  cmd(m, timing, 0.5f, 0);
  tick(m, timing, 1000);
  cmd(m, timing, 0.0f, 2000);
  expect(m.phase == Relay4Phase::Holdoff, "setup: sitting in holdoff");
  cmd(m, timing, 0.4f, 2500);
  expect(m.phase == Relay4Phase::On && m.pwm == 0.4f && m.relay_closed,
         "duty > 0 during holdoff cancels it and applies pwm");
  expect(m.closures == 1, "cancelling holdoff does not close again");
  expect((2500u - m.closed_at_ms) >= timing.warmup_ms, "that apply is after a full warmup");
}

static void holdoffBeforeWarmupResumesWarmup() {
  Relay4Machine m;
  cmd(m, timing, 0.5f, 0);
  cmd(m, timing, 0.0f, 100);
  expect(m.phase == Relay4Phase::Holdoff && m.relay_closed, "early zero is holdoff, contact stays closed");
  cmd(m, timing, 0.8f, 200);
  expect(m.phase == Relay4Phase::Warmup && m.pwm == 0.0f && m.pending_duty == 0.8f,
         "duty during an early holdoff resumes warmup instead of applying pwm");
  expect(m.closures == 1, "resuming warmup does not cycle the contact");
  tick(m, timing, 999);
  expect(m.pwm == 0.0f && m.phase == Relay4Phase::Warmup, "pwm stays 0 until the original close has warmed");
  tick(m, timing, 1000);
  expect(m.phase == Relay4Phase::On && m.pwm == 0.8f, "the resumed warmup applies the latest duty");
}

static void minOffDefersTheClose() {
  Relay4Machine m;
  cmd(m, timing, 0.5f, 0);
  tick(m, timing, 1000);
  cmd(m, timing, 0.0f, 1000);
  tick(m, timing, 1000 + 60000);
  const uint32_t opened = m.opened_at_ms;
  expect(m.phase == Relay4Phase::Off && m.closures == 1, "setup: opened once");

  cmd(m, timing, 0.25f, opened + 100);
  expect(m.phase == Relay4Phase::Off && !m.relay_closed && m.pwm == 0.0f,
         "duty during min-off stays off with the contact open");
  expect(m.wait_min_off && m.pending_duty == 0.25f && m.closures == 1,
         "the request is remembered and reported as a min-off wait");
  cmd(m, timing, 0.7f, opened + 200);
  expect(m.pending_duty == 0.7f && m.wait_min_off && m.phase == Relay4Phase::Off,
         "a later duty during the wait replaces the remembered one");
  tick(m, timing, opened + 4999);
  expect(m.phase == Relay4Phase::Off && m.closures == 1, "the contact stays open until min-off elapses");
  tick(m, timing, opened + 5000);
  expect(m.phase == Relay4Phase::Warmup && m.relay_closed && m.closures == 2 && m.pwm == 0.0f,
         "min-off expiry closes into warmup");
  expect(m.pending_duty == 0.7f && !m.wait_min_off, "warmup keeps the duty stored during the wait");
  tick(m, timing, opened + 5000 + 1000);
  expect(m.phase == Relay4Phase::On && m.pwm == 0.7f, "that deferred request is applied after warmup");
}

static void minOffCancelDoesNotClose() {
  Relay4Machine m;
  cmd(m, timing, 0.5f, 0);
  tick(m, timing, 1000);
  cut(m, timing, 1100);
  cmd(m, timing, 0.4f, 1200);
  expect(m.wait_min_off, "setup: waiting out min-off");
  cmd(m, timing, 0.0f, 1300);
  expect(m.phase == Relay4Phase::Off && !m.wait_min_off && m.pending_duty == 0.0f,
         "duty 0 cancels a deferred close");
  tick(m, timing, 1100 + 5000);
  expect(m.phase == Relay4Phase::Off && !m.relay_closed && m.closures == 1,
         "a cancelled request does not close when min-off ends");
}

static void commandAtExactMinOffCloses() {
  Relay4Machine m;
  cut(m, timing, 0);
  // A cut of an already-idle machine does not stamp an opening.
  expect(!m.has_opened, "cutting an idle off machine does not start min-off");
  cmd(m, timing, 0.5f, 0);
  tick(m, timing, 1000);
  cut(m, timing, 2000);
  expect(m.has_opened && m.opened_at_ms == 2000, "a cut from on stamps the opening");
  cmd(m, timing, 0.5f, 2000 + 5000);
  expect(m.phase == Relay4Phase::Warmup && m.closures == 2,
         "a command exactly at min-off closes without an extra tick");
}

static void cutSkipsHoldoff() {
  Relay4Machine on;
  cmd(on, timing, 0.5f, 0);
  tick(on, timing, 1000);
  cut(on, timing, 1500);
  expect(on.pwm == 0.0f && on.phase == Relay4Phase::Off && !on.relay_closed,
         "a cut from on zeros pwm and opens immediately");
  expect(on.pending_duty == 0.0f && on.opened_at_ms == 1500, "a cut clears the request and counts as an opening");
  tick(on, timing, 1500 + 1000);
  expect(on.phase == Relay4Phase::Off && !on.relay_closed, "the cut does not sit in holdoff");
  cmd(on, timing, 0.5f, 1500 + 4999);
  expect(on.wait_min_off && !on.relay_closed, "the next close waits out min-off after a cut");

  Relay4Machine warm;
  cmd(warm, timing, 0.5f, 0);
  cut(warm, timing, 100);
  expect(warm.phase == Relay4Phase::Off && !warm.relay_closed && warm.pwm == 0.0f && warm.opened_at_ms == 100,
         "a cut from warmup opens immediately");

  Relay4Machine hold;
  cmd(hold, timing, 0.5f, 0);
  tick(hold, timing, 1000);
  cmd(hold, timing, 0.0f, 1100);
  cut(hold, timing, 1200);
  expect(hold.phase == Relay4Phase::Off && !hold.relay_closed && hold.opened_at_ms == 1200,
         "a cut from holdoff opens immediately");
}

static void repeatedCutDoesNotStretchMinOff() {
  Relay4Machine m;
  cmd(m, timing, 0.5f, 0);
  tick(m, timing, 1000);
  cut(m, timing, 1500);
  cut(m, timing, 2500);
  expect(m.opened_at_ms == 1500, "a second cut while already idle does not move the opening");
  cmd(m, timing, 0.5f, 1500 + 5000);
  expect(m.phase == Relay4Phase::Warmup && m.closures == 2,
         "min-off is measured from the first cut");
}

static void cutDuringMinOffWaitRestartsIt() {
  Relay4Machine m;
  cmd(m, timing, 0.5f, 0);
  tick(m, timing, 1000);
  cut(m, timing, 1000);
  cmd(m, timing, 0.4f, 1500);
  expect(m.wait_min_off, "setup: deferred by the cut");
  cut(m, timing, 2000);
  expect(!m.wait_min_off && m.pending_duty == 0.0f && m.opened_at_ms == 2000,
         "a cut clears a deferred request and counts as a new opening");
  tick(m, timing, 1000 + 5000);
  expect(m.phase == Relay4Phase::Off && m.closures == 1, "the cleared request does not close on its own");
  cmd(m, timing, 0.4f, 2000 + 4999);
  expect(m.wait_min_off, "a new request still waits from the second cut");
  tick(m, timing, 2000 + 5000);
  expect(m.phase == Relay4Phase::Warmup && m.closures == 2, "it closes once the new min-off has elapsed");
}

static void togglingInsideHoldoffDoesNotCycle() {
  Relay4Machine m;
  cmd(m, timing, 0.5f, 0);
  tick(m, timing, 1000);
  for (int i = 0; i < 6; ++i) {
    const uint32_t t = 2000u + static_cast<uint32_t>(i) * 1000u;
    cmd(m, timing, 0.0f, t);
    expect(m.phase == Relay4Phase::Holdoff && m.relay_closed && m.pwm == 0.0f, "toggle to 0 enters holdoff");
    cmd(m, timing, 0.25f + 0.1f * static_cast<float>(i), t + 100);
    expect(m.phase == Relay4Phase::On && m.relay_closed, "toggle above 0 returns to on inside holdoff");
    expect(m.closures == 1, "toggling inside holdoff does not cycle the contact");
  }
  expect(m.pwm > 0.0f, "the last toggle left pwm on");
  cmd(m, timing, 0.0f, 9000);
  tick(m, timing, 9000 + 59999);
  expect(m.relay_closed && m.closures == 1, "still one closure at the end of the window");
  tick(m, timing, 9000 + 60000);
  expect(!m.relay_closed && m.phase == Relay4Phase::Off, "the contact opens only after an undisturbed holdoff");
  cmd(m, timing, 0.5f, m.opened_at_ms + 1);
  expect(m.wait_min_off && m.closures == 1, "the post-holdoff request waits for min-off");
  tick(m, timing, m.opened_at_ms + 5000);
  expect(m.closures == 2 && m.phase == Relay4Phase::Warmup, "the next close is a second closure");
}

static void compiledWarmupIsTheBoundary() {
  Relay4Timing compiled{SUPPLY_WARMUP_MS, RELAY_HOLDOFF_MS, RELAY_MIN_OFF_MS};
  Relay4Machine m;
  cmd(m, compiled, 0.5f, 100);
  tick(m, compiled, 100 + SUPPLY_WARMUP_MS - 1);
  expect(m.pwm == 0.0f && m.phase == Relay4Phase::Warmup, "compiled warmup has not elapsed");
  tick(m, compiled, 100 + SUPPLY_WARMUP_MS);
  expect(m.pwm == 0.5f && relay4Invariant(m, compiled, 100 + SUPPLY_WARMUP_MS),
         "pwm rises at the compiled warmup and the invariant holds");
}

static void timingChangesAreReadOnTheNextTick() {
  Relay4Machine m;
  cmd(m, timing, 0.5f, 0);
  Relay4Timing longer{5000, 60000, 5000};
  tick(m, longer, 1000);
  expect(m.phase == Relay4Phase::Warmup && m.pwm == 0.0f, "a longer warmup delays pwm");
  tick(m, longer, 5000);
  expect(m.phase == Relay4Phase::On && m.pwm == 0.5f, "pwm follows the longer warmup");

  cmd(m, longer, 0.0f, 5000);
  Relay4Timing shorter_hold{5000, 10000, 5000};
  tick(m, shorter_hold, 5000 + 10000);
  expect(m.phase == Relay4Phase::Off && !m.relay_closed, "a shorter holdoff opens on the next tick");
}

static void millisWrap() {
  Relay4Timing wrap{32, 60000, 32};
  Relay4Machine m;
  m.has_opened = true;
  m.opened_at_ms = 0xFFFFFFF0u;
  cmd(m, wrap, 0.5f, 0xFFFFFFF0u + 31u);
  expect(m.wait_min_off && !m.relay_closed, "min-off across millis wrap is still waiting");
  cmd(m, wrap, 0.5f, 0xFFFFFFF0u + 32u);
  expect(m.phase == Relay4Phase::Warmup && m.pwm == 0.0f, "min-off across wrap then closes");
  const uint32_t closed = m.closed_at_ms;
  tick(m, wrap, closed + 31u);
  expect(m.pwm == 0.0f, "warmup across wrap has not finished");
  tick(m, wrap, closed + 32u);
  expect(m.phase == Relay4Phase::On && m.pwm == 0.5f, "warmup across wrap then applies pwm");
  checkInv(m, wrap, closed + 32u, "invariant across millis wrap");
}

static void sameStepAsCloseNeverAppliesPwm() {
  Relay4Machine m;
  cmd(m, timing, 0.5f, 42);
  expect(m.phase == Relay4Phase::Warmup && m.pwm == 0.0f && m.closed_at_ms == 42,
         "the close step itself leaves pwm at 0");
  expect(relay4Invariant(m, timing, 42), "invariant on the close step");
}

int main() {
  expect(SUPPLY_WARMUP_MS == 1000 && RELAY_HOLDOFF_MS == 60000 && RELAY_MIN_OFF_MS == 5000,
         "placeholders match the config header");
  bootIsOff();
  offToWarmupRemembersDuty();
  warmupOnlyUpdatesDuty();
  onAppliesDirectly();
  zeroFromOnAndWarmupEntersHoldoff();
  holdoffCancelAppliesImmediatelyAfterWarmup();
  holdoffBeforeWarmupResumesWarmup();
  minOffDefersTheClose();
  minOffCancelDoesNotClose();
  commandAtExactMinOffCloses();
  cutSkipsHoldoff();
  repeatedCutDoesNotStretchMinOff();
  cutDuringMinOffWaitRestartsIt();
  togglingInsideHoldoffDoesNotCycle();
  compiledWarmupIsTheBoundary();
  timingChangesAreReadOnTheNextTick();
  millisWrap();
  sameStepAsCloseNeverAppliesPwm();

  if (failures) {
    fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }
  printf("relay4 state machine ok (%d checks)\n", checks);
  return 0;
}
