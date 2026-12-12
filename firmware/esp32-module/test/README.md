# Firmware unit tests

`test_safety_policy.cpp` is a host program for the hard safety decisions:

```bash
g++ -std=c++17 -DBOARD_ESP32_DEV_30P -I include test/test_safety_policy.cpp -o /tmp/test_safety_policy
/tmp/test_safety_policy
```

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
