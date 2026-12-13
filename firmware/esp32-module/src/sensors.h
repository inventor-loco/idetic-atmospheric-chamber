// sensors.h — every DS18B20 on the one GPIO 4 bus, tagged by ROM.
#pragma once
#include <math.h>
#include <stdint.h>
#include "board_config.h"

struct SensorSample {
  uint8_t rom[8] = {};
  float c = NAN;
  bool ok = false;
};

struct SensorReadings {
  SensorSample sample[MAX_DS18B20] = {};
  int count = 0;
  int valid_count = 0;
  float max_valid_c = NAN;
  bool any_valid = false;
};

class Sensors {
 public:
  void begin();
  SensorReadings read();
};
