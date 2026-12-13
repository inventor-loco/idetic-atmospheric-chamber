#include "sensors.h"
#include <Arduino.h>
#include <OneWire.h>
#include <DallasTemperature.h>

namespace {
OneWire wire(pins::CTRL_SENSOR_1WIRE);
DallasTemperature bus(&wire);
}  // namespace

void Sensors::begin() {
  bus.begin();
  bus.setWaitForConversion(true);
  bus.setResolution(12);
}

SensorReadings Sensors::read() {
  SensorReadings r;
  bus.requestTemperatures();
  const int found = bus.getDeviceCount();
  for (int i = 0; i < found && r.count < MAX_DS18B20; ++i) {
    DeviceAddress addr;
    if (!bus.getAddress(addr, i)) continue;
    SensorSample& s = r.sample[r.count++];
    for (int b = 0; b < 8; ++b) s.rom[b] = addr[b];
    s.c = bus.getTempC(addr);
    s.ok = (s.c != DEVICE_DISCONNECTED_C);
    if (!s.ok) continue;
    if (!r.any_valid || s.c > r.max_valid_c) r.max_valid_c = s.c;
    r.any_valid = true;
    ++r.valid_count;
  }
  return r;
}
