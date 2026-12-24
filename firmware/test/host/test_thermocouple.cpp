// What a dead, unplugged or faulty MAX31855 does: the heater is off from the
// first bad frame, and on again only after a run of good ones. Also the watchdog
// and the e-stop.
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
    return chip[hostLevel[8] == LOW ? 0 : 1] >> (31 - hostRises[9] % 32) & 1; // the next bit after each clock
}
static uint32_t celsius(float c) { return (uint32_t)(uint16_t)((int)(c * 4) * 4) << 16 | 0x1900; }
// One reading of each thermocouple.
static void ticks(int n)
{
    while (n--)
        for (int i = 0; i < 250; i++)
        {
            hostMs++;
            loop();
        }
}
static void pass(int n)
{
    while (n--)
    {
        hostMs++;
        loop();
    }
}
static void send(const char *s)
{
    Serial.in += s;
    hostMs++;
    loop();
}
static bool heating(int pwm) { return hostLevel[EN] == HIGH && hostPwm[pwm] > 0; }

static int disables;
static void onDisable()
{
    disables++;
    CHECK(!hostWdtOn && hostMode[EN] == -1); // off, and before anything else in setup()
}

int main()
{
    // The frame: data sheet Table 4, then what is not a good reading.
    CHECK(max31855Celsius(0x3E801900) == 1000.0f);
    CHECK(max31855Celsius(celsius(100.75f)) == 100.75f);
    CHECK(max31855Celsius(0xFFFC1900) == -0.25f);
    CHECK(max31855Celsius(celsius(-40)) == -40.0f && max31855Celsius(celsius(1350)) == 1350.0f);
    CHECK(max31855Celsius(0x00001900) == 0.0f);
    CHECK(max31855Celsius(0x0190D800) == 25.0f); // cold junction at -40 °C
    CHECK(max31855Celsius(0x01907D00) == 25.0f); // and at 125 °C
    const uint32_t good = celsius(25);
    const uint32_t bad[] = {0,          0xFFFFFFFF, good | 1UL << 17, good | 1UL << 3, // dead, stuck high, reserved bits
                            good | 1UL << 16 | 1, good | 1UL << 16 | 2, good | 1UL << 16 | 4, // open, shorts
                            good | 1UL << 16, good | 1,                 // fault bits that disagree
                            0x0190D7F0, 0x01907D10, 0x01908000,         // cold junction out of range
                            celsius(-40.25f), celsius(1350.25f), 0x80001900}; // outside the range, down to -2048 °C
    for (uint32_t f : bad)
        CHECK(isnan(max31855Celsius(f)));

    hostOnDigitalRead = so;
    hostLevel[2] = HIGH;
    chip[0] = chip[1] = celsius(20);
    hostOnWdtDisable = onDisable;
    setup();
    CHECK(disables == 1 && MCUSR == 0);
    CHECK(hostWdtOn && hostWdtTimeout == WDTO_250MS && hostWdtResets == 0);
    CHECK(Serial.out == "\r\nHEAT ready. Reset: watchdog. Heaters off, targets 0\r\n");
    CHECK(hostLevel[EN] == LOW && target[0] == 0 && target[1] == 0);
    loop();
    CHECK(hostWdtResets == 1);
    send("0,50,0\n");
    CHECK(GOOD_READS == 4); // one second
    ticks(GOOD_READS - 1);
    CHECK(!heating(PWM1) && !heating(PWM2));
    ticks(1);
    CHECK(heating(PWM1) && heating(PWM2));

    for (uint32_t f : bad)
    {
        chip[0] = f;
        ticks(1);
        CHECK(!heating(PWM1) && heating(PWM2)); // off at once, and only that heater
        CHECK(isnan(temp[0]) && !fault);
        // One good frame between bad ones is not enough.
        chip[0] = good;
        ticks(1);
        chip[0] = f;
        ticks(1);
        CHECK(!heating(PWM1));
        chip[0] = good;
        ticks(GOOD_READS - 1);
        CHECK(!heating(PWM1));
        ticks(1);
        CHECK(heating(PWM1));

        // Three in a row latch the fault, both heaters off.
        chip[0] = f;
        Serial.out.clear();
        ticks(6);
        CHECK(fault && hostLevel[EN] == LOW && hostPwm[PWM1] == 0 && hostPwm[PWM2] == 0);
        CHECK(Serial.out.find("0.00,nan,0,0.00,20.00,0,FAULT\r\n") != std::string::npos);
        // A command does not heat while the sensor is bad, nor does the sensor
        // coming back without a command.
        send("0,50,0\n");
        CHECK(!heating(PWM1));
        ticks(6);
        CHECK(fault && !heating(PWM1) && !heating(PWM2));
        chip[0] = good;
        ticks(10);
        CHECK(fault && !heating(PWM1));
        send("0,50,0\n");
        ticks(1);
        CHECK(!fault && heating(PWM1) && heating(PWM2));
    }

    // A ramp sent while the temperature is unknown starts at the first good run,
    // from the temperature then.
    chip[0] = 0;
    ticks(1);
    send("1,50,60\n"); // 1 °C a second
    CHECK(isnan(setpoint[0]));
    ticks(1);
    CHECK(!heating(PWM1));
    chip[0] = celsius(30);
    ticks(GOOD_READS);
    CHECK(setpoint[0] >= 30 && setpoint[0] < 31);
    ticks(8);
    CHECK(setpoint[0] > 31 && setpoint[0] < 33);

    // Above MAXTEMP on one channel, both go off until a command, and a command
    // for one channel does not restart the other: the fault dropped its target.
    send("0,80,0\n");
    ticks(2);
    CHECK(heating(PWM1) && heating(PWM2));
    chip[1] = celsius(100.25f);
    ticks(1);
    CHECK(fault && !heating(PWM1) && !heating(PWM2));
    CHECK(target[0] == 0 && target[1] == 0);
    chip[1] = celsius(60);
    ticks(5);
    send("1,0,0\n");
    ticks(2);
    CHECK(!fault && !heating(PWM1) && !heating(PWM2));

    // The e-stop on D2, with no internal pull-up. A stop of any length turns the
    // heaters off on the next pass, and C brings no old target back, at any
    // point between two readings.
    CHECK(hostMode[2] == INPUT);
    chip[0] = chip[1] = celsius(20);
    for (int seen = 0; seen < 2; seen++) // by the interrupt alone, by the loop alone
        for (int phase = 0; phase < 250; phase += 25)
        {
            send("0,80,0\n");
            ticks(5);
            CHECK(heating(PWM1) && heating(PWM2));
            pass(phase);
            if (seen == 0)
                hostIsr();
            else
                hostLevel[2] = LOW;
            pass(1);
            CHECK(hostLevel[EN] == LOW && hostPwm[PWM1] == 0 && hostPwm[PWM2] == 0);
            send("0,70,0\n"); // ignored while latched
            hostLevel[2] = HIGH;
            pass(3);
            CHECK(target[0] == 0 && target[1] == 0);
            if (phase % 50)
                send("C\n");
            else
                Wire.hostWrite("C");
            ticks(6);
            CHECK(!estop && !heating(PWM1) && !heating(PWM2) && target[0] == 0);
        }
    // C while nothing is latched changes nothing.
    send("0,80,0\n");
    ticks(5);
    send("C\n");
    ticks(1);
    CHECK(heating(PWM1) && target[0] == 80);

    // What came over I2C before a stop, or during it, does nothing after it.
    const float f[2] = {90, 0};
    const std::string hot((const char *)f, 8);
    Wire.hostWrite(hot);
    Wire.hostWrite("C");
    hostIsr();
    ticks(6);
    CHECK(estop && target[0] == 0);
    hostLevel[2] = LOW;
    pass(1);
    Wire.hostWrite(hot);
    Wire.hostWrite("C");
    hostLevel[2] = HIGH;
    ticks(2);
    CHECK(estop && target[0] == 0);
    // Nor does a C clear a stop that came while the C was being handled.
    pass(1);
    hostIsr();
    clearEstop();
    CHECK(estop);
    pass(1);
    send("C\n");
    ticks(6);
    CHECK(!estop && target[0] == 0 && !heating(PWM1));

    // A line begun before a stop or a fault, or during a stop, neither clears the
    // latch nor heats, whether it has been read or not. One begun after it does.
    struct { const char *before, *during, *after; } split[] = {{"C", "", "\n"}, {"", "C", "\n"}, {"", "C\n", ""}};
    for (const auto &l : split)
    {
        Serial.in = l.before;
        pass(1);
        hostLevel[2] = LOW;
        pass(50);
        Serial.in = l.during;
        if (!*l.after)
            hostLevel[2] = HIGH; // unread when the stop ends
        pass(1);
        hostLevel[2] = HIGH;
        pass(1);
        Serial.out.clear();
        send(l.after);
        CHECK(estop);
        send("C\n");
        CHECK(!estop);
    }
    Serial.in = "C\n";
    hostIsr(); // a stop just before the pass that would have read the line
    Serial.out.clear();
    pass(1);
    CHECK(estop && Serial.out == "ERR: STALE, send it again\r\n");
    send("C\n");
    for (float bad : {100.25f, -100.0f}) // too hot, no reading
    {
        send("0,80,0\n");
        ticks(5);
        CHECK(heating(PWM1));
        send("0,8");
        chip[1] = celsius(bad);
        ticks(4);
        CHECK(fault);
        chip[1] = celsius(20);
        ticks(5);
        Serial.out.clear();
        send("0,0\n");
        CHECK(Serial.out == "ERR: STALE, send it again\r\n");
        ticks(2);
        CHECK(fault && !heating(PWM1));
        send("0,80,0\n");
        ticks(2);
        CHECK(!fault && heating(PWM1));
    }
    return checkReport("test_thermocouple");
}
