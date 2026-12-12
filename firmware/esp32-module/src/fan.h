// fan.h — relay 1 (spare), relay 2 (inlet), relay 3 (outlet).
// Active-low. OFF is written before pinMode. ARCHITECTURE.md.
#pragma once

class Fan {
 public:
  void begin();
  void setSpare(bool on);
  void setInlet(bool on);
  void setOutlet(bool on);
  bool spareOn() const { return spare_on_; }
  bool inletOn() const { return inlet_on_; }
  bool outletOn() const { return outlet_on_; }

 private:
  bool spare_on_ = false;
  bool inlet_on_ = false;
  bool outlet_on_ = false;
};
