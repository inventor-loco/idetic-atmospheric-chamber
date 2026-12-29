# Firmware unit tests

`test_safety_policy.cpp` is a host program for the hard safety decisions:

```bash
g++ -std=c++17 -DBOARD_ESP32_DEV_30P -I include test/test_safety_policy.cpp -o /tmp/test_safety_policy
/tmp/test_safety_policy
g++ -std=c++17 -DBOARD_ESP32_DEV_30P -I include test/test_relay4_sm.cpp -o /tmp/test_relay4_sm
/tmp/test_relay4_sm
```

`test_relay4_sm.cpp` drives the relay-4 supply state machine with explicit
timestamps. It does not sleep. PWM must stay at 0 unless the contact has been
closed for at least the warm-up passed into the machine.

Pure-logic units should get native host tests so they can run without hardware:

```bash
pio test -e native    # add a [env:native] target in platformio.ini
```

Hardware-in-the-loop tests (1-Wire reads, LEDC output) run on-target:

```bash
pio test -e esp32dev_30p    # confirmed ESP32 DevKit V1 map
# esp32dev_38p compiles the same pins; it is not a second map
```

See `docs/05-firmware-architecture.md` for the test strategy.
