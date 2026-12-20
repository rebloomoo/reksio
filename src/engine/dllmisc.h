#pragma once
// the dll's small exports no engine code calls: the dll entry helpers, CError, CColor's
// comparisons and CMemStream. N and W the same code. unreachable in RiKN/RiKwA: every function
// has no reference but the export table
#include <cstdint>
#include <vector>

namespace bloomoo::engine {

// ?fnBlooMooDLL N 0x1000e730 / W 0x1000e770: 0x2a
inline int fnBlooMooDLL() { return 0x2a; }

// what ?set and ?OnWindowCommand use of the stored window: CWindow::Invalidate() N 0x1000410b and
// CWindow::Redraw (vt 0x28)
struct DllWindow {
    virtual ~DllWindow() = default;
    virtual void invalidate() = 0;
    virtual void redraw(bool flag) = 0;
};
// ?set N 0x10012430 / W 0x100125d0 (window, instance): the statics 0x102480e8 and 0x102480e4
void dllSet(DllWindow* window, void* instance);
DllWindow* dllWindow();
void* dllInstance();
// ?OnWindowCommand N 0x10012450 / W 0x100125f0 (window, instance, id); both arguments unread:
// 0x9c41 PostQuitMessage(0) (refused: strictCrash, the guard does nothing); 0x9c44 the stored
// window's Invalidate() and Redraw(0) (a null one: strictCrash, the guard does nothing); any
// other id nothing
void onWindowCommand(int id);

// CError (8 bytes): +0 the last error, +4 the type
struct DllError {
    int32_t last = 0;  // CError() N 0x100f5020: 0
    int32_t type = 1;  // 1; ~CError N 0x100f5040 empty
    // GetType N 0x1000e750 / Type N 0x1000e760: +4
    int32_t getType() const { return type; }
    void setType(int32_t t) { type = t; }
    // LastError N 0x100f5050: +0
    int32_t lastError() const { return last; }
    // operator<<(int) N 0x100f5060: +0 = the value
    void put(int32_t v) { last = v; }
    // operator<<(char*) N 0x100f5070: returns 0, nothing stored
    int32_t put(const char*) { return 0; }
};

// CColor: +0x10 the pixel, +0x14 the model
struct DllColor {
    uint32_t pixel = 0;
    int32_t model = 0;

    // the ctors (port wave 9c), each with the CXObject bytes (+4 byte, +8, +0xc byte) 0 and the
    // vtable 0x1019c498. N and W the same code (W masked). unreachable in RiKN/RiKwA: no reference
    // but the export table
    DllColor() = default;
    // CColor(short, _colormodel) N 0x100b1eb0 / W 0x100b28c0: +0x10 the short sign extended,
    // +0x14 the model
    DllColor(int16_t p, int32_t m) : pixel((uint32_t)(int32_t)p), model(m) {}
    // CColor(uchar, uchar, uchar, uchar) N 0x100b1f20 / W 0x100b2930: +0x11, +0x12, +0x13 the
    // first three, +0x10 the fourth, +0x14 5
    DllColor(uint8_t b11, uint8_t b12, uint8_t b13, uint8_t b10) { Set(b11, b12, b13, b10); }
    // CColor(int) N 0x100b1f70 / W 0x100b2980 and CColor(_pixel) N 0x100b1fa0 / W 0x100b29b0 (the
    // same code): +0x10 the value, +0x14 5
    explicit DllColor(int32_t v) : pixel((uint32_t)v), model(5) {}
    // CColor(uchar r, uchar g, uchar b) N 0x100b1ee0 / W 0x100b28f0 (port-rikn): +0x11, +0x12, +0x13 the three
    // bytes, +0x14 4; the byte +0x10 is never written (what the storage held: GetPixel 0x100b9280's stack
    // CColor and SetBackground 0x100ca0f0's, whose ports read only the three bytes). the port starts it at 0
    DllColor(uint8_t b11, uint8_t b12, uint8_t b13)
        : pixel((uint32_t)b11 << 8 | (uint32_t)b12 << 16 | (uint32_t)b13 << 24), model(4) {}
    // the copy ctor N 0x100b1fd0, ~CColor N 0x100b2000 (the CXObject vtable back) and operator= N 0x100b2010
    // (+0x10 and +0x14 of the by-value argument) are this struct's implicit copy, dtor and assignment
    static DllColor fromPixel(uint32_t p) { return DllColor((int32_t)p); }
    // set(int) N 0x100b2030 / W 0x100b2a40: +0x14 5, +0x10 the value
    void set(int32_t v) {
        model = 5;
        pixel = (uint32_t)v;
    }
    // Set(uchar, uchar, uchar, uchar) N 0x100b20a0 / W 0x100b2ab0: +0x10 the fourth, +0x11..+0x13
    // the first three, +0x14 5
    void Set(uint8_t b11, uint8_t b12, uint8_t b13, uint8_t b10) {
        pixel = (uint32_t)b10 | (uint32_t)b11 << 8 | (uint32_t)b12 << 16 | (uint32_t)b13 << 24;
        model = 5;
    }
    // Set(short, _colormodel) N 0x100b2050 / W 0x100b2a60 (port-rikn): +0x14 the model, +0x10 the short sign
    // extended (MOVSX)
    void Set(int16_t p, int32_t m) {
        model = m;
        pixel = (uint32_t)(int32_t)p;
    }
    // getPixel N 0x10012e80 / W 0x10013020: *out = +0x10
    void getPixel(uint32_t* out) const { *out = pixel; }

    // CColor::Convert N 0x100b20d0 (W 0x100b2ae0): the same model, or a model other than 4 / 5:
    // the pixel; 4 / 5 to 6: 555 of the bytes +0x11, +0x12, +0x13 (high to low, the top two
    // through a sign extended short), to 7: 565 the same way; any other target: the pixel
    uint32_t convert(int32_t to) const;
    // CColor::GetInBPP N 0x100b21a0 (W 0x100b2bb0): 15 Convert(6); 16 the 565 of a model 4 / 5
    // colour, else the pixel; 24 / 32 the pixel; any other depth is given back
    uint32_t getInBPP(int32_t bpp) const;
};
// riwc (dllmisc_riwc.cpp): CColor::Convert 0x10018190 gives the asked model back where it
// converts nothing; GetInBPP 0x10018230 goes through Convert for 15 / 16 / 24 / 32
uint32_t colorConvertRiwc(const DllColor& c, int32_t to);
uint32_t colorGetInBPPRiwc(const DllColor& c, int32_t bpp);
// operator==(CColor&, CColor&) N 0x100b2290 / != N 0x100b2300: b's pixel, converted to a's model
// when the models differ (a copy of b with the CXObject members 0), against a's pixel
bool colorEqual(const DllColor& a, const DllColor& b);
bool colorNotEqual(const DllColor& a, const DllColor& b);

// CMemStream: +0 the length, +4 the CDataBuffer, +8 the read pointer, +0xc the bit position
struct MemStream {
    // CMemStream(file) N 0x100d69d0 / W 0x100d6a50: +0..+0xc 0; +0 the file's length (vt 0x28),
    // +4 a new CDataBuffer(length, 0x11), +8 its data (+0x10), the file read into it (vt 0x3c)
    explicit MemStream(std::vector<uint8_t> file);
    // ~CMemStream N 0x100d6aa0: +4 deleted (memory only)
    // getPtr N 0x100d6960: +8 (an offset here)
    int64_t getPtr() const { return ptr; }
    // move(n) N 0x100d6970: a started byte (+0xc > 0) skipped, +8 += n, +0xc 0
    void move(int32_t n);
    // get_bit N 0x100d6ad0: bit 7 - +0xc of the byte at +8 (MSB first); +0xc + 1, past 7 the next
    // byte and +0xc 0
    uint32_t getBit();
    // get_bits(n) N 0x100d6b20: n bits MSB first (n <= 0: 0)
    uint32_t getBits(int32_t n);
    // get_signed_bits(n) N 0x100d6b90: the first bit negated (0 or all ones), the n - 1 others
    // shifted in
    uint32_t getSignedBits(int32_t n);
    // get_bytes(dst, n) N 0x100d6c40: memcpy from +8, +8 += n (+0xc left as it is)
    void getBytes(uint8_t* dst, uint32_t n);
    // get_char / get_shortint / get_int N 0x100d6c70 / 0x100d6ca0 / 0x100d6cd0: a started byte
    // skipped (+0xc 0), then 1 / 2 / 4 bytes little endian, +8 advanced
    uint8_t getChar();
    uint16_t getShortint();
    uint32_t getInt();

    int32_t length = 0;         // +0
    std::vector<uint8_t> data;  // +4's buffer
    int64_t ptr = 0;            // +8
    int32_t bit = 0;            // +0xc

private:
    uint8_t byteAt(int64_t at) const;
    void align();
};

}
