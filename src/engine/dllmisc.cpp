#include "engine/dllmisc.h"

#include "engine/game.h"
#include "objects/behaviour.h"

#include <cstring>

namespace bloomoo::engine {

namespace {
DllWindow* g_window = nullptr;  // 0x102480e8
void* g_instance = nullptr;     // 0x102480e4
}

void dllSet(DllWindow* window, void* instance) {
    g_window = window;
    g_instance = instance;
}
DllWindow* dllWindow() { return g_window; }
void* dllInstance() { return g_instance; }

void onWindowCommand(int id) {
    if (id == 0x9c41) {
        if (objects::strictMode()) objects::strictCrash("PostQuitMessage (refused: ?OnWindowCommand 0x10012450)");
        return;
    }
    if (id != 0x9c44) return;
    if (!g_window) {
        if (objects::strictMode()) objects::strictCrash("?OnWindowCommand 0x10012460 (CWindow::Invalidate of a null window)");
        return;
    }
    g_window->invalidate();
    g_window->redraw(false);
}

uint32_t DllColor::convert(int32_t to) const {
    if (auto f = game().colorConvert) return f(*this, to);
    if (to == model || (model != 4 && model != 5)) return pixel;
    uint8_t b1 = (uint8_t)(pixel >> 8), b2 = (uint8_t)(pixel >> 16), b3 = (uint8_t)(pixel >> 24);
    if (to == 6) return (uint32_t)(int32_t)(int16_t)(uint16_t)(((uint16_t)(b1 >> 3) << 5 | (uint16_t)(b2 >> 3)) << 5) | (uint32_t)(b3 >> 3);
    if (to == 7) return (uint32_t)(int32_t)(int16_t)(uint16_t)(((uint16_t)(b1 >> 3) << 6 | (uint16_t)(b2 >> 2)) << 5) | (uint32_t)(b3 >> 3);
    return pixel;
}

uint32_t DllColor::getInBPP(int32_t bpp) const {
    if (auto f = game().colorGetInBPP) return f(*this, bpp);
    switch (bpp) {
    case 15: return convert(6);
    case 16:
        if (model != 4 && model != 5) return pixel;
        return convert(7);
    case 24:
    case 32: return pixel;
    default: return (uint32_t)bpp;
    }
}

bool colorEqual(const DllColor& a, const DllColor& b) {
    uint32_t v = b.pixel;
    if (a.model != b.model) v = b.convert(a.model);
    return a.pixel == v;
}

bool colorNotEqual(const DllColor& a, const DllColor& b) { return !colorEqual(a, b); }

MemStream::MemStream(std::vector<uint8_t> file) : length((int32_t)file.size()), data(std::move(file)) {}

// a read past the buffer is the dll's read of foreign memory: strict stops, the guard reads 0
uint8_t MemStream::byteAt(int64_t at) const {
    if (at < 0 || at >= (int64_t)data.size()) {
        if (objects::strictMode()) objects::strictCrash("CMemStream 0x100d6ad0 (a read past the buffer)");
        return 0;
    }
    return data[(size_t)at];
}

void MemStream::align() {
    if (bit > 0) {
        ptr++;
        bit = 0;
    }
}

void MemStream::move(int32_t n) {
    if (bit > 0) ptr++;
    ptr += n;
    bit = 0;
}

uint32_t MemStream::getBit() {
    int32_t b = bit;
    uint8_t v = byteAt(ptr);
    bit = b + 1;
    if (bit > 7) {
        ptr++;
        bit = 0;
    }
    return (uint32_t)(v >> ((7u - (uint32_t)b) & 0x1f)) & 1;
}

uint32_t MemStream::getBits(int32_t n) {
    uint32_t v = 0;
    for (; n > 0; n--) v = v * 2 | getBit();
    return v;
}

uint32_t MemStream::getSignedBits(int32_t n) {
    if (n <= 0) return 0;
    uint32_t v = 0u - getBit();
    for (n--; n > 0; n--) v = v * 2 | getBit();
    return v;
}

void MemStream::getBytes(uint8_t* dst, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) dst[i] = byteAt(ptr + i);
    ptr += n;
}

uint8_t MemStream::getChar() {
    align();
    return byteAt(ptr++);
}

uint16_t MemStream::getShortint() {
    align();
    uint16_t v = (uint16_t)(byteAt(ptr) | byteAt(ptr + 1) << 8);
    ptr += 2;
    return v;
}

uint32_t MemStream::getInt() {
    align();
    uint32_t v = 0;
    for (int i = 3; i >= 0; i--) v = v << 8 | byteAt(ptr + i);
    ptr += 4;
    return v;
}

}
