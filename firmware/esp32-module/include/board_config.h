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
constexpr int CTRL_SENSOR_1WIRE   = 4;   // every DS18B20, 4.7 kΩ pull-up to 3V3
constexpr int RELAY1_SPARE        = 33;  // unused / spare, digital output
constexpr int RELAY2_INLET_FANS   = 25;  // inlet fans: mix gases inside the chamber
constexpr int RELAY3_OUTLET_FANS  = 26;  // outlet fans: clear-up / discharge gases
constexpr int RELAY4_HEATER_24V   = 27;  // mains input of this module's 24 V supply
constexpr int STATUS_LED          = 2;   // onboard LED on the DevKit V1
}  // namespace pins

// The 12 V rail supplies the MCP1407 and is always on. It has no GPIO.
// The ESP32 has its own supply (for example a USB hub). It is not fed from
// that rail or from a 5 V output of the control box.

// Active-low relays: ON drives the pin to GND.
// RELAY_LEVEL_ON = LOW (0), RELAY_LEVEL_OFF = HIGH (1). board_config.h does
// not include Arduino.h. Write RELAY_LEVEL_OFF before pinMode(OUTPUT).
constexpr int RELAY_LEVEL_ON  = 0;
constexpr int RELAY_LEVEL_OFF = 1;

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
// Hard safety limits. Placeholders, TODO: Vicente has not set the real numbers.
// cmd/limits may tighten these and must not loosen them.
// ---------------------------------------------------------------------------
constexpr float    HARD_TEMP_MAX_C          = 60.0f;     // TODO °C
constexpr float    MAX_DUTY                 = 1.0f;      // TODO absolute ceiling
constexpr uint32_t MAX_HEATER_ON_MS         = 3600000;   // TODO continuous on
constexpr uint32_t HEARTBEAT_TIMEOUT_MS     = 10000;     // TODO placeholder
constexpr uint32_t SENSOR_LOSS_TIMEOUT_MS   = 10000;     // TODO placeholder

// Relay 4 switches the 220 VAC mains input of this module's own 24 V 8.4 A
// switching supply. It does not switch the 24 V output. Closing it power-cycles
// the supply (inrush and start-up). These three are placeholders, TODO: Vicente
// tunes them on the bench. cmd/limits must not shorten warmup or min-off below
// these compiled values. Holdoff is wear management, not a safety floor: it may
// move either way inside [RELAY_HOLDOFF_MIN_MS, RELAY_HOLDOFF_MAX_MS].
constexpr uint32_t SUPPLY_WARMUP_MS         = 1000;      // TODO ms before PWM
constexpr uint32_t RELAY_HOLDOFF_MS         = 60000;     // TODO ms, stay closed after PWM 0
constexpr uint32_t RELAY_MIN_OFF_MS         = 5000;      // TODO ms between openings
constexpr uint32_t RELAY_HOLDOFF_MIN_MS     = 10000;     // 10 s
constexpr uint32_t RELAY_HOLDOFF_MAX_MS     = 600000;    // 10 min

constexpr uint32_t CONTROL_PERIOD_MS = 1000;  // DS18B20 publish cadence
constexpr int      MAX_DS18B20       = 8;
