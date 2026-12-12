// fan.h — inlet and outlet fan relays (PROJECT_SEED §4.3).
//
// set() drives both relay outputs. The MQTT command is still one on/off;
// separate inlet and outlet commands were not specified.
// Coil polarity is RELAY_LEVEL_ON / RELAY_LEVEL_OFF in board_config.h.
#pragma once

class Fan {
 public:
  void begin();           // configures both relay GPIOs, fans OFF
  void set(bool on);
  bool isOn() const { return on_; }

 private:
  bool on_ = false;
};
