// Host stand-in: records whether the watchdog is on, its timeout and the order
// of the calls, and counts resets.
#pragma once
#include <stdint.h>
enum { PORF = 0, EXTRF = 1, BORF = 2, WDRF = 3 };
// Set as after a watchdog reset: until WDRF is cleared the watchdog cannot be
// turned off.
inline uint8_t MCUSR = 1 << WDRF;
#include <string>
#define WDTO_250MS 4
#define WDTO_1S 6
inline bool hostWdtOn = false;
inline int hostWdtResets = 0;
inline int hostWdtTimeout = -1;
inline void (*hostOnWdtDisable)() = nullptr;
inline void (*hostOnWdtEnable)() = nullptr;
inline void wdt_disable()
{
    hostWdtOn = MCUSR & (1 << WDRF);
    if (hostOnWdtDisable)
        hostOnWdtDisable();
}
inline void wdt_enable(int timeout)
{
    hostWdtOn = true;
    hostWdtTimeout = timeout;
    if (hostOnWdtEnable)
        hostOnWdtEnable();
}
inline void wdt_reset() { hostWdtResets++; }
