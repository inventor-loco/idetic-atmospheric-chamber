// sensors.h — DS18B20 reads on one bus (GPIO 4).
// The Cn² array and the control sensor share pins::CTRL_SENSOR_1WIRE.
// Which ROM is the control sensor is CTRL_SENSOR_ROM (TODO until assigned).
#pragma once
#include <math.h>
#include <stdint.h>
#include "board_config.h"

struct SensorReadings {
  float ctrl_c = NAN;                         // control sensor, by ROM when assigned
  float array_c[ARRAY_SENSOR_COUNT] = {NAN};  // vertical Cn² array, bottom→top
  bool  ctrl_ok = false;
  bool  array_ok = false;                     // true only if all array reads ok
};

class Sensors {
 public:
  void begin();

  // One conversion on the shared bus. DS18B20 12-bit conversion takes ~750 ms,
  // so call no faster than 1 Hz (CONTROL_PERIOD_MS).
  SensorReadings read();

  // Consecutive failed read cycles, used for the SENSOR_FAIL_LIMIT cutoff.
  // An unassigned control ROM is not counted as a failure.
  int consecutiveFailures() const { return fail_count_; }

 private:
  int fail_count_ = 0;
};
