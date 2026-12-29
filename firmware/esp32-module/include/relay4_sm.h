// relay4_sm.h — relay 4 timing for the module's 24 V supply.
//
// Relay 4 (GPIO27, active-low) switches the 220 VAC mains input of that
// module's own switching supply. It does not switch the 24 V output. Closing
// it power-cycles the supply, so PWM must wait out the start-up and the
// contact must not chatter.
//
// No Arduino types. Host tests include this header. The caller writes the
// pin and the LEDC duty from `relay_closed` and `pwm`. Write PWM before the
// relay pin: a cut sets `pwm` to 0 and then opens the contact.
//
// Invariant: `pwm > 0` only while the contact has been closed for at least
// `timing.warmup_ms`. Holdoff that started before warm-up finished resumes
// warm-up instead of applying PWM.
#pragma once

#include <stdint.h>

enum class Relay4Phase : uint8_t {
  Off = 0,
  Warmup,
  On,
  Holdoff,
};

inline const char* relay4PhaseName(Relay4Phase phase) {
  switch (phase) {
    case Relay4Phase::Off:     return "off";
    case Relay4Phase::Warmup:  return "warmup";
    case Relay4Phase::On:      return "on";
    case Relay4Phase::Holdoff: return "holdoff";
  }
  return "off";
}

struct Relay4Timing {
  uint32_t warmup_ms;
  uint32_t holdoff_ms;
  uint32_t min_off_ms;
};

struct Relay4Machine {
  Relay4Phase phase = Relay4Phase::Off;
  float pending_duty = 0.0f;
  float pwm = 0.0f;
  bool relay_closed = false;
  uint32_t closures = 0;
  bool wait_min_off = false;
  uint32_t phase_entered_ms = 0;
  uint32_t closed_at_ms = 0;
  uint32_t opened_at_ms = 0;
  bool has_opened = false;
};

inline float clampUnitDuty(float duty) {
  if (!(duty > 0.0f)) return 0.0f;
  if (duty > 1.0f) return 1.0f;
  return duty;
}

inline bool relay4MinOffElapsed(const Relay4Machine& m, const Relay4Timing& t, uint32_t now) {
  if (!m.has_opened) return true;
  return (now - m.opened_at_ms) >= t.min_off_ms;
}

inline bool relay4Warm(const Relay4Machine& m, const Relay4Timing& t, uint32_t now) {
  return m.relay_closed && (now - m.closed_at_ms) >= t.warmup_ms;
}

inline void relay4Close(Relay4Machine& m, uint32_t now) {
  m.relay_closed = true;
  m.closed_at_ms = now;
  m.closures += 1;
  m.phase = Relay4Phase::Warmup;
  m.phase_entered_ms = now;
  m.pwm = 0.0f;
  m.wait_min_off = false;
}

inline void relay4Open(Relay4Machine& m, uint32_t now) {
  m.pwm = 0.0f;
  m.relay_closed = false;
  m.phase = Relay4Phase::Off;
  m.phase_entered_ms = now;
  m.wait_min_off = false;
  m.has_opened = true;
  m.opened_at_ms = now;
}

// Apply a positive duty only after warm-up. Otherwise stay in warm-up with
// PWM held at 0. `closed_at_ms` is not restarted.
inline void relay4ApplyOn(Relay4Machine& m, const Relay4Timing& t, float duty, uint32_t now) {
  m.pending_duty = duty;
  m.wait_min_off = false;
  if (!relay4Warm(m, t, now)) {
    m.phase = Relay4Phase::Warmup;
    m.pwm = 0.0f;
    return;
  }
  m.phase = Relay4Phase::On;
  m.phase_entered_ms = now;
  m.pwm = duty;
}

inline void relay4EnterHoldoff(Relay4Machine& m, uint32_t now) {
  m.phase = Relay4Phase::Holdoff;
  m.phase_entered_ms = now;
  m.pending_duty = 0.0f;
  m.pwm = 0.0f;
  m.wait_min_off = false;
}

inline void relay4Command(Relay4Machine& m, const Relay4Timing& t, float duty, uint32_t now) {
  duty = clampUnitDuty(duty);
  if (duty > 0.0f) {
    m.pending_duty = duty;
    switch (m.phase) {
      case Relay4Phase::Off:
        if (!relay4MinOffElapsed(m, t, now)) {
          m.wait_min_off = true;
          m.pwm = 0.0f;
          m.relay_closed = false;
          return;
        }
        relay4Close(m, now);
        return;
      case Relay4Phase::Warmup:
        m.pwm = 0.0f;
        return;
      case Relay4Phase::On:
        relay4ApplyOn(m, t, duty, now);
        return;
      case Relay4Phase::Holdoff:
        relay4ApplyOn(m, t, duty, now);
        return;
    }
    return;
  }

  m.pending_duty = 0.0f;
  m.pwm = 0.0f;
  m.wait_min_off = false;
  switch (m.phase) {
    case Relay4Phase::Off:
      return;
    case Relay4Phase::Warmup:
    case Relay4Phase::On:
      relay4EnterHoldoff(m, now);
      return;
    case Relay4Phase::Holdoff:
      // A repeated zero does not restart the window. Restarting it would let
      // a stream of zeros keep the contact closed.
      return;
  }
}

inline void relay4Tick(Relay4Machine& m, const Relay4Timing& t, uint32_t now) {
  if (m.phase == Relay4Phase::Off && m.wait_min_off && m.pending_duty > 0.0f) {
    if (relay4MinOffElapsed(m, t, now)) relay4Close(m, now);
    return;
  }
  if (m.phase == Relay4Phase::Warmup) {
    if (!relay4Warm(m, t, now)) return;
    if (m.pending_duty > 0.0f) relay4ApplyOn(m, t, m.pending_duty, now);
    else relay4EnterHoldoff(m, now);
    return;
  }
  if (m.phase == Relay4Phase::Holdoff) {
    if (m.pending_duty > 0.0f) {
      relay4ApplyOn(m, t, m.pending_duty, now);
      return;
    }
    if ((now - m.phase_entered_ms) >= t.holdoff_ms) relay4Open(m, now);
  }
}

// Safety cut. PWM is cleared first. The contact opens immediately, with no
// holdoff. An already-idle OFF does not move the last opening time, so a
// repeated cut cannot stretch the minimum off-time.
inline void relay4Cut(Relay4Machine& m, uint32_t now) {
  m.pwm = 0.0f;
  const bool idle = m.phase == Relay4Phase::Off && !m.relay_closed &&
                    !(m.pending_duty > 0.0f) && !m.wait_min_off;
  m.pending_duty = 0.0f;
  m.wait_min_off = false;
  m.relay_closed = false;
  m.phase = Relay4Phase::Off;
  m.phase_entered_ms = now;
  if (idle) return;
  m.has_opened = true;
  m.opened_at_ms = now;
}

// PWM is never above 0 unless the contact has been closed for at least warmup_ms.
inline bool relay4Invariant(const Relay4Machine& m, const Relay4Timing& t, uint32_t now) {
  if (!(m.pwm > 0.0f)) return true;
  return m.relay_closed && m.phase == Relay4Phase::On &&
         (now - m.closed_at_ms) >= t.warmup_ms;
}
