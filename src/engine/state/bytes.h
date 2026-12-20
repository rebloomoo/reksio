#pragma once
// the bytes of a save state: little-endian whatever the machine, floats as their bit patterns,
// strings as a u32 length and the bytes. a Writer only appends; a Reader that runs out of bytes turns bad and gives
// zeros from then on, so a block is read through and bad is asked once at its end
#include "engine/x87nan.h"

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace bloomoo::engine::state {

struct Writer {
    std::vector<uint8_t> b;
    // the host's fresh nan written as the x87's (engine/x87nan.h): set while a section of host computed floats is
    // written (riwc and ric's sekai, ode and world), never for the x87 exact ones (their 7ff8 is a negated nan)
    bool x87nan = false;
    void raw(const void* p, size_t n) { b.insert(b.end(), (const uint8_t*)p, (const uint8_t*)p + n); }
    void u8(uint8_t v) { b.push_back(v); }
    void flag(bool v) { b.push_back(v ? 1 : 0); }
    void u16(uint16_t v) {
        for (int i = 0; i < 2; i++) b.push_back((uint8_t)(v >> (8 * i)));
    }
    void u32(uint32_t v) {
        for (int i = 0; i < 4; i++) b.push_back((uint8_t)(v >> (8 * i)));
    }
    void i32(int32_t v) { u32((uint32_t)v); }
    void u64(uint64_t v) {
        for (int i = 0; i < 8; i++) b.push_back((uint8_t)(v >> (8 * i)));
    }
    void i64(int64_t v) { u64((uint64_t)v); }
    void f32(float v) {
        if (x87nan) v = x87Nan(v);
        uint32_t u;
        std::memcpy(&u, &v, 4);
        u32(u);
    }
    void f64(double v) {
        if (x87nan) v = x87Nan(v);
        uint64_t u;
        std::memcpy(&u, &v, 8);
        u64(u);
    }
    void str(const std::string& s) {
        u32((uint32_t)s.size());
        raw(s.data(), s.size());
    }
    void bytes(const std::vector<uint8_t>& v) {
        u32((uint32_t)v.size());
        raw(v.data(), v.size());
    }
};

struct Reader {
    const uint8_t* p = nullptr;
    size_t size = 0;
    size_t at = 0;
    bool bad = false;
    Reader() = default;
    Reader(const uint8_t* data, size_t n) : p(data), size(n) {}
    explicit Reader(const std::vector<uint8_t>& v) : p(v.data()), size(v.size()) {}
    bool need(size_t n) {
        if (bad || size - at < n) bad = true;
        return !bad;
    }
    size_t left() const { return bad ? 0 : size - at; }
    // every byte was read and none was missing
    bool done() const { return !bad && at == size; }
    void raw(void* out, size_t n) {
        if (!need(n)) {
            std::memset(out, 0, n);
            return;
        }
        std::memcpy(out, p + at, n);
        at += n;
    }
    uint8_t u8() { return need(1) ? p[at++] : 0; }
    bool flag() { return u8() != 0; }
    uint16_t u16() {
        if (!need(2)) return 0;
        uint16_t v = 0;
        for (int i = 0; i < 2; i++) v = (uint16_t)(v | (uint16_t)p[at++] << (8 * i));
        return v;
    }
    uint32_t u32() {
        if (!need(4)) return 0;
        uint32_t v = 0;
        for (int i = 0; i < 4; i++) v |= (uint32_t)p[at++] << (8 * i);
        return v;
    }
    int32_t i32() { return (int32_t)u32(); }
    uint64_t u64() {
        if (!need(8)) return 0;
        uint64_t v = 0;
        for (int i = 0; i < 8; i++) v |= (uint64_t)p[at++] << (8 * i);
        return v;
    }
    int64_t i64() { return (int64_t)u64(); }
    float f32() {
        uint32_t u = u32();
        float v;
        std::memcpy(&v, &u, 4);
        return v;
    }
    double f64() {
        uint64_t u = u64();
        double v;
        std::memcpy(&v, &u, 8);
        return v;
    }
    std::string str() {
        uint32_t n = u32();
        if (!need(n)) return {};
        std::string s((const char*)p + at, n);
        at += n;
        return s;
    }
    std::vector<uint8_t> bytes() {
        uint32_t n = u32();
        if (!need(n)) return {};
        std::vector<uint8_t> v(p + at, p + at + n);
        at += n;
        return v;
    }
    // the next n bytes as a reader of their own (a block with its length in front)
    Reader sub(size_t n) {
        if (!need(n)) {
            Reader r;
            r.bad = true;
            return r;
        }
        Reader r(p + at, n);
        at += n;
        return r;
    }
};

}
