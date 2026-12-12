// board_config.h — single source of GPIO numbers for the chamber module.
//
// This map is the confirmed wiring of the ESP32 DevKit V1 (30-pin) board.
// A different ESP32 module may need different wiring. Change the constants
// in this file only. Call sites use these names and do not hard-code GPIOs.
//
// The PlatformIO environments esp32dev_30p and esp32dev_38p both compile this
// map. esp32dev_30p is the confirmed DevKit V1 flavor. The 38-pin boards were
// not given a separate map.

#pragma once

#include <stdint.h>

#if !defined(BOARD_ESP32_DEV_38P) && !defined(BOARD_ESP32_DEV_30P)
#error "Define BOARD_ESP32_DEV_38P or BOARD_ESP32_DEV_30P (set in platformio.ini)"
#endif

// ---------------------------------------------------------------------------
// GPIO assignments — ESP32 DevKit V1 (30-pin)
// ---------------------------------------------------------------------------
namespace pins {
constexpr int HEATER_PWM          = 23;  // LEDC -> MCP1407 -> IRFZ44, 24 V NiChrome
constexpr int CTRL_SENSOR_1WIRE   = 4;   // DS18B20 bus, 4.7 kΩ pull-up to 3V3
constexpr int RELAY1_SPARE        = 33;  // unused / spare, digital output
constexpr int RELAY2_INLET_FANS   = 25;  // inlet fans, digital output (not LEDC)
constexpr int RELAY3_OUTLET_FANS  = 26;  // outlet fans, digital output
constexpr int RELAY4_HEATER_24V   = 27;  // 24 V supply for the heater circuit

// Not in the confirmed DevKit V1 map. Left unchanged.
constexpr int ARRAY_1WIRE         = 5;   // 5x DS18B20 Cn2 array (4.7k pullup)
constexpr int STATUS_LED          = 2;   // onboard blue LED
constexpr int THERMAL_FUSE_STAT   = 34;  // input-only, monitors 85C fuse leg
constexpr int CURRENT_SENSE_ADC   = 35;  // reserved, future current sense
}  // namespace pins

// The 12 V rail that supplies the MCP1407 is always on. It has no GPIO.

// Coil level for "relay on". The confirmed map does not state polarity.
// 1 / 0 match the Arduino HIGH / LOW values the previous fan output used
// (active-high). The heater-board bench sketch assumes active-low instead.
constexpr int RELAY_LEVEL_ON  = 1;
constexpr int RELAY_LEVEL_OFF = 0;

constexpr int relayLevel(bool on) {
  return on ? RELAY_LEVEL_ON : RELAY_LEVEL_OFF;
}

// ---------------------------------------------------------------------------
// Heater PWM (LEDC) configuration — PROJECT_SEED §4.5
// ---------------------------------------------------------------------------
constexpr int   HEATER_LEDC_CHANNEL = 0;
constexpr int   HEATER_PWM_FREQ_HZ  = 200;   // within 100–500 Hz band
constexpr int   HEATER_PWM_RES_BITS = 10;    // 0..1023 duty resolution

// ---------------------------------------------------------------------------
// Safety limits — PROJECT_SEED §5/§8. Firmware-enforced, independent of MQTT.
// ---------------------------------------------------------------------------
constexpr float CTRL_OVERTEMP_C       = 90.0f;  // control sensor hard cutoff
constexpr float ARRAY_OVERTEMP_C      = 60.0f;  // PMMA wall protection
constexpr uint32_t MQTT_TIMEOUT_MS    = 30000;  // -> SAFE_OFF if exceeded
constexpr int   SENSOR_FAIL_LIMIT     = 5;      // consecutive 1-Wire errors

// ---------------------------------------------------------------------------
// Timing
// ---------------------------------------------------------------------------
constexpr uint32_t CONTROL_PERIOD_MS  = 1000;   // 1 Hz (DS18B20 conversion)
constexpr int   ARRAY_SENSOR_COUNT    = 5;
