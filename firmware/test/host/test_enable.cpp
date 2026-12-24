// HTR_EN, which is high only while a heater is to be on, a heater that warms while it
// is off, the highest target and its overshoot, the status LED and the I2C read.
#include <Arduino.h>
#include "check.h"

void clearEstop();
#include "../../HEAT.ino"

static const int ESTOP = 2, EN = 12, PWM1 = 11, PWM2 = 10;

static uint32_t chip[2];
static int so(uint8_t pin)
{
    if (pin != 7)
        return -1;
    return chip[hostLevel[8] == LOW ? 0 : 1] >> (31 - hostRises[9] % 32) & 1;
}
static uint32_t celsius(float c) { return (uint32_t)(uint16_t)((int)(c * 4) * 4) << 16 | 0x1900; }
static void run(int ms)
{
    while (ms--)
    {
        hostMs++;
        loop();
    }
}
static std::string send(const std::string &s)
{
    Serial.out.clear();
    Serial.in += s + "\n";
    run(1);
    return Serial.out;
}
static bool printed(const char *s) { return Serial.out.find(s) != std::string::npos; }
static bool enabled() { return hostLevel[EN] == HIGH; }
static bool led(int r, int g, int b)
{
    return bsc_host_led_frame[0] == g && bsc_host_led_frame[1] == r && bsc_host_led_frame[2] == b;
}
static void i2c(float t)
{
    const float f[2] = {t, 0};
    Serial.out.clear();
    Wire.hostWrite(std::string((const char *)f, 8));
    run(1);
}

// Channel 1 goes from one temperature to another in this many seconds.
static void warm(float from, float to, int s)
{
    for (int i = 1; i <= s && !fault; i++)
    {
        chip[0] = celsius(from + (to - from) * i / s);
        run(1000);
    }
}

int main()
{
    hostOnDigitalRead = so;
    chip[0] = chip[1] = celsius(20);
    hostLevel[ESTOP] = HIGH;
    setup();
    CHECK(led(0, 0, 50)); // booting
    run(1);
    CHECK(led(0, 25, 0));

    // Low without a target, above the target and after an OFF.
    for (int i = 0; i < 40; i++)
    {
        run(250);
        CHECK(!enabled());
    }
    send("1,50,0");
    run(250);
    CHECK(enabled() && hostPwm[PWM1] > 0);
    chip[0] = celsius(80);
    run(250);
    CHECK(!enabled() && hostPwm[PWM1] == 0);
    chip[0] = celsius(20);
    run(250);
    CHECK(enabled());
    chip[0] = 0; // no reading
    run(250);
    CHECK(!enabled());
    chip[0] = celsius(20);
    run(750);
    CHECK(!enabled());
    run(250);
    CHECK(enabled());
    send("OFF");
    CHECK(!enabled());
    for (int i = 0; i < 40; i++)
    {
        run(250);
        CHECK(!enabled());
    }
    send("0,50,0");
    run(250);
    send("OFF 1");
    CHECK(enabled());
    send("OFF 2");
    CHECK(!enabled());

    // Channel 2 heats and channel 1, which is off, gets 10 °C warmer.
    chip[1] = celsius(25);
    send("2,60,0");
    run(61000);
    warm(20, 29.75f, 20);
    run(5000);
    CHECK(!fault);
    chip[0] = celsius(30);
    run(250);
    CHECK(fault && !enabled() && target[1] == 0);
    CHECK(printed("ERR: WARMING WHILE OFF on channel 1, heaters off\r\n"));
    run(1);
    CHECK(led(50, 16, 0));
    run(5000);
    CHECK(fault && !enabled());
    // The other way round, and with a target that it has passed.
    chip[0] = chip[1] = celsius(30);
    send("1,60,0");
    send("2,25,0");
    CHECK(!fault);
    run(62000);
    chip[1] = celsius(39.75f);
    run(250);
    CHECK(!fault && hostPwm[PWM2] == 0);
    chip[1] = celsius(40);
    run(250);
    CHECK(fault && printed("ERR: WARMING WHILE OFF on channel 2, heaters off\r\n"));

    // Heat still on its way to the sensor in the first minute does not count.
    chip[0] = chip[1] = celsius(20);
    send("2,60,0");
    warm(20, 45, 20);
    run(36000);
    warm(60, 60, 1);
    run(20000);
    CHECK(!fault);
    // What counts is the rise from the lowest reading.
    warm(60, 40, 10);
    warm(40, 49.75f, 10);
    CHECK(!fault);
    warm(50, 50, 1);
    CHECK(fault);
    // Heat that can come from the other heater does not count.
    chip[0] = celsius(20);
    chip[1] = celsius(50);
    send("2,60,0");
    run(62000);
    warm(20, 54.75f, 30);
    CHECK(!fault);
    warm(55, 55, 1);
    CHECK(fault);
    // Nor when the other one then cools faster than this one: a lowered target, or a
    // cold load. What counts is how hot it has been in this time, a bad reading or not.
    for (float now : {30.0f, 65.0f})
    {
        chip[0] = chip[1] = celsius(20);
        send("2,80,0");
        run(62000);
        chip[1] = celsius(80);
        warm(20, 70, 30);
        if (now == 30)
            send("2,30,0");
        chip[1] = 0;
        run(250);
        CHECK(!fault);
        chip[1] = celsius(now - 10);
        warm(70, 65, 90);
        CHECK(!fault);
        warm(65, 84.75f, 20);
        CHECK(!fault && target[1] == (now == 30 ? 30 : 80));
        warm(85, 85, 1);
        CHECK(fault);
    }
    // A command after the fault, or after a stop, starts a new minute and a new rise.
    for (int how = 0; how < 3; how++)
    {
        chip[0] = chip[1] = celsius(20);
        send("2,60,0");
        CHECK(!fault);
        run(62000);
        chip[0] = celsius(50);
        if (how == 1)
            hostIsr();
        if (how == 2)
            send("OFF");
        run(500);
        CHECK(fault == (how == 0));
        send("C");
        send("2,60,0");
        run(62000);
        CHECK(!fault);
        chip[0] = celsius(59.75f);
        run(500);
        CHECK(!fault);
        chip[0] = celsius(60);
        run(500);
        CHECK(fault);
    }
    // Without a target on the other one HTR_EN is low, and it is not the FET.
    chip[0] = chip[1] = celsius(20);
    send("0,0,0");
    run(62000);
    warm(20, 60, 60);
    CHECK(!fault);
    // Nor while it is on itself.
    chip[0] = celsius(20);
    send("0,90,0");
    warm(20, 60, 80);
    CHECK(!fault);
    // A bad reading does not start the time again.
    chip[0] = celsius(20);
    send("OFF");
    send("2,60,0");
    run(62000);
    chip[0] = 0;
    run(250);
    chip[0] = celsius(35);
    run(750);
    CHECK(!fault);
    run(250);
    CHECK(fault);

    // The LED: red while E_STOP is low, amber until the latch is cleared.
    chip[0] = chip[1] = celsius(20);
    send("0,0,0");
    run(1);
    CHECK(led(0, 25, 0));
    hostLevel[ESTOP] = LOW;
    run(1);
    CHECK(led(50, 0, 0));
    hostLevel[ESTOP] = HIGH;
    run(1);
    CHECK(led(50, 16, 0));
    send("C");
    CHECK(led(0, 25, 0));
    const int writes = bsc_host_led_writes;
    run(5000);
    CHECK(bsc_host_led_writes == writes);

    // The highest target is 90 °C, over I2C too. A higher one changes nothing.
    CHECK(send("0,90,0").empty() && target[0] == 90);
    CHECK(send("0,90.5,0").substr(0, 4) == "ERR:" && target[0] == 90);
    i2c(60);
    CHECK(target[0] == 60 && !printed("ERR"));
    i2c(90.5f);
    CHECK(target[0] == 60 && printed("ERR: I2C target refused\r\n"));
    i2c(90);
    CHECK(target[0] == 90);
    // Off is not refused, down to -100.
    CHECK(send("0,-100,0").empty() && target[0] == -100);
    i2c(90);
    i2c(-100);
    CHECK(target[0] == -100 && !printed("ERR"));
    CHECK(send("0,-100.5,0").substr(0, 4) == "ERR:");

    // A small heater, 20 J/K and 42 W, with a sensor that lags 30 s, and a larger
    // one, 100 J/K. Without a stop for the integral the first passes 100 °C.
    for (double heat : {20.0, 100.0})
    {
        send("OFF");
        send("1,90,0");
        double t = 20, sensor = 20, top = 0;
        for (int i = 0; i < 4 * 3600 && !fault; i++)
        {
            t += ((enabled() ? hostPwm[PWM1] / 255.0 * 42 : 0) - 0.323 * (t - 20)) / heat / 4;
            sensor += (t - sensor) / 30 / 4;
            chip[0] = celsius(sensor);
            run(250);
            top = max(top, sensor);
        }
        CHECK(!fault && top < 95.5 && sensor > 89.5 && sensor < 90.7);
    }

    // An I2C read gives channel 1's temperature and setpoint, from a copy that is
    // made with interrupts off.
    chip[0] = celsius(41.25f);
    send("1,45,0");
    run(251);
    float f[2];
    const std::string got = Wire.hostRead();
    CHECK(got.size() == 8);
    memcpy(f, got.data(), 8);
    CHECK(f[0] == 41.25f && f[1] == 45);
    // On a ramp the setpoint is on its way to the target.
    send("1,60,60");
    run(1001);
    memcpy(f, Wire.hostRead().data(), 8);
    CHECK(target[0] == 60 && f[1] > 41.25f && f[1] < 43);
    const int off = hostNoInterrupts;
    run(1);
    CHECK(hostNoInterrupts == off + 1);
    return checkReport("test_enable");
}
