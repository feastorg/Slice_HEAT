// The serial and I2C commands: what is refused, and a full receive buffer, which
// turns the heaters off.
#include <vector> // before the macros of Arduino.h
#include <Arduino.h>
#include "check.h"
#include "late_byte.h"

// The Arduino builder declares a sketch's functions; these are used before
// they are defined.
void clearEstop();
#include "../../HEAT.ino"

static const int ESTOP = 2, EN = 12, PWM1 = 11, PWM2 = 10;

// Two MAX31855s on one SO line, each sending its frame while its CS is low.
static uint32_t chip[2];
static int so(uint8_t pin)
{
    if (pin != 7)
        return -1;
    const int c = hostLevel[8] == LOW ? 0 : 1;
    CHECK((hostLevel[8] == LOW) != (hostLevel[6] == LOW));
    return chip[c] >> (31 - hostRises[9] % 32) & 1; // the next bit after each clock
}
// A good frame, with the cold junction at 25 °C.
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
static bool heating(int pwm) { return hostLevel[EN] == HIGH && hostPwm[pwm] > 0; }

int main()
{
    hostOnDigitalRead = so;
    chip[0] = chip[1] = celsius(20);
    hostLevel[ESTOP] = HIGH;
    setup();
    CHECK(Wire.address == 22); // slice.yaml, address_default
    run(1500);
    CHECK(!heating(PWM1) && !heating(PWM2));

    CHECK(send("1,50,0").empty());
    run(250);
    CHECK(heating(PWM1) && !heating(PWM2));
    CHECK(target[0] == 50 && setpoint[0] == 50);
    send("0, 40.5, 10\r");
    CHECK(target[0] == 40.5f && target[1] == 40.5f && ramp[1] == 10);
    send("2,0,0");
    run(3000);
    CHECK(heating(PWM1) && !heating(PWM2));
    send("");
    CHECK(Serial.out.empty());

    // Anything else is refused and changes nothing.
    for (const char *bad : {"1", "1,30", "1,30,", "1,30,0,0", "3,30,0", "-1,30,0", "x,30,0", "1,abc,0", "1,30x,0",
                            "1,nan,0", "1,,0", "1,90.5,0", "1,550,0", "1,30,-1", "1,30,x", "1 30 0", "Cx", "1,3 0,0"})
        CHECK(send(bad).substr(0, 4) == "ERR:");
    CHECK(send("1," + std::string(40, '0') + "30,0") == "ERR: line too long\r\n");
    // Nor does a zero byte end a line early.
    CHECK(send(std::string("1,60,0\0,0", 9)) == "ERR: line too long\r\n");
    CHECK(target[0] == 40.5f && ramp[0] == 10);

    // The e-stop latch: commands are ignored until C with the line high.
    hostLevel[ESTOP] = LOW;
    hostIsr();
    run(250);
    CHECK(!heating(PWM1));
    send("C");
    hostLevel[ESTOP] = HIGH;
    send("1,50,0");
    run(250);
    CHECK(!heating(PWM1) && target[0] == 0);
    send("C");
    send("1,50,0");
    run(250);
    CHECK(heating(PWM1));

    // I2C: two floats for both channels. NAN and what the serial command would
    // not take are refused.
    auto i2c = [](float t, float r) {
        std::string b((const char *)&t, 4);
        b.append((const char *)&r, 4);
        Serial.out.clear();
        Wire.hostWrite(b);
        run(250);
    };
    i2c(55, 0);
    CHECK(target[0] == 55 && target[1] == 55 && !printed("ERR"));
    const float bad[][2] = {{NAN, 0}, {90.5f, 0}, {INFINITY, 0}, {-101, 0}, {50, NAN}, {50, -1}, {50, 20000}};
    for (const auto &b : bad)
    {
        i2c(b[0], b[1]);
        CHECK(printed("ERR: I2C target refused\r\n") && target[0] == 55 && setpoint[0] == 55);
    }
    hostLevel[ESTOP] = LOW;
    hostIsr();
    run(250);
    hostLevel[ESTOP] = HIGH;
    i2c(55, 0); // ignored while the e-stop is latched
    CHECK(target[0] == 0 && !heating(PWM1));
    Wire.hostWrite("C");
    run(250);
    CHECK(target[0] == 0 && !heating(PWM1));

    // The last command counts, whichever way it came and wherever it falls
    // between two readings.
    const auto target2 = [](float t) {
        const float f[2] = {t, 0};
        Wire.hostWrite(std::string((const char *)f, 8));
        run(1);
    };
    for (int phase = 0; phase < 250; phase += 25)
    {
        target2(90);
        send("0,0,0"); // I2C, then serial
        run(500);
        CHECK(target[0] == 0 && target[1] == 0 && !heating(PWM1) && !heating(PWM2));
        send("0,90,0");
        target2(0); // serial, then I2C
        run(500);
        CHECK(target[0] == 0 && target[1] == 0 && !heating(PWM1) && !heating(PWM2));
        // The same for a clear of the e-stop latch, and what follows it.
        hostIsr();
        run(1);
        Wire.hostWrite("C");
        run(1);
        send("1,60,0");
        CHECK(!estop && target[0] == 60);
        hostIsr();
        run(1);
        send("C");
        target2(55);
        CHECK(!estop && target[0] == 55);
        send("0,0,0");
        run(phase % 100 + 3);
    }

    // Both in the same pass, or behind other lines: the newer one counts, and what
    // came before an I2C target or clear is refused.
    const auto i2cNow = [](float t) {
        const float f[2] = {t, 0};
        Wire.hostWrite(std::string((const char *)f, 8));
    };
    const std::string on = "0,90,0\n", off = "0,0,0\n";
    const auto offNow = [] { return target[0] == 0 && target[1] == 0 && !heating(PWM1) && !heating(PWM2); };
    for (int phase = 0; phase < 250; phase += 25)
    {
        run(phase);
        Serial.out.clear();
        Serial.in = on; // serial, then I2C
        i2cNow(0);
        run(500);
        CHECK(offNow() && printed("ERR: STALE, send it again\r\n"));
        Serial.in = "1,90,0\n2,90,0\n1,80,0\n0,70,0\n";
        i2cNow(0);
        run(500);
        CHECK(offNow());
        i2cNow(90); // I2C, then serial
        Serial.in = off;
        run(500);
        CHECK(offNow());
        Serial.in = "1,30,0\n2,30,0\n1,40,0\n";
        i2cNow(90);
        Serial.in += off;
        run(500);
        CHECK(offNow());
        // A line that I2C splits is older than it, read or not.
        Serial.in = "0,9";
        run(phase % 50 ? 1 : 0);
        i2cNow(0);
        Serial.in += "0,0\n";
        run(500);
        CHECK(offNow());
        // One begun after it is not.
        i2cNow(0);
        Serial.in = "0,50,0\n";
        run(500);
        CHECK(target[0] == 50 && heating(PWM1));

        // The clear of the latch: a target from before it does not count, by either
        // way and before either clear. One after it does.
        for (int clear = 0; clear < 2; clear++)
        {
            const auto stop = [] {
                hostIsr();
                run(2);
            };
            const auto clearNow = [&] {
                if (clear)
                    Wire.hostWrite("C");
                else
                    Serial.in += "C\n";
            };
            stop();
            Serial.in = on + on;
            clearNow();
            run(500);
            CHECK(!estop && offNow());
            stop();
            i2cNow(90);
            clearNow();
            run(500);
            CHECK(!estop && offNow());
            stop();
            clearNow();
            Serial.in += "0,45,0\n";
            run(500);
            CHECK(!estop && target[0] == 45);
            stop();
            clearNow();
            run(2);
            i2cNow(35);
            run(500);
            CHECK(!estop && target[0] == 35);
        }
        // An I2C target that is refused does not replace a good one that waits for
        // the next pass.
        send("0,90,0");
        Serial.out.clear();
        i2cNow(0);
        i2cNow(NAN);
        run(500);
        CHECK(offNow() && printed("ERR: I2C target refused\r\n"));
        i2cNow(150);
        i2cNow(30);
        run(500);
        CHECK(target[0] == 30 && target[1] == 30);
        // It leaves the serial line before it alone too.
        Serial.in = "0,55,0\n";
        i2cNow(NAN);
        run(500);
        CHECK(target[0] == 55);
    }
    // What an overrun dropped is not counted against the lines after it.
    Serial.in = std::string(63, 'x');
    run(1);
    Serial.in = "yyy";
    i2cNow(40);
    run(150);
    CHECK(target[0] == 40);
    send("0,42,0");
    CHECK(target[0] == 42);
    send("0,0,0");

    // An OFF turns the heaters off in the same pass, not at the next reading.
    send("0,60,0");
    run(300);
    CHECK(heating(PWM1) && heating(PWM2));
    CHECK(send("OFF 1").empty());
    CHECK(!heating(PWM1) && hostPwm[PWM2] > 0 && target[0] == 0 && target[1] == 60);
    run(500);
    CHECK(!heating(PWM1) && heating(PWM2));
    CHECK(send(" OFF 2 \r").empty() && hostPwm[PWM2] == 0 && target[1] == 0);
    send("0,60,0");
    run(300);
    CHECK(send("OFF").empty());
    CHECK(offNow() && hostPwm[PWM1] == 0 && hostPwm[PWM2] == 0);
    for (const char *bad : {"OFF 0", "OFF 3", "OFF1", "OFF 1 2", "OFF x", "OFF,1", "OFFC", "OFF 12", "OFFF", "O FF", "OF", "OFF 0,60,0", "OFF 1,0,60"})
    {
        send("0,60,0");
        CHECK(send(bad).substr(0, 4) == "ERR:" && target[0] == 60 && target[1] == 60);
    }
    // It counts however old it is, also behind a newer I2C target, while the
    // heaters are on. No other old line does, a target of 0 included.
    struct { const char *before, *after; float t0, t1; } offs[] = {
        {"OF", "F\n", 0, 0}, {"", "OFF\n", 0, 0}, {"OFF ", "1\n", 0, 60}, {"OFF 2", "\n", 60, 0},
        {"0,0", ",0\n", 60, 60}, {"1,0,0", "\n", 60, 60}, {"OFF ", "3\n", 60, 60}, {"OFF", " C\n", 60, 60},
        {"OFF", "0,60,0\n", 60, 60}, {"OFF                                      ", "\n", 0, 0}};
    for (const auto &l : offs)
    {
        Serial.out.clear();
        Serial.in = l.before;
        run(1);
        if (!*l.before)
            Serial.in = "O"; // unread when the target comes
        i2cNow(60);
        Serial.in += *l.before ? l.after : "FF\n";
        run(500);
        CHECK(target[0] == l.t0 && target[1] == l.t1);
        CHECK(heating(PWM1) == (l.t0 > 0) && heating(PWM2) == (l.t1 > 0));
        CHECK(printed("ERR: STALE, send it again\r\n") == (l.t0 && l.t1));
    }
    // Nor does it matter what is before it in its line, a cut one or too much, and a
    // zero byte does not hide it.
    struct { std::string off; float t0, t1; } ends[] = {
        {"OFF", 0, 0}, {" off \r", 0, 0}, {"OFF 1", 0, 60}, {"Off  2 ", 60, 0}, {std::string("OFF\0", 4), 0, 0}, {std::string("OFF 1\0", 6), 0, 60}};
    for (const std::string &cut : {std::string(), std::string("1,9"), std::string("0,60,0"), std::string("O"), std::string("OF"), std::string("OFF "),
                                   std::string("OFF 2"), std::string("OFF 3"), std::string("1,60\0", 5), std::string(39, 'x'), std::string(50, '7')})
        for (const auto &e : ends)
        {
            send("0,60,0");
            run(300);
            CHECK(heating(PWM1) && heating(PWM2));
            CHECK(send(cut + e.off).empty());
            const bool two = cut.find("OFF") != std::string::npos; // two OFFs are for both
            const float t0 = two ? 0 : e.t0, t1 = two ? 0 : e.t1;
            CHECK(target[0] == t0 && target[1] == t1);
            CHECK((hostPwm[PWM1] > 0) == (t0 > 0) && (hostPwm[PWM2] > 0) == (t1 > 0));
            CHECK(send("1,30,0").empty() && target[0] == 30); // the next line is a new one
        }
    // Two OFFs in a line are two lines without the line end between them, so both heaters
    // go off. The count starts again with each line.
    for (const char *line : {"OFFOFF 1", "OFF OFF 1", "OFF 1OFF 2", "OFF 2OFF 1", "OFF 1 OFF 2", "OFF1OFF 2", "OFF 2,60,0OFF 1", "off 1off 1", "OFFOFFOFF 2"})
    {
        send("0,60,0");
        CHECK(send(line).empty() && offNow());
        send("0,60,0");
        CHECK(send("OFF 1").empty() && target[0] == 0 && target[1] == 60);
        send("OFF 1 x"); // refused, and not counted against the next line
        CHECK(send("OFF 1").empty() && target[1] == 60);
        Serial.in = "OFF 1 x";
        run(5100); // dropped
        CHECK(send("OFF 1").empty() && target[1] == 60);
        Serial.in = "OFF 1 x";
        run(1);
        Serial.in = std::string(63, 'x');
        run(150);
        send("0,60,0");
        CHECK(send("OFF 1").empty() && target[1] == 60);
        Serial.in = std::string(63, 'x');
        run(1);
        Serial.in = "\nOFF 1 x"; // in dropped input
        run(150);
        const float both[2] = {60, 0};
        Wire.hostWrite(std::string((const char *)both, 8));
        run(1);
        CHECK(send("OFF 1").empty() && target[1] == 60);
    }

    // Half a line that stops for 5 s is dropped: neither its rest nor a line end runs it.
    // An OFF in it counts, also with its rest only.
    const std::string cutReply = "ERR: line cut, send it again\r\n";
    struct { const char *half, *rest; float t0, t1; bool cut; } cuts[] = {
        {"0,60,0", "\n", 20, 20, true}, {"0,6", "0,0\n", 20, 20, true}, {"0,60,0 ", "0,50,0\n", 50, 50, true}, {"C", "\n", 20, 20, true},
        {"7777777777777777777777777777777777777777777777777777", "0,50,0\n", 50, 50, true}, {"OFF", "\n", 0, 0, false}, {"0,60,0OFF ", "0,50,0\n", 50, 50, false},
        {"1,6OFF 1", "\n", 0, 20, false}, {"OF", "F\n", 0, 0, true}, {"OFF 2", "0,60,0\n", 60, 60, false}, {"OFF ", "1\n", 0, 0, false}, {"", "0,60,0\n", 60, 60, false}};
    for (const auto &c : cuts)
        for (int gap : {4900, 5100, 20000})
        {
            if (gap == 4900 && *c.half)
                continue; // the other rows are about the drop
            send("0,20,0");
            Serial.out.clear();
            Serial.in = c.half;
            run(4900);
            CHECK(target[0] == 20 && target[1] == 20 && !printed("ERR"));
            Serial.out.clear();
            run(gap - 4900);
            const bool dropped = gap > 5000 && *c.half;
            CHECK(printed(cutReply.c_str()) == (dropped && c.cut));
            const char *off = strstr(c.half, "OFF"); // it counts then, with nothing behind it
            if (dropped && off)
                CHECK(target[0] == (!strcmp(off, "OFF 2") ? 20 : 0) && target[1] == (!strcmp(off, "OFF 1") ? 20 : 0));
            else
                CHECK(target[0] == 20 && target[1] == 20);
            Serial.in = c.rest;
            run(2);
            CHECK(target[0] == c.t0 && target[1] == c.t1);
        }
    // One typed slowly counts.
    send("0,20,0");
    for (const char *k : {"0", ",", "6", "0", ",", "0", "\n"})
    {
        run(4900);
        Serial.in = k;
        run(1);
    }
    CHECK(target[0] == 60 && target[1] == 60);
    // A byte that is there when the 5 s end, but not read yet, is not late.
    send("0,20,0");
    Serial.in = "0,60,";
    run(1);
    hostMs += 5000;
    Serial.in = "0\n";
    run(1);
    CHECK(target[0] == 60);
    send("0,0,0");
    chip[0] = chip[1] = celsius(70); // warm enough, or it would be a no-rise fault
    lateByte::test(run, [] { return target[0] == 60 && target[1] == 60; }, "0,60,", "0\n", "0,60,0\n", "0,6OFF");
    lateByte::cuts(run, [] { return std::make_pair(target[0], target[1]); }, {"0,60,0", "1,90,0", "2,50,10", "0,1,2", " 1 , 45.5 , 100 "});
    chip[0] = chip[1] = celsius(20);
    // What is left of an old line does not make the next one old.
    Serial.in = "0,7";
    run(1);
    i2cNow(30);
    run(1);
    run(6000);
    Serial.in = "0,50,0\n";
    run(2);
    CHECK(target[0] == 50);

    // While input is dropped after a full buffer an I2C target counts, so an OFF does
    // too, and nothing else.
    struct { std::string in; float t0, t1; } drops[] = {
        {"\nOFF\n", 0, 0}, {"OFF\n", 0, 0}, {"\noff 1\r\n", 0, 60}, {"\nOFF 2\n0,70,0\n", 60, 0}, {"\nOFF 1\nOFF 2\n", 0, 0},
        {"\n0,0,0\n", 60, 60}, {"\nOFF 3\n", 60, 60}, {"\nOFF 1,5,0\n", 60, 60}, {"\nO\nFF\n", 60, 60}, {"\nC\n", 60, 60}};
    for (const auto &d : drops)
    {
        run(150);
        Serial.in = std::string(63, 'x');
        run(1);
        i2cNow(60);
        run(25);
        Serial.out.clear();
        Serial.in = d.in;
        run(1);
        CHECK(target[0] == d.t0 && target[1] == d.t1 && !printed("ERR"));
        run(500);
        CHECK(heating(PWM1) == (d.t0 > 0) && heating(PWM2) == (d.t1 > 0));
    }
    // The target comes just before it, or half of it after the drop has ended.
    for (int late : {0, 150})
    {
        Serial.in = std::string(63, 'x');
        run(1);
        Serial.in = "\nOF";
        run(1 + late);
        i2cNow(60);
        if (late)
            run(1);
        Serial.in = "F\n";
        run(500);
        CHECK(offNow());
    }
    // An OFF without its line end counts when the drop ends, whatever comes then.
    for (const char *rest : {"\n", "1,30,0\n"})
    {
        Serial.in = std::string(63, 'x');
        run(1);
        i2cNow(60);
        Serial.in = "\nOFF";
        run(90);
        CHECK(target[0] == 60 && target[1] == 60);
        run(20);
        CHECK(offNow());
        Serial.in = rest;
        run(1);
        CHECK(target[0] == (*rest == '1' ? 30 : 0) && target[1] == 0);
        send("OFF");
    }
    // The buffer fills up again: what was lost may have been an OFF.
    Serial.in = std::string(63, 'x');
    run(1);
    i2cNow(60);
    run(2);
    CHECK(target[0] == 60);
    Serial.out.clear();
    Serial.in = std::string(62, 'x');
    run(1);
    CHECK(target[0] == 60);
    Serial.in = std::string(63, 'x');
    run(1);
    CHECK(offNow() && !printed("ERR"));
    run(150);

    // The target comes after its turn in the pass, and the OFF is read first.
    for (const char *l : {"OFF\n", "OFF 1\n"})
    {
        i2cNow(60);
        Serial.in = l;
        pollSerial();
        run(500);
        CHECK(target[0] == 0 && !heating(PWM1));
        CHECK(target[1] == (l[3] == ' ' ? 60 : 0));
    }
    // It clears neither a fault nor the e-stop latch, old or new.
    for (const char *half : {"OFF", "OFF 1"})
    {
        send("0,60,0");
        CHECK(!fault);
        Serial.in = half;
        run(1);
        chip[0] = 0;
        run(1000);
        CHECK(fault);
        chip[0] = celsius(20);
        run(2000);
        CHECK(send("").find("ERR") == std::string::npos && fault);
        send(half);
        CHECK(fault);
        send("0,0,0");
        CHECK(!fault);
        Serial.in = half;
        run(1);
        hostLevel[ESTOP] = LOW;
        run(5);
        hostLevel[ESTOP] = HIGH;
        run(5);
        CHECK(send("").empty() && estop);
        send(half);
        CHECK(estop && offNow());
        send("C");
        CHECK(!estop);
    }
    // No old C clears it.
    Serial.in = "C";
    run(1);
    hostLevel[ESTOP] = LOW;
    run(5);
    hostLevel[ESTOP] = HIGH;
    run(5);
    CHECK(send("") == "ERR: STALE, send it again\r\n" && estop);
    send("C");
    CHECK(!estop);

    // A stop that ends while bytes are still being dropped does not make the
    // first line after them an old one.
    Serial.in = std::string(63, 'x');
    hostLevel[ESTOP] = LOW;
    run(20);
    for (int i = 0; i < 40; i++)
    {
        Serial.in += "0,90,0\n";
        if (i == 20)
            hostLevel[ESTOP] = HIGH;
        run(1);
    }
    run(150);
    CHECK(send("C").empty() && !estop);
    send("0,42,0");
    CHECK(target[0] == 42);
    send("0,0,0");

    // Two commands at once are both taken, one per pass.
    Serial.in = "1,45,0\n2,35,0\n";
    run(1);
    CHECK(target[0] == 45 && target[1] == 0);
    run(1);
    CHECK(target[1] == 35);
    run(250);
    CHECK(heating(PWM1) && heating(PWM2));

    // 62 bytes waiting are safe. 63 fill the buffer, so bytes may be lost: the
    // heaters go off at once, and nothing in hand or waiting is used.
    Serial.in = std::string(62, '\n');
    run(1);
    CHECK(heating(PWM1) && target[0] == 45);
    run(62);
    Serial.in = "1,9"; // half a line in hand
    run(1);
    Serial.out.clear();
    Serial.in = "0,85,0\n" + std::string(56, '\n');
    const float pending[2] = {90, 0}; // an I2C target that no tick has taken yet
    Wire.hostWrite(std::string((const char *)pending, 8));
    run(1);
    CHECK(hostLevel[EN] == LOW && hostPwm[PWM1] == 0 && hostPwm[PWM2] == 0);
    CHECK(target[0] == 0 && target[1] == 0 && setpoint[0] == 0 && setpoint[1] == 0);
    CHECK(printed("ERR: OVERRUN, heaters off\r\n"));
    CHECK(Serial.in.empty());
    // Nothing is taken until the line has been idle for 100 ms.
    for (int i = 0; i < 6; i++)
    {
        Serial.in = "0,85,0\n";
        run(99);
    }
    CHECK(target[0] == 0 && !heating(PWM1) && !heating(PWM2));
    run(2);
    CHECK(send("5,0").substr(0, 4) == "ERR:"); // the rest of the half line
    CHECK(target[0] == 0);
    send("2,30,0");
    run(250);
    CHECK(!heating(PWM1) && heating(PWM2));
    return checkReport("test_serial");
}
