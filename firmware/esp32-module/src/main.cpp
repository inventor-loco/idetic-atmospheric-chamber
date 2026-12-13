// main.cpp — command-driven chamber module.
//
// Executes heater, fan, and spare commands and publishes DS18B20 readings.
// Session sequences stay on the Pi. The safety layer below is the exception:
// it can cut the heater, and it does not move the fans. See ARCHITECTURE.md.

#include <Arduino.h>
#include <WiFi.h>
#include "board_config.h"
#include "state_machine.h"
#include "sensors.h"
#include "heater.h"
#include "fan.h"
#include "safety.h"
#include "mqtt_client.h"
#include "ota.h"

namespace {
Sensors sensors;
Heater heater;
Fan fan;
MqttClient mqtt;
Ota ota;

uint32_t last_publish_ms = 0;
uint32_t last_heartbeat_ms = 0;
uint32_t last_valid_ms = 0;
uint32_t heater_on_since = 0;
uint32_t latched = 0;
bool limits_clamped = false;
bool ota_pending = false;
Command ota_req;

HardLimits hardLimits() {
  return {HARD_TEMP_MAX_C, MAX_DUTY, MAX_HEATER_ON_MS, HEARTBEAT_TIMEOUT_MS,
          SENSOR_LOSS_TIMEOUT_MS, SUPPLY_WARMUP_MS, RELAY_MIN_OFF_MS, RELAY_HOLDOFF_MS};
}

HardLimits effective = {};

void pushTiming() {
  heater.setTiming({effective.supply_warmup_ms, effective.relay_holdoff_ms,
                    effective.relay_min_off_ms});
}

SensorReadings last = {};

uint32_t ageMs(uint32_t since, uint32_t now) { return now - since; }

SafetyView viewAt(uint32_t now) {
  SafetyView v;
  v.any_valid = last.any_valid;
  v.max_valid_c = last.max_valid_c;
  v.ms_since_valid = ageMs(last_valid_ms, now);
  v.ms_since_heartbeat = ageMs(last_heartbeat_ms, now);
  v.heater_on = heater.pwm() > 0.0f;
  v.heater_on_ms = v.heater_on ? ageMs(heater_on_since, now) : 0;
  v.latched = latched;
  return v;
}

void noteHeater(uint32_t now) {
  if (heater.pwm() > 0.0f) {
    if (heater_on_since == 0) heater_on_since = now;
  } else {
    heater_on_since = 0;
  }
}

SafetyDecision applySafety(uint32_t now) {
  SafetyDecision d = evaluateSafetyPolicy(effective, viewAt(now));
  latched = d.latch;
  if (!d.cut_heater) return d;
  const bool busy = heater.pwm() > 0.0f || heater.supplyOn() || heater.pendingDuty() > 0.0f ||
                    heater.relay4WaitMinOff();
  if (!busy) return d;
  const float value = last.max_valid_c;
  heater.cut(now);
  noteHeater(now);
  if (d.active & FAULT_OVERTEMP) mqtt.publishFault("OVERTEMP", value, now / 1000);
  else if (d.active & FAULT_HEARTBEAT) mqtt.publishFault("HEARTBEAT", 0.0f, now / 1000);
  else if (d.active & FAULT_SENSOR_LOSS) mqtt.publishFault("SENSOR_LOSS", 0.0f, now / 1000);
  else if (d.active & FAULT_ON_TIME) mqtt.publishFault("ON_TIME", 0.0f, now / 1000);
  return d;
}

bool heaterAllowed(uint32_t now) {
  SafetyView v = viewAt(now);
  if (latched & FAULT_OVERTEMP) return false;
  if (v.ms_since_heartbeat > effective.heartbeat_timeout_ms) return false;
  if (v.ms_since_valid > effective.sensor_loss_timeout_ms) return false;
  return true;
}

void onCommand(const Command& c) {
  const uint32_t now = millis();
  switch (c.type) {
    case Command::HEATER: {
      if (c.duty > 0.0f && !heaterAllowed(now)) break;
      const float duty = clampDuty(c.duty, effective.max_duty);
      heater.setDuty(duty, now);
      noteHeater(now);
      break;
    }
    case Command::FAN_IN:
      fan.setInlet(c.relay_on);
      break;
    case Command::FAN_OUT:
      fan.setOutlet(c.relay_on);
      break;
    case Command::SPARE:
      fan.setSpare(c.relay_on);
      break;
    case Command::HEARTBEAT:
      last_heartbeat_ms = now;
      break;
    case Command::RESET_FAULT:
      if (resetFaultAllowed(latched, viewAt(now), effective)) latched = 0;
      break;
    case Command::LIMITS: {
      LimitUpdate u = applyLimits(hardLimits(), effective, c.limits);
      effective = u.effective;
      pushTiming();
      if (u.clamped) limits_clamped = true;
      break;
    }
    case Command::STOP:
      heater.setDuty(0.0f, now);
      noteHeater(now);
      break;
    case Command::OTA:
      if (heater.pwm() == 0.0f && !heater.supplyOn() && !(heater.pendingDuty() > 0.0f)) {
        ota_req = c;
        ota_pending = true;
      } else {
        mqtt.publishOta("REJECTED", 0, "heater_on", c.ota_version.c_str());
      }
      break;
    default:
      break;
  }
}

State reportedState() {
  if (latched & FAULT_OVERTEMP) return State::FAULT;
  if (heater.pwm() > 0.0f) return State::ON;
  return State::OFF;
}
}  // namespace

void setup() {
  Serial.begin(115200);
  pinMode(pins::STATUS_LED, OUTPUT);
  effective = hardLimits();
  const uint32_t now = millis();
  last_heartbeat_ms = now;
  last_valid_ms = now;

  sensors.begin();
  heater.begin();
  pushTiming();
  fan.begin();
  mqtt.begin(onCommand);
  ota.begin([](const char* phase, int progress, const char* err) {
    mqtt.publishOta(phase, progress, err, ota_req.ota_version.c_str());
  });
  Serial.printf("chamber module %s fw %s booted\n", MODULE_ID, CHAMBER_FW_VERSION);
}

void loop() {
  mqtt.loop();

  if (ota_pending) {
    ota_pending = false;
    const uint32_t now = millis();
    heater.cut(now);
    noteHeater(now);
    ota.run(ota_req.ota_url, ota_req.ota_md5, ota_req.ota_size);
    return;
  }

  uint32_t now = millis();
  heater.tick(now);
  noteHeater(now);

  if (now - last_publish_ms < CONTROL_PERIOD_MS) {
    applySafety(now);
    return;
  }
  last_publish_ms = now;

  last = sensors.read();
  now = millis();
  if (last.any_valid) last_valid_ms = now;
  heater.tick(now);
  noteHeater(now);
  const SafetyDecision d = applySafety(now);

  mqtt.publishTemps(last, now / 1000);
  StatusReport s;
  s.state = stateName(reportedState());
  s.duty = heater.pwm();
  s.pending_duty = heater.pendingDuty();
  s.relay4 = heater.relay4Name();
  s.relay4_closures = heater.relay4Closures();
  s.relay4_wait_min_off = heater.relay4WaitMinOff();
  s.fan_in = fan.inletOn();
  s.fan_out = fan.outletOn();
  s.relay_spare = fan.spareOn();
  s.relay_heater = heater.supplyOn();
  s.faults = d.active;
  s.uptime_s = now / 1000;
  s.rssi = WiFi.RSSI();
  s.limits_clamped = limits_clamped;
  mqtt.publishStatus(s);
  digitalWrite(pins::STATUS_LED, mqtt.connected() ? HIGH : LOW);
}
