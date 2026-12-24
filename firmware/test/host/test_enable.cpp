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

    // The LED: red while E_STOP is low, amber until the latch is cleared.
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
    const int off = hostNoInterrupts;
    run(1);
    CHECK(hostNoInterrupts == off + 1);
    return checkReport("test_enable");
}
