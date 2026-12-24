// Host stand-in for Wire as a slave: a test calls hostWrite and hostRead as
// the bus master would.
#pragma once
#include <stdint.h>
#include <string>
struct TwoWire
{
    std::string rx, tx;
    uint8_t address = 0;
    void (*receive)(int) = nullptr;
    void (*request)() = nullptr;
    void begin(uint8_t a) { address = a; }
    void onReceive(void (*f)(int)) { receive = f; }
    void onRequest(void (*f)()) { request = f; }
    int available() { return (int)rx.size(); }
    int read()
    {
        if (rx.empty())
            return -1;
        const int c = (unsigned char)rx[0];
        rx.erase(0, 1);
        return c;
    }
    size_t write(uint8_t b) { tx.push_back((char)b); return 1; }
    size_t write(const uint8_t *b, size_t n) { tx.append((const char *)b, n); return n; }
    void hostWrite(const std::string &s) { rx = s; receive((int)s.size()); }
    std::string hostRead() { tx.clear(); request(); return tx; }
};
inline TwoWire Wire;
