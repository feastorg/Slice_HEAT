// A heater at full power whose temperature does not rise: a thermocouple that is
// off it, or stuck at a believable value. test_no_rise_off.cpp builds this file
// with the check switched off, and test_no_rise_slow.cpp with a longer time.
#include <Arduino.h>
#include "check.h"

void clearEstop();
#include "../../HEAT.ino"

static const int EN = 12, PWM1 = 11, PWM2 = 10;

static uint32_t chip[2];
static int so(uint8_t pin)
{
    if (pin != 7)
        return -1;
    return chip[hostLevel[8] == LOW ? 0 : 1] >> (31 - hostRises[9] % 32) & 1;
}
static uint32_t celsius(float c) { return (uint32_t)(uint16_t)((int)(c * 4) * 4) << 16 | 0x1900; }
static void seconds(int n)
{
    for (long i = 0; i < n * 1000L; i++)
    {
        hostMs++;
        loop();
    }
}
static void send(const char *s)
{
    Serial.out.clear();
    Serial.in += s;
    hostMs++;
    loop();
}
static bool heating(int pwm) { return hostLevel[EN] == HIGH && hostPwm[pwm] > 0; }
static bool printed(const char *s) { return Serial.out.find(s) != std::string::npos; }

// A healthy heater on channel 1: full power takes it to 95 °C in the end, with a
// time constant of 20 minutes, so its last 2 °C below 80 °C take 160 s.
static float heat(int n)
{
    static double t = 20;
    if (!n)
        t = 20;
    while (n-- && !fault)
    {
        t += (75 * (heating(PWM1) ? hostPwm[PWM1] / 255.0 : 0) - (t - 20)) / 1200;
        chip[0] = celsius(t);
        seconds(1);
    }
    return t;
}

int main()
{
    hostOnDigitalRead = so;
    hostLevel[2] = HIGH;
    chip[0] = chip[1] = celsius(20);
    setup();
    seconds(2);

#if NO_RISE_MS == 0
    send("0,80,0\n");
    seconds(1000);
    CHECK(!fault && heating(PWM1) && heating(PWM2));
    return checkReport("test_no_rise_off");
#elif NO_RISE_MS != 120000
    // With a time above that of its last 2 °C the slow heater gets to its target.
    heat(0);
    send("1,80,0\n");
    const float end = heat(7200);
    CHECK(!fault && end > 79 && end < 82);
    // Stuck, it faults all the same.
    chip[0] = celsius(20);
    send("1,0,0\n");
    seconds(2);
    send("1,80,0\n");
    seconds(NO_RISE_MS / 1000 - 2);
    CHECK(!fault);
    seconds(4);
    CHECK(fault);
    return checkReport("test_no_rise_slow");
#else
    // Stuck at 20 °C: both heaters go off after NO_RISE_MS, and the line says
    // which channel it was.
    send("1,80,0\n");
    seconds(118);
    CHECK(!fault && heating(PWM1));
    seconds(4);
    CHECK(fault && !heating(PWM1) && hostLevel[EN] == LOW && target[0] == 0);
    CHECK(printed("ERR: NO RISE on channel 1, heaters off\r\n"));
    seconds(5);
    CHECK(fault && !heating(PWM1));
    // A command starts a new try, of the full length.
    send("2,80,0\n");
    seconds(118);
    CHECK(!fault && heating(PWM2) && !heating(PWM1));
    seconds(4);
    CHECK(fault && printed("ERR: NO RISE on channel 2, heaters off\r\n"));

    // A rise of 2 °C in each window is enough, and one of less is not.
    send("1,80,0\n");
    for (int i = 1; i <= 8; i++)
    {
        seconds(110);
        chip[0] = celsius(20 + 2 * i);
    }
    CHECK(!fault && heating(PWM1));
    chip[0] = celsius(37.75f);
    seconds(130);
    CHECK(fault);

    // Not below full power: 2 °C under the target the output is still climbing.
    chip[0] = celsius(78);
    send("1,80,0\n");
    seconds(200);
    CHECK(!fault && hostPwm[PWM1] > 0 && hostPwm[PWM1] < 255);
    chip[0] = celsius(79.75f);
    send("1,80,0\n");
    integ[0] = 0;
    seconds(1800); // the last 200 s above 200 of 255
    CHECK(!fault && hostPwm[PWM1] > 200 && hostPwm[PWM1] < 255);
    // Nor without a target, or at it.
    send("0,0,0\n");
    seconds(400);
    CHECK(!fault);
    chip[0] = celsius(80);
    send("1,80,0\n");
    seconds(400);
    CHECK(!fault);

    // A bad reading turns the heater off for a second, but keeps the window: one
    // a minute does not put the fault off.
    send("0,0,0\n");
    chip[0] = celsius(20);
    send("1,80,0\n");
    for (int i = 0; i < 2; i++)
    {
        seconds(50);
        chip[0] = 0;
        for (int k = 0; k < 250; k++) // one reading
            hostMs++, loop();
        CHECK(!fault);
        chip[0] = celsius(20);
        seconds(3);
    }
    seconds(25);
    CHECK(fault && printed("ERR: NO RISE on channel 1, heaters off\r\n"));

    // Only time at full power counts: a converter that is bad every fourth reading
    // keeps the heater off, and the time does not run out meanwhile.
    send("1,80,0\n");
    seconds(40);
    for (int k = 0; k < 2400; k++)
    {
        chip[0] = k % 4 ? celsius(20) : 0;
        for (int i = 0; i < 250; i++)
            hostMs++, loop();
        if (k > 8)
            CHECK(!fault && hostPwm[PWM1] == 0);
    }
    chip[0] = celsius(20);
    seconds(75);
    CHECK(!fault && heating(PWM1));
    seconds(10);
    CHECK(fault);

    // A slow heater faults on its way up with the default time (README).
    heat(0);
    send("1,80,0\n");
    const float at = heat(7200);
    CHECK(fault && at > 70 && at < 78);
    chip[0] = celsius(20);

    // A stop and another fault end the window: what the heater did before them does
    // not count after them.
    for (int other = 0; other < 2; other++)
    {
        send("1,80,0\n");
        seconds(10);
        CHECK(heating(PWM1));
        if (other)
            chip[1] = 0;
        else
            hostIsr();
        seconds(200);
        chip[1] = celsius(20);
        seconds(2);
        CHECK(!heating(PWM1));
        send("C\n");
        send("1,80,0\n");
        seconds(118);
        CHECK(!fault && heating(PWM1));
        seconds(4);
        CHECK(fault);
    }

    // A cold load takes a hot heater down. That is no fault if it is 2 °C above
    // the lowest reading when the time is up, though still under the first.
    chip[0] = celsius(60);
    send("1,80,0\n");
    seconds(30);
    chip[0] = celsius(40);
    seconds(60);
    chip[0] = celsius(42);
    seconds(100);
    CHECK(!fault && heating(PWM1));
    // It is one if it only fell, or was up for a while and came back.
    chip[0] = celsius(43.5f);
    seconds(10);
    chip[0] = celsius(41);
    seconds(130);
    CHECK(fault);
    return checkReport("test_no_rise");
#endif
}
