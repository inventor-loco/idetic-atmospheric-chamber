#include "sensors.h"
#include <Arduino.h>
#include <OneWire.h>
#include <DallasTemperature.h>

namespace {
OneWire wire(pins::CTRL_SENSOR_1WIRE);
DallasTemperature bus(&wire);

bool romAssigned(const uint8_t rom[8]) {
  for (int i = 0; i < 8; ++i) {
    if (rom[i] != 0) return true;
  }
  return false;
}

bool romEqual(const uint8_t* a, const uint8_t* b) {
  for (int i = 0; i < 8; ++i) {
    if (a[i] != b[i]) return false;
  }
  return true;
}
}  // namespace

void Sensors::begin() {
  bus.begin();
  bus.setWaitForConversion(true);
  bus.setResolution(12);
}

SensorReadings Sensors::read() {
  SensorReadings r;
  bus.requestTemperatures();

  // TODO: assign CTRL_SENSOR_ROM. Until then the control reading stays invalid
  // and no search index is treated as the control sensor.
  const bool ctrl_assigned = romAssigned(CTRL_SENSOR_ROM);
  if (ctrl_assigned) {
    r.ctrl_c = bus.getTempC(CTRL_SENSOR_ROM);
    r.ctrl_ok = (r.ctrl_c != DEVICE_DISCONNECTED_C);
  }

  // Search order is not a stable bottom→top identity. Pin array slots to
  // ROM addresses after calibration (tools/calibrate-ds18b20.py).
  int filled = 0;
  bool all_ok = true;
  DeviceAddress addr;
  const int n = bus.getDeviceCount();
  for (int i = 0; i < n && filled < ARRAY_SENSOR_COUNT; ++i) {
    if (!bus.getAddress(addr, i)) continue;
    if (ctrl_assigned && romEqual(addr, CTRL_SENSOR_ROM)) continue;
    r.array_c[filled] = bus.getTempC(addr);
    if (r.array_c[filled] == DEVICE_DISCONNECTED_C) all_ok = false;
    ++filled;
  }
  if (filled < ARRAY_SENSOR_COUNT) all_ok = false;
  r.array_ok = all_ok;

  const bool ctrl_good = !ctrl_assigned || r.ctrl_ok;
  if (ctrl_good && r.array_ok) {
    fail_count_ = 0;
  } else {
    ++fail_count_;
  }
  return r;
}
