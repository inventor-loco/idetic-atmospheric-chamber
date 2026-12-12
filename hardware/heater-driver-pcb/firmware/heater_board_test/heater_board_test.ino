/*
 * heater_board_test.ino
 * ---------------------------------------------------------------------------
 * Bench test for the atmospheric-chamber heater driver board
 * (ESP32 DevKit V1, 30-pin, ESP32-WROOM, USB-C).
 *
 *   Pin numbers match firmware/esp32-module/include/board_config.h
 *   (ESP32 DevKit V1). This sketch does not include that header.
 *   - Relay 1 GPIO33 : spare (unused)
 *   - Relay 2 GPIO25 : inlet fans
 *   - Relay 3 GPIO26 : outlet fans
 *   - Relay 4 GPIO27 : 24 V supply for the heater circuit
 *   - DS18B20 bus    : GPIO4 with 4.7 kOhm pull-up to 3V3 (0, 1 or several sensors)
 *   - Heater PWM     : GPIO23 LEDC -> MCP1407 input (non-inverting, 10 kOhm pull-down)
 *                      -> IRFZ44 low-side MOSFET on the 24 V NiChrome rail.
 *                      Test load: 24 V LED strip.
 *   - 12 V MCP1407 supply is always on (not switched).
 *   RELAY_ACTIVE_LOW below is this sketch's assumption, not a confirmed value.
 *   The chamber firmware drives the same coils active-high.
 *
 * Self-contained: uses only the ESP32 Arduino core, no OneWire or
 * DallasTemperature library. The 1-Wire master is bit-banged here.
 *
 * Test sequence
 *   setup(): banner -> relay test -> DS18B20 search / write / read test
 *            -> "HAPPY 2027" in Morse code on the PWM output
 *   loop() : re-read temperatures -> Morse message again
 *            (relay test repeated every RELAY_TEST_EVERY_N_CYCLES cycles, 0 = never)
 *
 * Wiring note for the LED-strip test: the 24 V strip needs its own 24 V supply
 * on the MOSFET drain side, with grounds common to the board. The MCP1407 VDD
 * stays on 12 V.
 *
 * Builds with ESP32 Arduino core 2.x, 3.x and 4.x.
 * ---------------------------------------------------------------------------
 */

#include <Arduino.h>

// ===========================================================================
// Configuration
// ===========================================================================

// --- Serial ---
static const uint32_t SERIAL_BAUD = 115200;

// --- Relays ---
static const uint8_t  RELAY_PINS[]       = {33, 25, 26, 27};
static const uint8_t  RELAY_COUNT        = sizeof(RELAY_PINS) / sizeof(RELAY_PINS[0]);
static const bool     RELAY_ACTIVE_LOW   = true;   // sketch assumption, not confirmed; chamber firmware is active-high
static const uint32_t RELAY_ON_MS        = 1000;   // time each relay stays on
static const uint32_t RELAY_PAUSE_MS     = 300;    // pause after switching it off
static const uint16_t RELAY_TEST_EVERY_N_CYCLES = 0; // 0 = relay test only at boot

// --- DS18B20 / 1-Wire ---
static const uint8_t  ONEWIRE_PIN            = 4;
static const uint8_t  MAX_SENSORS            = 8;
static const uint8_t  DS18B20_FAMILY_CODE    = 0x28;
static const uint8_t  TEST_TH                = 0x55;  // recognizable scratchpad test pattern
static const uint8_t  TEST_TL                = 0xAA;
static const uint8_t  CONFIG_12BIT           = 0x7F;  // R1:R0 = 11 -> 12-bit resolution
static const uint32_t CONVERSION_TIMEOUT_MS  = 800;   // 12-bit conversion takes <= 750 ms
static const bool     COPY_TO_EEPROM         = false; // true: Copy Scratchpad (wears EEPROM) + Recall E2 check

// --- PWM output / Morse ---
static const uint8_t  PWM_PIN            = 23;
static const uint32_t PWM_FREQ_HZ        = 1000;  // 1 kHz: far below the MCP1407/IRFZ44 switching limits,
                                                  // no visible flicker on an LED strip, and slow enough that
                                                  // gate rise/fall times are negligible against the period
static const uint8_t  PWM_RES_BITS       = 8;     // duty 0..255
static const uint8_t  PWM_LEDC_CHANNEL   = 0;     // only used by core 2.x
static const uint32_t PWM_FULL_SCALE     = (1UL << PWM_RES_BITS) - 1;
static const uint8_t  PULSE_MIN_PERCENT  = 25;    // random level per Morse mark: 25..100 %
static const uint8_t  PULSE_MAX_PERCENT  = 100;
static const uint32_t MORSE_UNIT_MS      = 150;   // dot length; ~8 WPM
static const char     MORSE_MESSAGE[]    = "HAPPY 2027";
static const uint32_t CYCLE_PAUSE_MS     = 3000;  // pause between loop cycles

// ===========================================================================
// Relay control
// ===========================================================================

static uint8_t relayLevel(bool on) {
  bool high = RELAY_ACTIVE_LOW ? !on : on;
  return high ? HIGH : LOW;
}

// Preload the inactive level into the output latch BEFORE enabling the driver,
// so the relays do not click while the ESP32 boots or the pins are configured.
static void relaysBegin() {
  for (uint8_t i = 0; i < RELAY_COUNT; i++) {
    digitalWrite(RELAY_PINS[i], relayLevel(false));
    pinMode(RELAY_PINS[i], OUTPUT);
    digitalWrite(RELAY_PINS[i], relayLevel(false));
  }
}

static void relaySet(uint8_t index, bool on) {
  digitalWrite(RELAY_PINS[index], relayLevel(on));
}

static void relaysAllOff() {
  for (uint8_t i = 0; i < RELAY_COUNT; i++) relaySet(i, false);
}

static void runRelayTest() {
  Serial.println();
  Serial.println(F("=== Relay test ==="));
  for (uint8_t i = 0; i < RELAY_COUNT; i++) {
    Serial.printf("Relay %u (GPIO%u): ON\n", i + 1, RELAY_PINS[i]);
    relaySet(i, true);
    delay(RELAY_ON_MS);
    relaySet(i, false);
    Serial.printf("Relay %u (GPIO%u): OFF\n", i + 1, RELAY_PINS[i]);
    delay(RELAY_PAUSE_MS);
  }
  relaysAllOff();
  Serial.println(F("Relay test done, all relays off."));
}

// ===========================================================================
// 1-Wire master (bit-banged, open drain)
// Timings follow the DS18B20 datasheet "1-Wire Signaling" section (standard speed).
// Interrupts are disabled only inside each critical time slot.
// ===========================================================================

static portMUX_TYPE owMux = portMUX_INITIALIZER_UNLOCKED;

// Open-drain: drive LOW actively, release by switching to input (pull-up raises the line).
// Latch LOW first so enabling the output never drives the line HIGH.
static inline void owDriveLow() { digitalWrite(ONEWIRE_PIN, LOW); pinMode(ONEWIRE_PIN, OUTPUT); }
static inline void owRelease()  { pinMode(ONEWIRE_PIN, INPUT); }
static inline bool owReadLine() { return digitalRead(ONEWIRE_PIN) != 0; }

// Reset pulse >= 480 us, then release; the slave answers with a presence pulse
// 15..60 us after the release, lasting 60..240 us. Sampled ~70 us after release.
static bool owReset() {
  portENTER_CRITICAL(&owMux);
  owDriveLow();
  delayMicroseconds(500);          // reset LOW (spec >= 480 us)
  owRelease();
  delayMicroseconds(70);           // sample point inside the presence pulse
  bool presence = !owReadLine();
  portEXIT_CRITICAL(&owMux);
  delayMicroseconds(430);          // finish the >= 480 us recovery window

  if (!owReadLine()) presence = false;  // line stuck LOW -> short or no pull-up, not a device
  return presence;
}

// Write slot >= 60 us + >= 1 us recovery.
//   write 1: LOW 1..15 us, release for the rest
//   write 0: LOW 60..120 us
static void owWriteBit(bool bit) {
  portENTER_CRITICAL(&owMux);
  owDriveLow();
  if (bit) {
    delayMicroseconds(6);
    owRelease();
    delayMicroseconds(64);
  } else {
    delayMicroseconds(60);
    owRelease();
    delayMicroseconds(10);
  }
  portEXIT_CRITICAL(&owMux);
}

// Read slot: master LOW >= 1 us, release; the slave holds the line LOW for a 0.
// The master must sample within 15 us from the start of the slot.
static bool owReadBit() {
  portENTER_CRITICAL(&owMux);
  owDriveLow();
  delayMicroseconds(3);
  owRelease();
  delayMicroseconds(8);            // sample ~11 us after slot start (+ pinMode overhead)
  bool bit = owReadLine();
  portEXIT_CRITICAL(&owMux);
  delayMicroseconds(55);           // complete slot + recovery
  return bit;
}

static void owWriteByte(uint8_t value) {   // LSB first
  for (uint8_t i = 0; i < 8; i++) {
    owWriteBit(value & 0x01);
    value >>= 1;
  }
}

static uint8_t owReadByte() {              // LSB first
  uint8_t value = 0;
  for (uint8_t i = 0; i < 8; i++) {
    if (owReadBit()) value |= (1 << i);
  }
  return value;
}

// Dallas/Maxim CRC8: polynomial x^8 + x^5 + x^4 + 1 (reflected 0x8C).
static uint8_t crc8(const uint8_t *data, uint8_t len) {
  uint8_t crc = 0;
  for (uint8_t j = 0; j < len; j++) {
    uint8_t inByte = data[j];
    for (uint8_t i = 0; i < 8; i++) {
      uint8_t mix = (crc ^ inByte) & 0x01;
      crc >>= 1;
      if (mix) crc ^= 0x8C;
      inByte >>= 1;
    }
  }
  return crc;
}

// ===========================================================================
// 1-Wire ROM Search (Maxim AN187)
// ===========================================================================

struct SearchState {
  uint8_t rom[8];
  uint8_t lastDiscrepancy;
  bool    lastDeviceFlag;
};

static SearchState searchState;

static void searchReset() {
  memset(searchState.rom, 0, sizeof(searchState.rom));
  searchState.lastDiscrepancy = 0;
  searchState.lastDeviceFlag = false;
}

// Returns true and fills searchState.rom with the next device found.
static bool searchNext() {
  if (searchState.lastDeviceFlag) return false;
  if (!owReset()) {
    searchState.lastDiscrepancy = 0;
    return false;
  }
  owWriteByte(0xF0);  // Search ROM

  uint8_t idBitNumber = 1;
  uint8_t lastZero = 0;
  uint8_t romByteNumber = 0;
  uint8_t romByteMask = 1;

  while (romByteNumber < 8) {
    bool idBit    = owReadBit();
    bool cmpIdBit = owReadBit();
    bool direction;

    if (idBit && cmpIdBit) return false;  // no devices responding

    if (idBit != cmpIdBit) {
      direction = idBit;                  // all remaining devices agree on this bit
    } else {
      // Discrepancy: devices with both 0 and 1 at this bit position
      if (idBitNumber < searchState.lastDiscrepancy) {
        direction = (searchState.rom[romByteNumber] & romByteMask) != 0;  // repeat previous path
      } else {
        direction = (idBitNumber == searchState.lastDiscrepancy);          // equal -> take 1, greater -> take 0
      }
      if (!direction) lastZero = idBitNumber;
    }

    if (direction) searchState.rom[romByteNumber] |= romByteMask;
    else           searchState.rom[romByteNumber] &= ~romByteMask;

    owWriteBit(direction);

    idBitNumber++;
    romByteMask <<= 1;
    if (romByteMask == 0) {
      romByteNumber++;
      romByteMask = 1;
    }
  }

  searchState.lastDiscrepancy = lastZero;
  if (searchState.lastDiscrepancy == 0) searchState.lastDeviceFlag = true;
  return true;
}

// ===========================================================================
// DS18B20 commands
// ===========================================================================

static const uint8_t CMD_SKIP_ROM         = 0xCC;
static const uint8_t CMD_MATCH_ROM        = 0x55;
static const uint8_t CMD_CONVERT_T        = 0x44;
static const uint8_t CMD_WRITE_SCRATCHPAD = 0x4E;
static const uint8_t CMD_READ_SCRATCHPAD  = 0xBE;
static const uint8_t CMD_COPY_SCRATCHPAD  = 0x48;
static const uint8_t CMD_RECALL_E2        = 0xB8;
static const uint8_t CMD_READ_POWER       = 0xB4;

static const uint8_t SCRATCHPAD_SIZE = 9;

struct Sensor {
  uint8_t rom[8];
};

static Sensor  sensors[MAX_SENSORS];
static uint8_t sensorCount = 0;

static void selectSensor(uint8_t index) {
  owWriteByte(CMD_MATCH_ROM);
  for (uint8_t i = 0; i < 8; i++) owWriteByte(sensors[index].rom[i]);
}

static void printRom(const uint8_t *rom) {
  for (uint8_t i = 0; i < 8; i++) Serial.printf("%02X%s", rom[i], i < 7 ? ":" : "");
}

static const char *familyName(uint8_t family) {
  switch (family) {
    case 0x28: return "DS18B20";
    case 0x10: return "DS18S20";
    case 0x22: return "DS1822";
    default:   return "unknown family";
  }
}

// Read Scratchpad into buf; returns true if the CRC matches.
static bool readScratchpad(uint8_t index, uint8_t *buf) {
  if (!owReset()) return false;
  selectSensor(index);
  owWriteByte(CMD_READ_SCRATCHPAD);
  for (uint8_t i = 0; i < SCRATCHPAD_SIZE; i++) buf[i] = owReadByte();
  owReset();  // abort the read (bytes after the CRC would otherwise repeat)
  return crc8(buf, 8) == buf[8];
}

static void writeScratchpad(uint8_t index, uint8_t th, uint8_t tl, uint8_t config) {
  if (!owReset()) return;
  selectSensor(index);
  owWriteByte(CMD_WRITE_SCRATCHPAD);
  owWriteByte(th);
  owWriteByte(tl);
  owWriteByte(config);
  owReset();
}

// --- Discovery ---
static void discoverSensors() {
  Serial.println();
  Serial.println(F("=== DS18B20 search (GPIO4) ==="));
  sensorCount = 0;

  bool busHigh = owReadLine();
  Serial.printf("Bus idle level: %s\n", busHigh ? "HIGH (pull-up OK)" : "LOW (check pull-up / short / wiring)");
  Serial.printf("Presence pulse: %s\n", owReset() ? "detected" : "none");

  searchReset();
  uint8_t found = 0;
  while (searchNext()) {
    found++;
    bool ok = (crc8(searchState.rom, 7) == searchState.rom[7]);
    Serial.printf("  Device %u ROM ", found);
    printRom(searchState.rom);
    Serial.printf("  family 0x%02X (%s)  CRC %s\n", searchState.rom[0], familyName(searchState.rom[0]), ok ? "OK" : "FAIL");
    if (!ok) {
      Serial.println(F("    -> ROM CRC failed, device ignored"));
      continue;
    }
    if (searchState.rom[0] != DS18B20_FAMILY_CODE) {
      Serial.println(F("    -> not a DS18B20, device ignored"));
      continue;
    }
    if (sensorCount < MAX_SENSORS) {
      memcpy(sensors[sensorCount].rom, searchState.rom, 8);
      sensorCount++;
    }
  }
  if (found > MAX_SENSORS) Serial.printf("  (only the first %u devices are kept)\n", MAX_SENSORS);
  Serial.printf("1-Wire devices found: %u, DS18B20 sensors kept: %u\n", found, sensorCount);
  if (sensorCount == 0) Serial.println(F("No DS18B20 on GPIO4. Sensor tests skipped."));
}

// --- Write test ---
static void testScratchpadWrite(uint8_t index) {
  uint8_t sp[SCRATCHPAD_SIZE];
  Serial.printf("Sensor %u write test: TH=0x%02X TL=0x%02X config=0x%02X (12-bit)\n",
                index + 1, TEST_TH, TEST_TL, CONFIG_12BIT);
  writeScratchpad(index, TEST_TH, TEST_TL, CONFIG_12BIT);

  if (!readScratchpad(index, sp)) {
    Serial.println(F("  Read Scratchpad CRC FAIL -> write test FAILED"));
    return;
  }
  bool match = (sp[2] == TEST_TH) && (sp[3] == TEST_TL) && (sp[4] == CONFIG_12BIT);
  Serial.printf("  Read back: TH=0x%02X TL=0x%02X config=0x%02X  CRC OK  -> %s\n",
                sp[2], sp[3], sp[4], match ? "PASS" : "MISMATCH");

  if (COPY_TO_EEPROM) {
    if (!owReset()) return;
    selectSensor(index);
    owWriteByte(CMD_COPY_SCRATCHPAD);
    delay(12);  // EEPROM write takes up to 10 ms (needs strong pull-up in parasite mode)
    owReset();

    if (!owReset()) return;
    selectSensor(index);
    owWriteByte(CMD_RECALL_E2);
    uint32_t t0 = millis();
    while (!owReadBit() && millis() - t0 < 20) { /* device reads 0 while busy */ }

    if (readScratchpad(index, sp)) {
      bool same = (sp[2] == TEST_TH) && (sp[3] == TEST_TL) && (sp[4] == CONFIG_12BIT);
      Serial.printf("  Copy to EEPROM + Recall E2: TH=0x%02X TL=0x%02X config=0x%02X -> %s\n",
                    sp[2], sp[3], sp[4], same ? "PASS" : "MISMATCH");
    } else {
      Serial.println(F("  Recall E2 readback CRC FAIL"));
    }
  }
}

// --- Power supply mode ---
static bool isParasitePowered(uint8_t index) {
  if (!owReset()) return false;
  selectSensor(index);
  owWriteByte(CMD_READ_POWER);
  bool powered = owReadBit();  // externally powered devices answer 1, parasite devices pull LOW (0)
  owReset();
  return !powered;
}

// --- Temperature conversion and read ---
// Returns true if at least one conversion was started.
static bool startConversionAll() {
  if (!owReset()) return false;
  owWriteByte(CMD_SKIP_ROM);
  owWriteByte(CMD_CONVERT_T);
  return true;
}

static void waitForConversion(bool anyParasite) {
  if (anyParasite) {
    // In parasite mode the bus must be held HIGH by a strong pull-up and the
    // device does not signal completion, so just wait the maximum time.
    delay(750);
    return;
  }
  uint32_t t0 = millis();
  while (!owReadBit() && millis() - t0 < CONVERSION_TIMEOUT_MS) {
    delay(5);  // externally powered devices read 0 until the conversion is done
  }
}

static float decodeTemperature(const uint8_t *sp) {
  int16_t raw = (int16_t)((uint16_t)sp[1] << 8 | sp[0]);
  return raw / 16.0f;
}

static void printTemperatures(bool heading) {
  if (heading) {
    Serial.println();
    Serial.println(F("=== DS18B20 temperature read ==="));
  }
  if (sensorCount == 0) {
    Serial.println(F("No sensors to read."));
    return;
  }

  bool anyParasite = false;
  for (uint8_t i = 0; i < sensorCount; i++) {
    if (isParasitePowered(i)) anyParasite = true;
  }
  if (!startConversionAll()) {
    Serial.println(F("No presence pulse before Convert T."));
    return;
  }
  waitForConversion(anyParasite);

  for (uint8_t i = 0; i < sensorCount; i++) {
    uint8_t sp[SCRATCHPAD_SIZE];
    Serial.printf("Sensor %u [", i + 1);
    printRom(sensors[i].rom);
    Serial.print(F("]: "));
    if (!readScratchpad(i, sp)) {
      Serial.println(F("scratchpad CRC FAIL / no response"));
      continue;
    }
    uint16_t raw = (uint16_t)sp[1] << 8 | sp[0];
    Serial.printf("%.4f C", decodeTemperature(sp));
    if (raw == 0x0550) Serial.print(F("  (85.0 C = power-on default: conversion not done?)"));
    Serial.println();
  }
}

static void runSensorTest() {
  discoverSensors();
  if (sensorCount == 0) return;

  Serial.println();
  Serial.println(F("=== DS18B20 scratchpad write test ==="));
  for (uint8_t i = 0; i < sensorCount; i++) testScratchpadWrite(i);
  if (!COPY_TO_EEPROM) Serial.println(F("(Copy Scratchpad to EEPROM skipped: COPY_TO_EEPROM = false)"));

  Serial.println();
  Serial.println(F("=== DS18B20 power supply ==="));
  for (uint8_t i = 0; i < sensorCount; i++) {
    Serial.printf("Sensor %u: %s\n", i + 1,
                  isParasitePowered(i) ? "PARASITE power" : "external power (normal)");
  }

  printTemperatures(true);
}

// ===========================================================================
// PWM output (LEDC), core 2.x / 3.x+ compatible
// ===========================================================================

static void pwmBegin() {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(PWM_PIN, PWM_FREQ_HZ, PWM_RES_BITS);
#else
  ledcSetup(PWM_LEDC_CHANNEL, PWM_FREQ_HZ, PWM_RES_BITS);
  ledcAttachPin(PWM_PIN, PWM_LEDC_CHANNEL);
#endif
}

static void pwmWrite(uint32_t duty) {
  if (duty > PWM_FULL_SCALE) duty = PWM_FULL_SCALE;
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(PWM_PIN, duty);
#else
  ledcWrite(PWM_LEDC_CHANNEL, duty);
#endif
}

static void pwmOff() { pwmWrite(0); }

static uint32_t randomPulseDuty(uint8_t &percentOut) {
  uint8_t span = PULSE_MAX_PERCENT - PULSE_MIN_PERCENT + 1;
  percentOut = PULSE_MIN_PERCENT + (uint8_t)(esp_random() % span);
  return (PWM_FULL_SCALE * percentOut + 50) / 100;
}

// ===========================================================================
// Morse code
// ===========================================================================

struct MorseEntry {
  char        c;
  const char *code;
};

static const MorseEntry MORSE_TABLE[] = {
  {'A', ".-"},    {'B', "-..."},  {'C', "-.-."},  {'D', "-.."},   {'E', "."},
  {'F', "..-."},  {'G', "--."},   {'H', "...."},  {'I', ".."},    {'J', ".---"},
  {'K', "-.-"},   {'L', ".-.."},  {'M', "--"},    {'N', "-."},    {'O', "---"},
  {'P', ".--."},  {'Q', "--.-"},  {'R', ".-."},   {'S', "..."},   {'T', "-"},
  {'U', "..-"},   {'V', "...-"},  {'W', ".--"},   {'X', "-..-"},  {'Y', "-.--"},
  {'Z', "--.."},
  {'0', "-----"}, {'1', ".----"}, {'2', "..---"}, {'3', "...--"}, {'4', "....-"},
  {'5', "....."}, {'6', "-...."}, {'7', "--..."}, {'8', "---.."}, {'9', "----."},
};
static const uint8_t MORSE_TABLE_SIZE = sizeof(MORSE_TABLE) / sizeof(MORSE_TABLE[0]);

static const char *morseFor(char c) {
  if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
  for (uint8_t i = 0; i < MORSE_TABLE_SIZE; i++) {
    if (MORSE_TABLE[i].c == c) return MORSE_TABLE[i].code;
  }
  return nullptr;
}

static void morseMark(bool dash) {
  uint8_t percent;
  uint32_t duty = randomPulseDuty(percent);
  pwmWrite(duty);
  Serial.printf("%c(%u%%) ", dash ? '-' : '.', percent);
  delay((dash ? 3 : 1) * MORSE_UNIT_MS);
  pwmOff();
}

static void morseLetter(char c, const char *code) {
  Serial.printf("  %c  %-5s  ", c, code);
  for (const char *p = code; *p; p++) {
    morseMark(*p == '-');
    if (*(p + 1)) delay(1 * MORSE_UNIT_MS);  // gap between marks of one character
  }
  Serial.println();
}

// Standard timing: dot 1, dash 3, intra-character gap 1, letter gap 3, word gap 7 units.
static void playMorse(const char *message) {
  Serial.println();
  Serial.printf("=== PWM Morse: \"%s\" (GPIO%u, %lu Hz, %u-bit) ===\n",
                message, PWM_PIN, (unsigned long)PWM_FREQ_HZ, PWM_RES_BITS);
  bool pendingLetterGap = false;
  for (const char *p = message; *p; p++) {
    if (*p == ' ') {
      Serial.println(F("  (word gap)"));
      delay(7 * MORSE_UNIT_MS);
      pendingLetterGap = false;
      continue;
    }
    const char *code = morseFor(*p);
    if (!code) continue;
    if (pendingLetterGap) delay(3 * MORSE_UNIT_MS);
    morseLetter(*p, code);
    pendingLetterGap = true;
  }
  pwmOff();
  Serial.println(F("Morse done, PWM at 0."));
}

// ===========================================================================
// Arduino entry points
// ===========================================================================

static uint32_t cycleCount = 0;

static void printBanner() {
  Serial.println();
  Serial.println(F("=================================================="));
  Serial.println(F(" Heater driver board bench test"));
  Serial.println(F(" Relays GPIO33/25/26/27 | DS18B20 GPIO4 | PWM GPIO23"));
  Serial.printf(" ESP32 Arduino core %d.%d.%d\n", ESP_ARDUINO_VERSION_MAJOR,
                ESP_ARDUINO_VERSION_MINOR, ESP_ARDUINO_VERSION_PATCH);
  Serial.println(F("=================================================="));
}

void setup() {
  relaysBegin();          // first: keep relays inactive
  pwmBegin();
  pwmOff();

  Serial.begin(SERIAL_BAUD);
  delay(300);
  printBanner();

  runRelayTest();
  runSensorTest();
  playMorse(MORSE_MESSAGE);
}

void loop() {
  cycleCount++;
  Serial.println();
  Serial.printf("----- Cycle %lu -----\n", (unsigned long)cycleCount);

  if (RELAY_TEST_EVERY_N_CYCLES > 0 && cycleCount % RELAY_TEST_EVERY_N_CYCLES == 0) {
    runRelayTest();
  }

  printTemperatures(true);
  playMorse(MORSE_MESSAGE);

  pwmOff();
  delay(CYCLE_PAUSE_MS);
}
