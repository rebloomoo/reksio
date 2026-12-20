#pragma once
// a test's sound file
#include <cstdint>
#include <string>

// a mono 16 bit wav whose samples go up and wrap, so each frame is told apart
inline std::string rampWav(int ms, int rate, int seed) {
    int frames = rate * ms / 1000;
    std::string d = "RIFF";
    auto put32 = [&](uint32_t v) {
        for (int i = 0; i < 4; i++) d += (char)((v >> (8 * i)) & 0xff);
    };
    auto put16 = [&](uint16_t v) {
        d += (char)(v & 0xff);
        d += (char)(v >> 8);
    };
    put32(36 + frames * 2);
    d += "WAVEfmt ";
    put32(16);
    put16(1);
    put16(1);
    put32(rate);
    put32(rate * 2);
    put16(2);
    put16(16);
    d += "data";
    put32(frames * 2);
    for (int i = 0; i < frames; i++) put16((uint16_t)(int16_t)(((i * 7 + seed) % 20000) - 10000));
    return d;
}
