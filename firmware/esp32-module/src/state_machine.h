// state_machine.h — reported module state. Session states are not run here.
#pragma once

enum class State {
  OFF,    // duty 0, no latched fault
  ON,     // duty above 0, no latched fault
  FAULT,  // latched overtemperature
};

const char* stateName(State s);
