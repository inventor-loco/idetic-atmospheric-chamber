#include "safety.h"

const char* faultBitName(uint32_t bit) {
  switch (bit) {
    case FAULT_OVERTEMP:    return "OVERTEMP";
    case FAULT_HEARTBEAT:   return "HEARTBEAT";
    case FAULT_SENSOR_LOSS: return "SENSOR_LOSS";
    case FAULT_ON_TIME:     return "ON_TIME";
    default:                return "UNKNOWN";
  }
}
