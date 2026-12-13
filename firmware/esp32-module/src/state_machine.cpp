#include "state_machine.h"

const char* stateName(State s) {
  switch (s) {
    case State::OFF:   return "OFF";
    case State::ON:    return "ON";
    case State::FAULT: return "FAULT";
  }
  return "UNKNOWN";
}
