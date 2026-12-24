// A byte can come right after the firmware asked whether one is there, or read one. This
// sends the rest of a line at each of these moments: a half line that is 5 s old must not run, and a new
// one must. And whatever stands behind a cut must turn nothing on.
#pragma once
#include <Arduino.h>
#include "check.h"

namespace lateByte
{
inline std::string left; // what is still to come
inline int nth, askedFor; // after which question it comes
inline int how;           // in one go, a byte each time, or a byte every other pass
inline void onAvailable()
{
    if (left.empty() || --askedFor > 0)
        return;
    const size_t n = how ? 1 : left.size();
    Serial.in += left.substr(0, n);
    left.erase(0, n);
    if (how == 2)
        askedFor = 1000; // no more in this pass
}
inline bool said(const char *s) { return Serial.out.find(s) != std::string::npos; }

// run(ms) makes one pass a millisecond, on() is the output, half + rest and whole turn it
// on, and off is an off without its line end.
template <typename Run, typename On>
void test(Run run, On on, const char *half, const char *rest, const char *whole, const char *off)
{
    const auto send = [&](const std::string &s) {
        left = s;
        askedFor = nth;
        for (int i = 0; i < 80; i++)
        {
            if (how == 2)
                askedFor = i % 2 ? 1000 : nth;
            run(1);
        }
        CHECK(left.empty() && Serial.in.empty());
    };
    const auto start = [&](bool wanted) {
        Serial.onAvailable = Serial.onRead = nullptr;
        Serial.in = std::string("\n") + off + "\n";
        run(80);
        if (wanted)
        {
            Serial.in = whole;
            run(80);
        }
        CHECK(on() == wanted);
        Serial.out.clear();
        Serial.onAvailable = Serial.onRead = onAvailable;
    };
    for (nth = 1; nth <= 6; nth++)
        for (how = 0; how < (nth <= 2 ? 3 : 2); how++) // it asks twice in a pass without input
        {
            for (int gap : {10, 4900, 4996, 4997, 4998, 4999, 5000, 5001, 5002, 5100, 20000})
            {
                start(false);
                Serial.in = half;
                run(gap);
                send(rest);
                const bool cut = said("ERR: line cut, send it again");
                CHECK(cut != on());
                CHECK(gap > 4990 || !cut);
                CHECK(gap < 5010 || cut);

                start(true);
                Serial.in = off;
                run(gap);
                if (gap < 4990 || gap > 5010)
                    CHECK(on() == (gap < 5000)); // it counts without its line end
                send("\n");
                CHECK(!on() && !said("ERR"));
            }
            // New lines after a long silence.
            start(false);
            run(20000);
            send(whole);
            CHECK(on() && !said("ERR"));
            Serial.out.clear();
            run(20000);
            send(std::string(off) + "\n");
            CHECK(!on() && !said("ERR"));
        }
    start(false);
    Serial.onAvailable = Serial.onRead = nullptr;
}

// Cuts each of the lines at each of its bytes. state() is all that a line can turn on.
template <typename Run, typename State>
void cuts(Run run, State state, std::initializer_list<const char *> lines)
{
    for (const char *line : lines)
        for (size_t at = 1; at < strlen(line); at++)
        {
            if (strspn(line, " \t") >= at)
                continue; // nothing is cut off
            const auto was = state();
            Serial.in = std::string(line, at);
            run(5100);
            Serial.out.clear();
            Serial.in = std::string(line + at) + "\n";
            run(80);
            CHECK(state() == was);
            if (state() != was)
                printf("  %.*s | %s\n", (int)at, line, line + at);
        }
}
} // namespace lateByte
