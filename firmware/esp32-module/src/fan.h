// fan.h — independent inlet and outlet fan relays (PROJECT_SEED §4.3).
//
// Inlet (GPIO 25) mixes gases inside the chamber.
// Outlet (GPIO 26) clears the chamber / discharges gases.
// MQTT: chamber/m{N}/cmd/fan_in and cmd/fan_out, each {"on": bool}.
// Coil polarity is RELAY_LEVEL_ON / RELAY_LEVEL_OFF in board_config.h.
#pragma once

class Fan {
 public:
  void begin();  // both relay GPIOs, both OFF
  void setInlet(bool on);
  void setOutlet(bool on);
  bool inletOn() const { return inlet_on_; }
  bool outletOn() const { return outlet_on_; }

 private:
  bool inlet_on_ = false;
  bool outlet_on_ = false;
};
