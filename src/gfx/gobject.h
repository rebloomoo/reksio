#pragma once
// CGraphicsObject's own dead exports (port wave 9a), on a model of the dll's object: the fields at
// their offsets and the heap blocks the members point to. the engine's graphics objects keep
// their own state (gfx::Drawable and the objects/ classes); none of them reaches a function here.
// every function below has no reference but its stub, whose only reference is the export table
// (N 0x101ce000..0x101d3000, W 0x101cc000..0x101d1000): unreachable in RiKN/RiKwA. N and W
// listings the same with the addresses masked; Scale is N's only (W exports no
// CGraphicsObject::Scale).
//
// the virtual slots these call on this (or on the source of a Copy) are the base class's, the
// vtable N 0x1019296c: GetDataPtr vt 0x4c (N 0x10013010), DeCompressRLE2 vt 0x44 (0x100bb1a0),
// Visible vt 0x7c (0x100b8bc0), Flush vt 0x80 (0x100b8bf0), the pixel size vt 0x84 (0x10013150),
// pack vt 0x28 (0x100bc990). the model has no subclass, so they are plain members.
#include "engine/dllmisc.h"
#include "engine/xvalues.h"
#include "gfx/databuffer.h"
#include "gfx/surface.h"
#include "gfx/xrect.h"

#include <cstdint>
#include <string>
#include <vector>

namespace bloomoo::gfx {

class Drawable;

// a block of operator new / new[]: the model keeps every live one, so a pointer to a freed or
// foreign block, a read or write outside a block and a failing allocation are strict stops (the
// guard reads 0, drops the write, gives a null block). a block the dll leaks stays live
struct HeapBlock {
    std::vector<uint8_t> bytes;
};
using HeapPtr = HeapBlock*;
// new[n] (the bytes are the heap's, 0 here); n below 0 or past 256 MB: std::bad_alloc
HeapPtr heapNew(int64_t n, const char* fn);
// delete / delete[] (null: nothing); a pointer that is not a live block: strict stop
void heapDelete(HeapPtr p, const char* fn);
bool heapLive(HeapPtr p);
// tests: every block freed
void heapReset();
uint8_t heapRd8(HeapPtr p, int64_t off, const char* fn);
uint16_t heapRd16(HeapPtr p, int64_t off, const char* fn);
void heapWr8(HeapPtr p, int64_t off, uint8_t v, const char* fn);
void heapWr16(HeapPtr p, int64_t off, uint16_t v, const char* fn);
// memcpy(dst + doff, src + soff, n), n a size_t: below 0 is a copy of 4 GB
void heapCopy(HeapPtr dst, int64_t doff, HeapPtr src, int64_t soff, int64_t n, const char* fn);

// CColor::GetInBPP(bpp) N 0x100b21a0 / W 0x100b2bb0: 15 Convert(6); 16: model 4 / 5 the 565 value
// (Convert(7)'s), else +0x10; 24 / 32: +0x10; any other bpp: the bpp itself
uint32_t colorInBpp(const engine::DllColor& c, int32_t bpp);

// the flood fill's statics (0x1024b220..0x1024b238, the same in W at its own addresses)
struct FloodStatics {
    HeapPtr spans = nullptr;   // 0x1024b220: 6 byte records (x, y, length as words)
    int32_t count = 0;         // 0x1024b224
    int16_t h = 0;             // 0x1024b228
    uint16_t w = 0;            // 0x1024b22c
    HeapPtr dest = nullptr;    // 0x1024b230: the buffer filled
    HeapPtr src = nullptr;     // 0x1024b234: the object's +0x44, 0 pixels are the border
    uint16_t colour = 0;       // 0x1024b238
};
FloodStatics& floodStatics();
// N 0x100b7900 / W 0x100b8310: the span's left end: from x - 1 down while the source pixel is not
// 0, the destination pixel not the colour and the step not past -x (the pixel at -1 of the row is
// read before the test: at row 0 that is before the buffer)
int32_t floodLeft(int32_t x, int32_t y);
// N 0x100b7990 / W 0x100b83a0: the right end, from x + 1 up while the step is below w - x - 1, the
// source not 0 and the destination not the colour; the end the step stopped at minus 1, so a span
// that runs into the bound leaves the last two columns out
int32_t floodRight(int32_t x, int32_t y);
// N 0x100b7a20 / W 0x100b8430 (cdecl): a span record (left, y, length) pushed, the span filled,
// then the row y + dir from left to right and the row y - dir from left below pl and from pr to
// right, each pixel that is not border and not yet the colour starting a span of its own. the row
// y - dir is tested against h with y + dir (the dll's bug)
void floodPush(int16_t x, uint32_t y, int32_t dir, int16_t pl, int16_t pr);
// N 0x100b7e60 / W 0x100b8870: every record's span filled with the colour again
void floodFillSpans();

// the mul array (0x1024b23c) __done_mul_array frees
HeapPtr& mulArray();
// CGraphicsObject::__done_mul_array N 0x100bad20 / W 0x100bae70: the array deleted, set to 0
void doneMulArray();
// CGraphicsObject::__get_data_size N 0x10012e90 / W 0x10013030 (the static, a stub of
// __get_data_size N 0x100b41d0): __get_pixel_size(bpp) * w * h
int32_t getDataSizeStatic(int32_t w, int32_t h, int32_t bpp);
// __copy_bpp24 N 0x100b4150 / W 0x100b4b60: 1; __copy_alpha24 N 0x100b4980 / W 0x100b53b0,
// __copy_blend24 N 0x100b5930 / W 0x100b6360, __copy_alpha_blend24 N 0x100b5940 / W 0x100b6370: 0
// (the 24 bit blitters are empty; their arguments are not read)
inline uint8_t copyBpp24() { return 1; }
inline uint8_t copyAlpha24() { return 0; }
inline uint8_t copyBlend24() { return 0; }
inline uint8_t copyAlphaBlend24() { return 0; }

class GraphicsObject {
public:
    std::string name;                 // +0x14
    void* window = nullptr;           // +0x24 the CWindow
    void* canvas = nullptr;           // +0x28
    GraphicsObject* destiny = nullptr;  // +0x2c
    DataBuffer2Dim* backup = nullptr;   // +0x30, addObject's copy of the pixels
    int32_t w = 0;                    // +0x38
    int32_t h = 0;                    // +0x3c
    int32_t pitch = 0;                // +0x40
    HeapPtr data = nullptr;           // +0x44
    int32_t bpp = 0;                  // +0x48
    int32_t flags = 0;                // +0x4c
    uint8_t autoClip = 1;             // +0x50
    Rect clip;                        // +0x58..+0x64
    Rect viewport;                    // +0x6c..+0x78
    int32_t posX = 0, posY = 0;       // +0x7c, +0x80
    int32_t f90 = 0;                  // +0x90
    int32_t chSize[4] = {0, 0, 0, 0}; // +0x94..+0xa0 (+0xa0 the alpha's)
    HeapPtr red = nullptr;            // +0xa4
    HeapPtr green = nullptr;          // +0xa8
    HeapPtr blue = nullptr;           // +0xac
    HeapPtr alpha = nullptr;          // +0xb0
    uint8_t alphaAsMask = 0;          // +0xb4
    uint8_t owns = 1;                 // +0xb5
    int32_t dataSize = 0;             // +0xb8
    int32_t packedSize = 0;           // +0xbc
    int32_t compression = 0;          // +0xc4
    uint8_t opacity = 0;              // +0xf8
    int32_t ffEntrances = 0;          // +0xfc
    HeapPtr ffArray = nullptr;        // +0x100
    HeapPtr f118 = nullptr;           // +0x118
    HeapPtr held44 = nullptr;         // +0x124, the packed +0x44 while unpacked
    HeapPtr heldB0 = nullptr;         // +0x128
    int32_t heldBpp = 0;              // +0x12c
    uint8_t unpacked = 0;             // +0x141
    engine::ValidationQuene* queue = nullptr;  // +0x144
    float scaleX = 1.0f, scaleY = 1.0f;  // +0x148, +0x14c
    float angle = 0.0f;               // +0x150
    uint8_t visible = 1;              // +0x154

    // getWindow N 0x10012eb0 / W 0x10013050: +0x24
    void* getWindow() const { return window; }
    // SetFlags N 0x10012ef0 / W 0x10013090, GetFlags N 0x10012f00 / W 0x100130a0: +0x4c
    void setFlags(int32_t f) { flags = f; }
    int32_t getFlags() const { return flags; }
    // GetOpacity N 0x10012f10 / W 0x100130b0: the byte +0xf8
    uint8_t getOpacity() const { return opacity; }
    // GetCompression N 0x10012f30 / W 0x100130d0, SetCompression N 0x10012f40 / W 0x100130e0: +0xc4
    int32_t getCompression() const { return compression; }
    void setCompression(int32_t c) { compression = c; }
    // GetDestiny N 0x10013000 / W 0x100131a0: +0x2c
    GraphicsObject* getDestiny() const { return destiny; }
    // SetDataPtr N 0x10013020 / W 0x100131c0: +0x44 = p, the old block left as it is
    void setDataPtr(HeapPtr p) { data = p; }
    // Scale(float, float) N 0x10013030 (no W export): +0x148, +0x14c
    void scale(float x, float y) {
        scaleX = x;
        scaleY = y;
    }
    // Rotate(float) N 0x10013050 / W 0x100131d0: +0x150
    void rotate(float a) { angle = a; }
    // Show N 0x10013110 / W 0x10013290, Hide N 0x10013120 / W 0x100132a0: vt 0x7c Visible(1 / 0)
    void show() { setVisible(true); }
    void hide() { setVisible(false); }
    // GetPitch N 0x10013130 / W 0x100132b0, SetPitch N 0x10013140 / W 0x100132c0: +0x40
    int32_t getPitch() const { return pitch; }
    void setPitch(int32_t p) { pitch = p; }
    // GetDataSize N 0x10013160 / W 0x100132e0: __get_data_size(+0x38, +0x3c, +0x48)
    int32_t getDataSize() const { return getDataSizeStatic(w, h, bpp); }
    // SetPixel(CXPoint, CColor) N 0x100131c0 / W 0x10013340: a copy of the colour (CColor's copy
    // ctor N 0x100b1fd0), SetPixel(x, y, it)
    void setPixel(xrect::Point p, const engine::DllColor& c);
    // SetPixel(int, int, CColor) N 0x100b9700 / W 0x100ba110: Convert(6) (555) written at
    // +0x44 + (w * y + x) * 2 when +0x48 is 15 or 16 (a 16 bit object gets the 555 value too); no
    // bounds test
    void setPixel(int32_t x, int32_t y, const engine::DllColor& c);
    // GetBpp N 0x10013260 / W 0x100133e0, SetBpp N 0x10013270 / W 0x100133f0: +0x48
    int32_t getBpp() const { return bpp; }
    void setBpp(int32_t b) { bpp = b; }
    // GetChannelSize(i) N 0x10013320 / W 0x100134a0: the address this + 0x94 + i * 4, i not
    // tested; past the four sizes it is another field (a strict stop here, null in the guard)
    int32_t* getChannelSize(int32_t i);
    // GetChannelRed .. GetChannelAlpha N 0x10013340..0x10013370 / W 0x100134c0..0x100134f0: the
    // addresses of +0xa4, +0xa8, +0xac, +0xb0
    HeapPtr* getChannelRed() { return &red; }
    HeapPtr* getChannelGreen() { return &green; }
    HeapPtr* getChannelBlue() { return &blue; }
    HeapPtr* getChannelAlpha() { return &alpha; }
    // SetViewport(CXRect) N 0x100133c0 / W 0x10013540, SetViewport(int, int, int, int) N
    // 0x100133f0 / W 0x10013570: +0x6c..+0x78
    void setViewport(const Rect& r) { viewport = r; }
    void setViewport(int32_t l, int32_t t, int32_t r, int32_t b) { viewport = {l, t, r, b}; }
    // GetAutoClip N 0x10013420 / W 0x100135c0, SetAutoClip N 0x10013430 / W 0x100135d0: the byte
    // +0x50
    uint8_t getAutoClip() const { return autoClip; }
    void setAutoClip(uint8_t b) { autoClip = b; }

    // PrepareFloodFill(x, y, CColor, short* dest, short* spans) N 0x100b7cb0 / W 0x100b86c0: the
    // statics set (the colour GetInBPP(+0x48), +0x44, w and h as words, dest, +0x100 = spans),
    // floodPush(x, y, 1, x, x), +0xfc the record count; the result the records' box: left and
    // right from the first record's x, top and bottom from its y, then over every record (the
    // first again) x below left, x + length past right (exclusive), y below top, else y past
    // bottom
    Rect prepareFloodFill(int32_t x, int32_t y, const engine::DllColor& c, HeapPtr dest, HeapPtr spans);
    // FloodFill(CColor, short* dest) N 0x100b7ef0 / W 0x100b8900: the statics from +0x44, w,
    // dest, +0x100, the colour, +0xfc (h not set), the records' spans filled
    void floodFill(const engine::DllColor& c, HeapPtr dest);
    // Copy(CGraphicsObject*, CXRect) N 0x100b86b0 / W 0x100b90c0: ((l == r) == t) == b (the
    // comparisons chained as the source wrote them): Copy(src); else src's vt 0x4c into its
    // +0x44, +0xb5 and +0x154 1, the name, +0x24 and +0x2c the source's, the size the rect's,
    // +0x48 the source's, +0x40 pixel size * w, +0x50 the source's, the clip and the viewport 0,
    // the position the rect's corner, +0x90 the source's, +0xc4 0, the old +0x44 deleted. a packed
    // source (+0xc4 4): unpacked (vt 0x44), all of its data (its own size) and alpha copied, its
    // unpacked buffers freed, the packed ones put back, +0xc4 4. else the rect's rows, 2 bytes a
    // pixel whatever the depth, and the alpha's, from (t * src w + l) with no bound test
    void copy(GraphicsObject& src, const Rect& r);
    // Copy(CGraphicsObject*) N 0x100b81d0 / W 0x100b8be0 (the engine's copy is
    // objects::graphicsCopy on a bitmap; this is the same function on the model, for Copy above)
    void copy(GraphicsObject& src);
    // AddOpacity(short) N 0x100b8a80 / W 0x100b9490: the byte +0xf8 plus d in 16 bits, a negative
    // word 0, above 0xff 0xff
    void addOpacity(int16_t d);
    // Join2Channels N 0x100ba540 / W 0x100ba600: a new w * h * 4 block, each pixel's three +0x44
    // bytes and its +0xb0 byte; the block is dropped (the dll leaks it)
    void join2Channels();
    // Split N 0x100ba750 / W 0x100ba810: +0x94..+0xa0 = w * h, +0xa4 / +0xa8 / +0xac new blocks of
    // it (the old ones left), red the third byte, green the second, blue the first of each 3 byte
    // pixel, then +0x44 deleted and 0
    void split();
    // SplitOn2(uchar*, n) N 0x100ba840 / W 0x100ba900: Flush (vt 0x80), +0x44 new[n * 3], +0xb0
    // new[n], each 4 byte source pixel's first three bytes and its fourth
    void splitOn2(HeapPtr src, int32_t n);
    // Scale2x W 0x100bbaa0 = riwc 0x100306b0 (N has none): nh = h / 2, nw = w / 2, a new nh * nw * 2 block and,
    // with +0xb0, a new nh * nw alpha block nothing writes; every second pixel of every second row (movsw, add esi
    // 2, then add esi nw * 4 a row: the source row taken as 2 * nw pixels), the old +0x44 and +0xb0 deleted, +0x38
    // / +0x3c / +0x44 / +0xb0 the new ones. a LOOP count of 0 (w or h below 2) runs near 2^32 times. unreachable
    // in RiKwA (no reference but the export table) and in riwc
    void scale2x();
    // alloc(w, h, , ) N 0x100ba8e0 / W 0x100ba9a0 (four arguments, the last two not read): Flush,
    // +0x38 = +0x40 = w (the pitch w, not w * pixel size), +0x3c = h, +0x94..+0xa0 0, +0xb8 =
    // __get_data_size(w, h, +0x48), +0x44 new[it], +0xb0 new[w * h]
    void alloc(int32_t w, int32_t h, int32_t, int32_t);
    // Alloc N 0x100ba970 / W 0x100baa30: Flush, +0x44 new[__get_data_size(w, h, bpp)]
    void allocData();
    // InvertColors N 0x100bb440 / W 0x100bb5c0: with +0x44 and +0x48 15, each 555 pixel from
    // w * h - 1 down to 1 inverted (pixel 0 left; w * h of 1 or less runs on below the buffer)
    void invertColors();
    // outline(short colour, int n) N 0x100bb4f0 / W 0x100bb670: for k < n: rows k and h - 1 - k
    // and columns k and w - 1 - k get the colour and the alpha 0xff; no bound test
    void outline(int16_t colour, int32_t n);
    // GetCanvas N 0x100bb650 / W 0x100bb7d0: +0x28
    void* getCanvas() const { return canvas; }
    // FitRect(CXRect) N 0x100bb660 / W 0x100bb7e0: centred in the rect, (r - w - l) / 2 + l and
    // (b - h - t) / 2 + t, the division towards 0
    void fitRect(const Rect& r);
    // FitObject(CGraphicsObject*) N 0x100bb6b0 / W 0x100bb830: the same with o's vt 0xe8
    // GetBoundingBox
    void fitObject(const Drawable& o);
    // FitCanvas N 0x100bb720 / W 0x100bb8a0: nothing
    void fitCanvas() {}
    // GetAbsoluteBoundingBox N 0x100b8f40 / W 0x100b9950 (vt 0xec): (x, y, x + w, y + h), no floor
    // and no destiny cut; a clip with x1 != x0 and y1 != y0: Common (N 0x100fbc90, the zero rect
    // when it turns inside out) with the clip moved by GetPosition (vt 0xd8, N 0x100132e0: +0x7c,
    // +0x80) through CXRect::operator+=(CXPoint) N 0x100fb7d0
    Rect getAbsoluteBoundingBox() const;
    // Blend(char*, int*, int, uint) N 0x100ba2f0 / W 0x100ba3b0 (vt 0xb0, inline asm): onto the
    // destiny's pixels (vt 0x4c, its width D through Size vt 0xcc) from byte D * 0x46 + off, the
    // source from byte D * 0xd2, the table from byte (level << 10) & 0x3f000; (h - 0x23) >> 1 rows
    // of (w >> 1) dwords, each from 6 source words s: (t8[s0] << 8 | t8[s2]) | t16[s1] low and
    // (t8[s3] << 8 | t8[s5]) | t16[s4] high (t8 / t16 a byte / a word at the table plus s); after a
    // row the source skips 6 * D bytes and the destination 2 * D. a count of 0 (h below 0x25, w
    // below 2) runs the LOOP round 2^32 times
    void blend(HeapPtr src, HeapPtr table, int32_t off, uint32_t level);
    // setAlphaAsMask N 0x100bb790 / W 0x100bbc10: the byte +0xb4
    void setAlphaAsMask(uint8_t b) { alphaAsMask = b; }
    // getFFEnterances N 0x100bb7a0 / W 0x100bbc20 (+0xfc), getFFArray N 0x100bb7b0 / W 0x100bbc30
    // (+0x100)
    int32_t getFFEnterances() const { return ffEntrances; }
    HeapPtr getFFArray() const { return ffArray; }
    // toLocalAxis(int, int) N 0x100bb7c0 / W 0x100bbc40: (x - +0x7c - +0x80, y): y is not moved
    // and x loses both coordinates
    xrect::Point toLocalAxis(int32_t x, int32_t y) const { return {x - posX - posY, y}; }
    // toLocalAxis(CXRect) N 0x100bb7f0 / W 0x100bbc70: the argument not read, (x, y, x, y) of the
    // position
    Rect toLocalAxis(const Rect&) const { return {posX, posY, posX, posY}; }
    // removeAllObjects N 0x100bc8c0 / W 0x100bcd40: with a +0x144 queue: CValidationQuene::removeAll
    // (vt 0x50, N 0x100cbba0: each element's deleting dtor, memory only, then the vector emptied),
    // the queue's deleting dtor, +0x144 0
    void removeAllObjects();
    // restoreImage N 0x100bc900 / W 0x100bcd80: with a +0x30 backup: its count * size bytes from its
    // cursor over +0x44
    void restoreImage();

    // the base slots
    // vt 0x7c Visible N 0x100b8bc0: with a window (+0x24) +0x154 = v and vt 0x104 Invalidate (N
    // 0x100baad0: GetBoundingBox, the canvas's vt 0x100, the observers, +0x11c); the model keeps
    // no canvas or observer list, so a window here is a strict stop
    void setVisible(bool v);
    // vt 0x80 Flush N 0x100b8bf0: +0x30 deleted, pack(1), owning (+0xb5 1): +0x44, +0xa4, +0xa8,
    // +0xac, +0xb0, +0x118, +0x124, +0x128 deleted and 0
    void flush();
    // vt 0x28 pack(bool) N 0x100bc990: with +0x141: a held +0x124 back as +0x44 (+0x48 = +0x12c,
    // the old +0x44 deleted with the bool, +0xc4 4), a held +0x128 as +0xb0 (the old deleted with
    // the bool), +0x141 0
    void pack(bool free);
    // vt 0x44 DeCompressRLE2 N 0x100bb1a0: +0xc4 4: +0x124 / +0x128 / +0x12c keep the packed
    // buffers and depth, +0xb8 the data size, +0x44 __decompress(+0x44, +0xbc, it), +0xb0
    // __decompresschar(+0xb0, +0xa0, w * h) (a null +0xb0 is a crash), +0xa0 = w * h, +0xc4 0.
    // W 0x100bb320, riwc 0x100300d0 and ric 0x1002b900 the same. riu 0x10025ee0 and risp 0x10021c60 keep nothing
    // (GameProfile::gobjDecompressNoHold): their callers store the packed pointers where they want them back
    // (riu's CFrame::Redraw 0x10004300: +0x10c / +0x110 / +0x114)
    void deCompressRLE2();
    // vt 0x2c unpack N 0x100bca50 (W 0x100bced0, riwc 0x10031870, ric 0x1002cf00; the byte is +0x131 in riwc and
    // ric): with +0x141 0: DeCompressRLE2 (vt 0x44), +0x141 1. riu and risp have no pack / unpack
    void unpack();
    // bringBackCompressed N 0x100bb260 (W 0x100bb3e0, riwc 0x10030170, ric 0x1002b9a0): with +0x141 0: a
    // held +0x124 back as +0x44 (+0x48 = +0x12c, the old +0x44 deleted, +0xc4 4), a held +0x128 as +0xb0 (the old
    // deleted). riu 0x10025f60 is the same on +0x10c / +0x110 / +0x114 with no byte to test (the model's stays 0)
    void bringBackCompressed();
};

}
