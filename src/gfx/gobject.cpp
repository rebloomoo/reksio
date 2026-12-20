#include "gfx/gobject.h"

#include "engine/game.h"
#include "formats/compression.h"
#include "formats/image.h"
#include "gfx/canvas.h"
#include "objects/behaviour.h"
#include "objects/misc.h"

#include <algorithm>
#include <cstring>
#include <memory>
#include <unordered_map>

namespace bloomoo::gfx {

namespace {

std::unordered_map<HeapBlock*, std::unique_ptr<HeapBlock>>& blocks() {
    static std::unordered_map<HeapBlock*, std::unique_ptr<HeapBlock>> m;
    return m;
}

// the freed blocks, their bytes gone: the address stays taken until heapReset, so malloc cannot give it to the next
// block and a pointer to a freed block never looks live again (glibc hands a freed address out at once)
std::vector<std::unique_ptr<HeapBlock>>& freed() {
    static std::vector<std::unique_ptr<HeapBlock>> v;
    return v;
}

void stop(const char* fn) {
    if (objects::strictMode()) objects::strictCrash(fn);
}

// the block's bytes at off..off + n, or null (a strict stop) when that is not inside a live block
uint8_t* at(HeapPtr p, int64_t off, int64_t n, const char* fn) {
    if (!heapLive(p) || off < 0 || n < 0 || off + n > (int64_t)p->bytes.size()) {
        stop(fn);
        return nullptr;
    }
    return p->bytes.data() + off;
}

}

HeapPtr heapNew(int64_t n, const char* fn) {
    if (n < 0 || n > (int64_t)256 << 20) {
        // operator new[] of a negative or huge count: std::bad_alloc, nothing catches it
        stop(fn);
        return nullptr;
    }
    auto b = std::make_unique<HeapBlock>();
    b->bytes.assign((size_t)n, 0);
    HeapPtr p = b.get();
    blocks().emplace(p, std::move(b));
    return p;
}

void heapDelete(HeapPtr p, const char* fn) {
    if (!p) return;
    if (!heapLive(p)) {
        stop(fn);
        return;
    }
    auto it = blocks().find(p);
    std::vector<uint8_t>().swap(it->second->bytes);
    freed().push_back(std::move(it->second));
    blocks().erase(it);
}

bool heapLive(HeapPtr p) { return p && blocks().count(p) != 0; }

void heapReset() {
    blocks().clear();
    freed().clear();
}

uint8_t heapRd8(HeapPtr p, int64_t off, const char* fn) {
    uint8_t* q = at(p, off, 1, fn);
    return q ? *q : 0;
}

uint16_t heapRd16(HeapPtr p, int64_t off, const char* fn) {
    uint8_t* q = at(p, off, 2, fn);
    if (!q) return 0;
    uint16_t v;
    std::memcpy(&v, q, 2);
    return v;
}

void heapWr8(HeapPtr p, int64_t off, uint8_t v, const char* fn) {
    if (uint8_t* q = at(p, off, 1, fn)) *q = v;
}

void heapWr16(HeapPtr p, int64_t off, uint16_t v, const char* fn) {
    if (uint8_t* q = at(p, off, 2, fn)) std::memcpy(q, &v, 2);
}

void heapCopy(HeapPtr dst, int64_t doff, HeapPtr src, int64_t soff, int64_t n, const char* fn) {
    // memcpy's count is a size_t: a negative int is a copy of about 4 GB
    if (n < 0) {
        stop(fn);
        return;
    }
    if (n == 0) return;
    uint8_t* s = at(src, soff, n, fn);
    uint8_t* d = at(dst, doff, n, fn);
    if (s && d) std::memmove(d, s, (size_t)n);
}

uint32_t colorInBpp(const engine::DllColor& c, int32_t bpp) {
    switch (bpp) {
    case 15:
        return c.convert(6);
    case 16:
        if (c.model == 4 || c.model == 5) return c.convert(7);
        return c.pixel;
    case 24:
    case 32:
        return c.pixel;
    default:
        return (uint32_t)bpp;
    }
}

FloodStatics& floodStatics() {
    static FloodStatics s;
    return s;
}

namespace {

constexpr const char* kLeft = "flood fill left scan N 0x100b7900 (a pixel outside the buffers)";
constexpr const char* kRight = "flood fill right scan N 0x100b7990 (a pixel outside the buffers)";
constexpr const char* kPush = "flood fill push N 0x100b7a20 (a pixel outside the buffers)";
constexpr const char* kFill = "flood fill N 0x100b7e60 (a span outside the buffer)";

// rep stosw of n words of the colour at the byte offset; n is ECX, unsigned
void fillWords(HeapPtr p, int64_t off, uint32_t n, uint16_t v, const char* fn) {
    if (n > (uint32_t)INT32_MAX) {
        stop(fn);
        return;
    }
    for (uint32_t i = 0; i < n; i++) {
        if (!at(p, off + (int64_t)i * 2, 2, fn)) return;
        heapWr16(p, off + (int64_t)i * 2, v, fn);
    }
}

}

int32_t floodLeft(int32_t x, int32_t y) {
    FloodStatics& s = floodStatics();
    // (y * w + x) * 2 as the dll's 32 bit mul (w zero extended) and shift
    int32_t base = (int32_t)(((uint32_t)y * (uint32_t)s.w + (uint32_t)x) << 1);
    int32_t neg = -x;
    int32_t i = 0;
    for (;;) {
        i--;
        uint16_t a = heapRd16(s.src, (int64_t)base + (int64_t)i * 2, kLeft);
        uint16_t b = heapRd16(s.dest, (int64_t)base + (int64_t)i * 2, kLeft);
        if (a == 0) break;
        if (b == s.colour) break;
        if (i < neg) break;
    }
    return x + i + 1;
}

int32_t floodRight(int32_t x, int32_t y) {
    FloodStatics& s = floodStatics();
    int32_t bound = (int32_t)(int16_t)s.w - x - 1;
    int32_t base = (int32_t)(((uint32_t)y * (uint32_t)s.w + (uint32_t)x) << 1);
    int32_t i = 0;
    for (;;) {
        i++;
        uint16_t a = heapRd16(s.src, (int64_t)base + (int64_t)i * 2, kRight);
        uint16_t b = heapRd16(s.dest, (int64_t)base + (int64_t)i * 2, kRight);
        if (i >= bound) break;
        if (a == 0) break;
        if (b == s.colour) break;
    }
    return x + i - 1;
}

void floodPush(int16_t x, uint32_t y, int32_t dir, int16_t pl, int16_t pr) {
    FloodStatics& s = floodStatics();
    int32_t sy = (int16_t)(uint16_t)y;
    int32_t left = floodLeft(x, sy);
    int32_t right = floodRight(x, sy);
    int64_t rec = (int64_t)s.count * 6;
    heapWr16(s.spans, rec, (uint16_t)left, kPush);
    heapWr16(s.spans, rec + 2, (uint16_t)y, kPush);
    heapWr16(s.spans, rec + 4, (uint16_t)(right - left + 1), kPush);
    s.count++;
    // the span: (y as a word, zero extended, * w + left) * 2, right - left + 1 words
    int32_t off = (int32_t)(((y & 0xffff) * (uint32_t)s.w + (uint32_t)left) << 1);
    fillWords(s.dest, off, (uint32_t)(right - left + 1), s.colour, kPush);
    auto open = [&](int32_t row, int32_t px) {
        int32_t o = ((int32_t)(int16_t)s.w * row + px) * 2;
        return heapRd16(s.src, o, kPush) != 0 && heapRd16(s.dest, o, kPush) != s.colour;
    };
    int32_t d16 = (int16_t)(uint16_t)dir;
    int32_t ny = d16 + sy;
    if (ny >= 0 && ny < s.h) {
        for (int32_t px = left; px <= right; px++)
            if (open(ny, px)) floodPush((int16_t)px, y + (uint32_t)dir, dir, (int16_t)left, (int16_t)right);
    }
    int32_t py = sy - d16;
    // tested against h with ny, not py (the dll's bug)
    if (py >= 0 && ny < s.h) {
        for (int32_t px = left; px < pl; px++)
            if (open(py, px)) floodPush((int16_t)px, y - (uint32_t)dir, -dir, (int16_t)left, (int16_t)right);
        for (int32_t px = pr; px <= right; px++)
            if (open(py, px)) floodPush((int16_t)px, y - (uint32_t)dir, -dir, (int16_t)left, (int16_t)right);
    }
}

void floodFillSpans() {
    FloodStatics& s = floodStatics();
    for (int32_t k = 0; k < s.count; k++) {
        int32_t x = (int16_t)heapRd16(s.spans, (int64_t)k * 6, kFill);
        int32_t y = (int16_t)heapRd16(s.spans, (int64_t)k * 6 + 2, kFill);
        int32_t n = (int16_t)heapRd16(s.spans, (int64_t)k * 6 + 4, kFill);
        int32_t off = (int32_t)(((uint32_t)s.w * (uint32_t)y + (uint32_t)x) << 1);
        fillWords(s.dest, off, (uint32_t)n, s.colour, kFill);
    }
}

HeapPtr& mulArray() {
    static HeapPtr p = nullptr;
    return p;
}

void doneMulArray() {
    if (mulArray()) {
        heapDelete(mulArray(), "__done_mul_array N 0x100bad20");
        mulArray() = nullptr;
    }
}

int32_t getDataSizeStatic(int32_t w, int32_t h, int32_t bpp) {
    return (int32_t)((uint32_t)formats::pixelSize(bpp) * (uint32_t)w * (uint32_t)h);
}

void GraphicsObject::setPixel(xrect::Point p, const engine::DllColor& c) {
    // the copy (CColor(const CColor&) N 0x100b1fd0: the CXObject part 0, +0x10 and +0x14)
    engine::DllColor copy = c;
    setPixel(p.x, p.y, copy);
}

void GraphicsObject::setPixel(int32_t x, int32_t y, const engine::DllColor& c) {
    uint32_t v = c.convert(6);
    if (bpp == 15 || bpp == 16)
        heapWr16(data, ((int64_t)w * y + x) * 2, (uint16_t)v, "CGraphicsObject::SetPixel N 0x100b9700 (outside +0x44)");
}

int32_t* GraphicsObject::getChannelSize(int32_t i) {
    if (i < 0 || i > 3) {
        stop("CGraphicsObject::GetChannelSize N 0x10013320 (an index past the four sizes)");
        return nullptr;
    }
    return &chSize[i];
}

Rect GraphicsObject::prepareFloodFill(int32_t x, int32_t y, const engine::DllColor& c, HeapPtr dest, HeapPtr spans) {
    Rect r;
    FloodStatics& s = floodStatics();
    s.colour = (uint16_t)colorInBpp(c, bpp);
    s.src = data;
    s.w = (uint16_t)w;
    s.h = (int16_t)h;
    s.dest = dest;
    ffArray = spans;
    s.spans = spans;
    s.count = 0;
    floodPush((int16_t)x, (uint32_t)y, 1, (int16_t)x, (int16_t)x);
    ffEntrances = s.count;
    const char* fn = "CGraphicsObject::PrepareFloodFill N 0x100b7cb0 (outside the records)";
    r.x0 = r.x1 = (int16_t)heapRd16(s.spans, 0, fn);
    r.y0 = r.y1 = (int16_t)heapRd16(s.spans, 2, fn);
    for (int32_t k = 0; k < s.count; k++) {
        int32_t rx = (int16_t)heapRd16(s.spans, (int64_t)k * 6, fn);
        int32_t ry = (int16_t)heapRd16(s.spans, (int64_t)k * 6 + 2, fn);
        int32_t rn = (int16_t)heapRd16(s.spans, (int64_t)k * 6 + 4, fn);
        if (rx < r.x0) r.x0 = rx;
        if (rn + rx > r.x1) r.x1 = rn + rx;
        if (ry < r.y0)
            r.y0 = ry;
        else if (ry > r.y1)
            r.y1 = ry;
    }
    return r;
}

void GraphicsObject::floodFill(const engine::DllColor& c, HeapPtr dest) {
    FloodStatics& s = floodStatics();
    s.src = data;
    s.w = (uint16_t)w;
    s.dest = dest;
    s.spans = ffArray;
    s.colour = (uint16_t)colorInBpp(c, bpp);
    s.count = ffEntrances;
    floodFillSpans();
}

void GraphicsObject::copy(GraphicsObject& src, const Rect& r) {
    const char* fn = "CGraphicsObject::Copy(CGraphicsObject*, CXRect) N 0x100b86b0 (outside a block)";
    if (((int32_t)(r.x0 == r.x1) == r.y0) == r.y1) {
        copy(src);
        return;
    }
    src.data = src.data;  // vt 0x4c GetDataPtr into +0x44
    owns = 1;
    visible = 1;
    name = src.name;
    window = src.window;
    destiny = src.destiny;
    w = r.x1 - r.x0;
    h = r.y1 - r.y0;
    bpp = src.bpp;
    pitch = formats::pixelSize(bpp) * w;
    autoClip = src.autoClip;
    clip = {};
    viewport = {};
    posX = r.x0;
    posY = r.y0;
    f90 = src.f90;
    compression = 0;
    if (owns == 1 && data) {
        heapDelete(data, fn);
        data = nullptr;
    }
    if (src.compression == 4) {
        HeapPtr sd = src.data, sa = src.alpha;
        src.deCompressRLE2();
        dataSize = getDataSizeStatic(src.w, src.h, src.bpp);
        data = heapNew(dataSize, fn);
        heapCopy(data, 0, src.data, 0, dataSize, fn);
        if (src.alpha) {
            chSize[3] = src.h * src.w;
            alpha = heapNew(chSize[3], fn);
            heapCopy(alpha, 0, src.alpha, 0, chSize[3], fn);
        }
        if (src.data) {
            heapDelete(src.data, fn);
            src.data = nullptr;
        }
        if (src.alpha) {
            heapDelete(src.alpha, fn);
            src.alpha = nullptr;
        }
        src.data = sd;
        src.alpha = sa;
        src.compression = 4;
        return;
    }
    int32_t sw = src.w;
    HeapPtr sd = src.data, sa = src.alpha;
    dataSize = getDataSizeStatic(w, h, bpp);
    data = heapNew(dataSize, fn);
    for (int32_t row = 0; row < h; row++)
        heapCopy(data, (int64_t)pitch * row, sd, (int64_t)(sw * r.y0 + r.x0) * 2 + (int64_t)src.w * row * 2, pitch, fn);
    if (src.alpha) {
        if (owns == 1 && alpha) {
            heapDelete(alpha, fn);
            alpha = nullptr;
        }
        chSize[3] = w * h;
        alpha = heapNew(w * h, fn);
        for (int32_t row = 0; row < h; row++)
            heapCopy(alpha, (int64_t)w * row, sa, (int64_t)src.w * row + sw * r.y0 + r.x0, w, fn);
    }
}

void GraphicsObject::copy(GraphicsObject& src) {
    const char* fn = "CGraphicsObject::Copy(CGraphicsObject*) N 0x100b81d0 (outside a block)";
    src.data = src.data;  // vt 0x4c GetDataPtr into +0x44
    owns = 1;
    visible = 1;
    name = src.name;
    window = src.window;
    destiny = src.destiny;
    w = src.w;
    h = src.h;
    pitch = src.pitch;
    bpp = src.bpp;
    autoClip = src.autoClip;
    clip = src.clip;
    viewport = src.viewport;
    posX = src.posX;
    posY = src.posY;
    f90 = src.f90;
    compression = 0;
    name = src.name + "copy";
    if (owns == 1 && data) {
        heapDelete(data, fn);
        data = nullptr;
    }
    if (src.compression != 4) {
        int32_t x0 = src.clip.x0;
        if (x0 != src.clip.x1 && src.clip.y0 != src.clip.y1) {
            HeapPtr sd = src.data, sa = src.alpha;
            int32_t rowOff = src.w * src.clip.y0;
            w = clip.x1 - clip.x0;
            h = clip.y1 - clip.y0;
            pitch = formats::pixelSize(bpp) * w;
            clip = {};
            dataSize = getDataSizeStatic(w, h, bpp);
            data = heapNew(dataSize, fn);
            for (int32_t row = 0; row < h; row++)
                heapCopy(data, (int64_t)pitch * row, sd, (int64_t)(rowOff + x0) * 2 + (int64_t)src.w * row * 2, pitch, fn);
            if (src.alpha) {
                if (owns == 1 && alpha) {
                    heapDelete(alpha, fn);
                    alpha = nullptr;
                }
                chSize[3] = h * w;
                alpha = heapNew(h * w, fn);
                for (int32_t row = 0; row < h; row++)
                    heapCopy(alpha, (int64_t)w * row, sa, (int64_t)src.w * row + rowOff + x0, w, fn);
            }
            viewport = {};
            return;
        }
        for (int i = 0; i < 4; i++) chSize[i] = src.chSize[i];
        dataSize = getDataSizeStatic(src.w, src.h, src.bpp);
        data = heapNew(dataSize, fn);
        heapCopy(data, 0, src.data, 0, dataSize, fn);
        if (src.alpha) {
            if (owns == 1 && alpha) {
                heapDelete(alpha, fn);
                alpha = nullptr;
            }
            chSize[3] = src.h * src.w;
            alpha = heapNew(chSize[3], fn);
            heapCopy(alpha, 0, src.alpha, 0, chSize[3], fn);
        }
        return;
    }
    HeapPtr sa = src.alpha, sd = src.data;
    src.deCompressRLE2();
    dataSize = getDataSizeStatic(src.w, src.h, src.bpp);
    data = heapNew(dataSize, fn);
    heapCopy(data, 0, src.data, 0, dataSize, fn);
    if (src.alpha) {
        chSize[3] = src.h * src.w;
        alpha = heapNew(chSize[3], fn);
        heapCopy(alpha, 0, src.alpha, 0, chSize[3], fn);
    }
    if (src.data) {
        heapDelete(src.data, fn);
        src.data = nullptr;
    }
    if (src.alpha) {
        heapDelete(src.alpha, fn);
        src.alpha = nullptr;
    }
    src.data = sd;
    src.alpha = sa;
    src.compression = 4;
}

void GraphicsObject::addOpacity(int16_t d) {
    int16_t v = (int16_t)(uint16_t)((uint16_t)opacity + (uint16_t)d);
    if (v < 0) {
        opacity = 0;
        return;
    }
    if (v > 0xff) v = 0xff;
    opacity = (uint8_t)v;
}

void GraphicsObject::join2Channels() {
    const char* fn = "CGraphicsObject::Join2Channels N 0x100ba540 (outside a block)";
    int32_t n = h * w;
    // the dll never stores or frees the block: it stays live, as the dll's leak
    HeapPtr out = heapNew((int64_t)n * 4, fn);
    for (int32_t i = 0; i < n; i++) {
        heapWr8(out, (int64_t)i * 4, heapRd8(data, (int64_t)i * 3, fn), fn);
        heapWr8(out, (int64_t)i * 4 + 1, heapRd8(data, (int64_t)i * 3 + 1, fn), fn);
        heapWr8(out, (int64_t)i * 4 + 2, heapRd8(data, (int64_t)i * 3 + 2, fn), fn);
        heapWr8(out, (int64_t)i * 4 + 3, heapRd8(alpha, i, fn), fn);
    }
}

void GraphicsObject::split() {
    const char* fn = "CGraphicsObject::Split N 0x100ba750 (outside a block)";
    int32_t n = h * w;
    chSize[3] = chSize[2] = chSize[1] = chSize[0] = n;
    red = heapNew((uint32_t)n, fn);
    green = heapNew((uint32_t)n, fn);
    blue = heapNew((uint32_t)n, fn);
    for (int32_t i = 0; i < n; i++) {
        heapWr8(red, i, heapRd8(data, (int64_t)i * 3 + 2, fn), fn);
        heapWr8(green, i, heapRd8(data, (int64_t)i * 3 + 1, fn), fn);
        heapWr8(blue, i, heapRd8(data, (int64_t)i * 3, fn), fn);
    }
    if (data) {
        heapDelete(data, fn);
        data = nullptr;
    }
}

void GraphicsObject::scale2x() {
    const char* fn = "CGraphicsObject::Scale2x W 0x100bbaa0 / riwc 0x100306b0 (outside a block)";
    const int32_t nh = h / 2, nw = w / 2;
    HeapPtr px = heapNew((uint32_t)((uint32_t)nh * (uint32_t)nw * 2u), fn);
    // the new alpha block is made but never written: the heap's bytes (0 here)
    HeapPtr a = alpha ? heapNew((uint32_t)((uint32_t)nh * (uint32_t)nw), fn) : nullptr;
    if (nw <= 0 || nh <= 0) {
        // the LOOPs count from nh and nw: 0 or below runs near 2^32 times
        if (objects::strictMode())
            objects::strictCrash("CGraphicsObject::Scale2x W 0x100bbaa0 / riwc 0x100306b0 (a LOOP count of 0)");
    } else {
        int64_t si = 0, di = 0;
        for (int32_t r = 0; r < nh; r++) {
            for (int32_t c = 0; c < nw; c++) {
                heapWr16(px, di, heapRd16(data, si, fn), fn);
                si += 4;
                di += 2;
            }
            si += (int64_t)nw * 4;
        }
    }
    if (data) {
        heapDelete(data, fn);
        data = nullptr;
    }
    if (alpha) {
        heapDelete(alpha, fn);
        alpha = nullptr;
    }
    w = nw;
    h = nh;
    data = px;
    alpha = a;
}

void GraphicsObject::splitOn2(HeapPtr src, int32_t n) {
    const char* fn = "CGraphicsObject::SplitOn2 N 0x100ba840 (outside a block)";
    flush();
    data = heapNew((uint32_t)(n * 3), fn);
    alpha = heapNew((uint32_t)n, fn);
    for (int32_t i = 0; i < n; i++) {
        heapWr8(data, (int64_t)i * 3, heapRd8(src, (int64_t)i * 4, fn), fn);
        heapWr8(data, (int64_t)i * 3 + 1, heapRd8(src, (int64_t)i * 4 + 1, fn), fn);
        heapWr8(data, (int64_t)i * 3 + 2, heapRd8(src, (int64_t)i * 4 + 2, fn), fn);
        heapWr8(alpha, i, heapRd8(src, (int64_t)i * 4 + 3, fn), fn);
    }
}

void GraphicsObject::alloc(int32_t nw, int32_t nh, int32_t, int32_t) {
    const char* fn = "CGraphicsObject::alloc N 0x100ba8e0";
    flush();
    w = nw;
    pitch = nw;
    h = nh;
    chSize[0] = chSize[1] = chSize[2] = chSize[3] = 0;
    dataSize = getDataSizeStatic(w, h, bpp);
    data = heapNew((uint32_t)dataSize, fn);
    alpha = heapNew((uint32_t)(h * w), fn);
}

void GraphicsObject::allocData() {
    flush();
    data = heapNew((uint32_t)getDataSizeStatic(w, h, bpp), "CGraphicsObject::Alloc N 0x100ba970");
}

void GraphicsObject::invertColors() {
    if (!data || bpp != 15) return;
    const char* fn = "CGraphicsObject::InvertColors N 0x100bb440 (below +0x44)";
    // LOOP on ECX = w * h - 1: pixel ECX, then ECX - 1 while not 0
    uint32_t i = (uint32_t)w * (uint32_t)h - 1;
    do {
        int64_t off = (int64_t)(int32_t)(i * 2);
        if (!heapLive(data) || off < 0 || off + 2 > (int64_t)data->bytes.size()) {
            stop(fn);
            return;
        }
        uint16_t v = heapRd16(data, off, fn);
        uint16_t r = (uint16_t)((0x1f - (v & 0x1f)) | ((0x1f - ((v & 0x3e0) >> 5)) << 5) | ((0x1f - ((v & 0x7c00) >> 10)) << 10));
        heapWr16(data, off, r, fn);
        i--;
    } while (i != 0);
}

void GraphicsObject::outline(int16_t colour, int32_t n) {
    const char* fn = "CGraphicsObject::outline N 0x100bb4f0 (outside a block)";
    int32_t last = (h - 1) * w;
    HeapPtr d = data;
    uint16_t c = (uint16_t)colour;
    for (int32_t k = 0; k < n; k++) {
        int32_t row = w * k;
        for (int32_t i = 0; i < w; i++) {
            heapWr16(d, (int64_t)(row + i) * 2, c, fn);
            heapWr8(alpha, (int64_t)row + i, 0xff, fn);
            heapWr16(d, (int64_t)(last - row + i) * 2, c, fn);
            heapWr8(alpha, (int64_t)last - row + i, 0xff, fn);
        }
        for (int32_t j = 0; j < h; j++) {
            heapWr16(d, (int64_t)(w * j + k) * 2, c, fn);
            heapWr8(alpha, (int64_t)w * j + k, 0xff, fn);
            heapWr16(d, (int64_t)(w * (j + 1) - k) * 2 - 2, c, fn);
            heapWr8(alpha, (int64_t)(w * (j + 1) - k) - 1, 0xff, fn);
        }
    }
}

void GraphicsObject::fitRect(const Rect& r) {
    posX = (r.x1 - w - r.x0) / 2 + r.x0;
    posY = (r.y1 - h - r.y0) / 2 + r.y0;
}

void GraphicsObject::fitObject(const Drawable& o) {
    Rect r = o.boundingBox();
    posX = (r.x1 - w - r.x0) / 2 + r.x0;
    posY = (r.y1 - h - r.y0) / 2 + r.y0;
}

Rect GraphicsObject::getAbsoluteBoundingBox() const {
    Rect r{posX, posY, posX + w, posY + h};
    if (clip.x1 - clip.x0 != 0 && clip.y1 - clip.y0 != 0) {
        Rect c = clip;
        c.x0 += posX;
        c.x1 += posX;
        c.y0 += posY;
        c.y1 += posY;
        r = objects::commonRect(r, c);
    }
    return r;
}

void GraphicsObject::blend(HeapPtr src, HeapPtr table, int32_t off, uint32_t level) {
    const char* fn = "CGraphicsObject::Blend N 0x100ba2f0 (outside a block)";
    if (!destiny) {
        // vt 0x4c of a null +0x2c
        stop("CGraphicsObject::Blend N 0x100ba2f0 (no destiny)");
        return;
    }
    HeapPtr dd = destiny->data;
    int32_t d = destiny->w;
    int64_t si = (int32_t)(d * 0xd2);
    int64_t di = (int32_t)(d * 0x46 + off);
    int64_t t = (int64_t)(((level << 10) & 0x3f000u));
    uint32_t rows = (uint32_t)(h - 0x23) >> 1;
    if (rows == 0 || ((uint32_t)w >> 1) == 0) {
        stop("CGraphicsObject::Blend N 0x100ba2f0 (a count of 0: the LOOP runs 2^32 times)");
        return;
    }
    auto t8 = [&](uint16_t s) { return (uint16_t)heapRd8(table, t + s, fn); };
    auto t16 = [&](uint16_t s) { return heapRd16(table, t + s, fn); };
    for (uint32_t row = 0; row < rows; row++) {
        for (uint32_t k = ((uint32_t)w >> 1); k != 0; k--) {
            uint16_t s[6];
            for (int i = 0; i < 6; i++) s[i] = heapRd16(src, si + i * 2, fn);
            uint16_t hi = (uint16_t)((t8(s[3]) << 8 | t8(s[5])) | t16(s[4]));
            uint16_t lo = (uint16_t)((t8(s[0]) << 8 | t8(s[2])) | t16(s[1]));
            heapWr16(dd, di, lo, fn);
            heapWr16(dd, di + 2, hi, fn);
            si += 12;
            di += 4;
        }
        si += (int64_t)d * 6;
        di += (int64_t)d * 4 - (int64_t)d * 2;
    }
}

void GraphicsObject::removeAllObjects() {
    if (!queue) return;
    for (engine::ValidationEntry* e : queue->entries) delete e;
    queue->entries.clear();
    delete queue;
    queue = nullptr;
}

void GraphicsObject::restoreImage() {
    if (!backup) return;
    const char* fn = "CGraphicsObject::restoreImage N 0x100bc900 (outside a block)";
    int64_t n = (int64_t)backup->size * backup->count;
    if (n < 0 || (int64_t)backup->cursor + n > (int64_t)backup->data.size()) {
        stop(fn);
        return;
    }
    if (n == 0) return;
    if (uint8_t* d = at(data, 0, n, fn)) std::memmove(d, backup->data.data() + backup->cursor, (size_t)n);
}

void GraphicsObject::setVisible(bool v) {
    if (!window) return;
    visible = v;
    stop("CGraphicsObject::Invalidate N 0x100baad0 (the model keeps no canvas or observers)");
}

void GraphicsObject::flush() {
    const char* fn = "CGraphicsObject::Flush N 0x100b8bf0";
    if (backup) {
        delete backup;
        backup = nullptr;
    }
    pack(true);
    if (owns == 1) {
        for (HeapPtr* p : {&data, &red, &green, &blue, &alpha, &f118, &held44, &heldB0}) {
            if (*p) {
                heapDelete(*p, fn);
                *p = nullptr;
            }
        }
    }
}

void GraphicsObject::pack(bool free) {
    const char* fn = "CGraphicsObject::pack N 0x100bc990";
    if (unpacked != 1) return;
    if (held44) {
        bpp = heldBpp;
        if (free && data) {
            heapDelete(data, fn);
            data = nullptr;
        }
        data = held44;
        held44 = nullptr;
        compression = 4;
    }
    if (heldB0) {
        if (free) heapDelete(alpha, fn);
        alpha = heldB0;
        heldB0 = nullptr;
    }
    unpacked = 0;
}

void GraphicsObject::deCompressRLE2() {
    const char* fn = "CGraphicsObject::DeCompressRLE2 N 0x100bb1a0";
    if (compression != 4) return;
    if (!engine::game().gobjDecompressNoHold) {
        held44 = data;
        heldB0 = alpha;
        heldBpp = bpp;
    }
    int32_t n = getDataSizeStatic(w, h, bpp);
    dataSize = n;
    // CRLECompression::__decompress: a new block of n * 10 bytes, the records until n bytes are
    // out; the input length is not read (the port's reads stop at the block's end)
    {
        HeapPtr out = heapNew((int64_t)n * 10, fn);
        if (heapLive(data) && out) {
            std::vector<uint8_t> v = formats::rleDecompress16(data->bytes.data(), data->bytes.size(), (size_t)std::max(0, n));
            std::memcpy(out->bytes.data(), v.data(), v.size());
        } else {
            stop(fn);
        }
        data = out;
    }
    int32_t na = w * h;
    {
        if (!heapLive(alpha)) {
            // __decompresschar of a null +0xb0 reads through null
            stop(fn);
            alpha = nullptr;
        } else {
            HeapPtr out = heapNew(na, fn);
            std::vector<uint8_t> v = formats::rleDecompress8(alpha->bytes.data(), alpha->bytes.size(), (size_t)std::max(0, na));
            if (out) std::memcpy(out->bytes.data(), v.data(), v.size());
            alpha = out;
        }
    }
    chSize[3] = w * h;
    compression = 0;
}

void GraphicsObject::unpack() {
    if (unpacked != 0) return;
    deCompressRLE2();
    unpacked = 1;
}

void GraphicsObject::bringBackCompressed() {
    const char* fn = "CGraphicsObject::bringBackCompressed N 0x100bb260";
    if (unpacked != 0) return;
    if (held44) {
        bpp = heldBpp;
        if (data) {
            heapDelete(data, fn);
            data = nullptr;
        }
        data = held44;
        held44 = nullptr;
        compression = 4;
    }
    if (heldB0) {
        if (alpha) {
            heapDelete(alpha, fn);
            alpha = nullptr;
        }
        alpha = heldB0;
        heldB0 = nullptr;
    }
}

}
