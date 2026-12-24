---
title: "Testing"
description: "Test procedures and results."
---

# Testing

The firmware has host tests, in `firmware/test/host`. Run them with
`make -C test/host` in `firmware/`, after `pio pkg install`; `firmware-build.yml` runs
them on each change.

- `test_thermocouple.cpp`: the converter's frames, bad readings, faults, the e-stop
  and the watchdog.
- `test_no_rise.cpp`: a heater at full power that gets no warmer, and with the check
  switched off (`test_no_rise_off.cpp`) and with a longer time (`test_no_rise_slow.cpp`).
- `test_enable.cpp`: HTR_EN, a heater that warms while it is off, the highest target and
  its overshoot, the status LED and the I2C read.
- `test_serial.cpp`: the serial and I2C commands and a full receive buffer.

There are no tests on a board yet.

## First power-up

1. With this Slice alone on the Loaf and nothing on its outputs: USB in, then switch the 12 V on, with
   an oscilloscope on +5V. The peak stays under 5.5 V. This once: normally switch the Loaf on first.
