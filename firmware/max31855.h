// The MAX31855's 32-bit frame (data sheet 19-5793 Rev 5, Tables 2 to 5).
#pragma once
#include <math.h>
#include <stdint.h>

// The thermocouple's temperature in °C, or NAN for a frame that is not a good
// reading.
inline float max31855Celsius(uint32_t raw)
{
    // A dead or unpowered converter or a broken line reads as all 0, since R20
    // pulls SO down, or as all 1. D17 and D3 always read 0. D16 is set with any of
    // the fault bits D2 (short to VCC), D1 (short to GND) and D0 (open). All 0
    // would also be 0 °C at both junctions, to the LSB: that reads as a fault for
    // as long as it lasts.
    if (raw == 0 || (raw & 0x0003000FUL))
        return NAN;
    // D15..D4: the cold junction, signed, 0.0625 °C per LSB. The chip works from
    // -40 to 125 °C.
    const float coldJunction = (int16_t)(raw & 0xFFF0) / 256.0f;
    if (coldJunction < -40 || coldJunction > 125)
        return NAN;
    // D31..D18: signed, 0.25 °C per LSB. The chip's type K range is -200 to
    // 1350 °C. -40 °C is also the coldest the chip itself works at, so a heater
    // that reads less is not cold: its thermocouple is reversed or faulty.
    const float t = (int16_t)(raw >> 16) / 4 * 0.25f;
    return t >= -40 && t <= 1350 ? t : NAN;
}
