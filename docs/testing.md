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
- `test_serial.cpp`: the serial and I2C commands and a full receive buffer.

There are no tests on a board yet.
