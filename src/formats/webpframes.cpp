#include "formats/webpframes.h"

#include "platform/jobs.h"

#include <algorithm>
#include <cstring>
#include <memory>

#include <webp/decode.h>

namespace bloomoo::formats {

bool isWebpImg(const std::string& d) { return d.size() >= kWebpImgHead && std::memcmp(d.data(), kWebpImgMagic, 4) == 0; }
bool isWebpAnn(const std::string& d) {
    return d.size() >= 16 && (std::memcmp(d.data(), kWebpAnnMagic, 4) == 0 || std::memcmp(d.data(), kWebpAnnMagicV1, 4) == 0 ||
                              std::memcmp(d.data(), kWebpAnnMagicV3, 4) == 0);
}

uint32_t rd32le(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

bool isWebpShared(const std::string& d) { return d.size() >= 12 && std::memcmp(d.data(), kWebpSharedMagic, 4) == 0; }

size_t webpPixelStart(const std::string& d) {
    if (isWebpImg(d)) return kWebpImgHead;
    if (!isWebpAnn(d)) return 0;
    size_t n = rd32le((const uint8_t*)d.data() + 12);
    if (n > d.size() - 16) return 0;
    if (std::memcmp(d.data(), kWebpAnnMagicV3, 4) != 0) return 16 + n;
    // the notes are the copy's own
    if (d.size() - 16 - n < 4) return 0;
    size_t m = rd32le((const uint8_t*)d.data() + 16 + n);
    return m <= d.size() - 20 - n ? 20 + n + m : 0;
}

static void put32le(std::string& o, uint32_t v) {
    for (int i = 0; i < 4; i++) o += (char)(v >> (8 * i));
}

std::string webpSharedStub(const std::string& copy, const std::string& ref) {
    size_t n = webpPixelStart(copy);
    std::string o = kWebpSharedMagic;
    put32le(o, (uint32_t)n);
    o.append(copy, 0, n);
    put32le(o, (uint32_t)ref.size());
    o += ref;
    return o;
}

std::string webpSharedRef(const std::string& d) {
    if (!isWebpShared(d)) return "";
    const uint8_t* p = (const uint8_t*)d.data();
    size_t n = rd32le(p + 4);
    if (n > d.size() - 12) return "";
    size_t m = rd32le(p + 8 + n);
    if (m > d.size() - 12 - n) return "";
    return d.substr(12 + n, m);
}

std::optional<std::string> webpJoinShared(const std::string& stub, const std::string& other) {
    if (webpSharedRef(stub).empty()) return std::nullopt;
    size_t n = rd32le((const uint8_t*)stub.data() + 4), at = webpPixelStart(other);
    // the own bytes and the other copy are of one kind
    if (!at || n < 4 || std::memcmp(stub.data() + 8, other.data(), 4) != 0) return std::nullopt;
    std::string out = stub.substr(8, n);
    out.append(other, at, std::string::npos);
    if (webpPixelStart(out) != n) return std::nullopt;
    return out;
}

namespace {
#ifdef __EMSCRIPTEN__
// every frame: one of 200k pixels is tens of ms on a slow phone, the yield after a slice comes
// once half a frame went by, 8 ms at most (platform::maybeYield). a slice is not free: the decoder goes back to
// its last check-point when a slice ends (one every 8 rows, vp8l_dec.c SYNC_EVERY_N_ROWS) and decodes from there
// again, so slices shorter than those rows decode most of a wide picture twice and more (rikn DOROZKA's 3200 wide
// background, 9.5 mb: 420 ms in 8 kb slices, 245 ms in 32 kb ones, 215 ms in one go)
constexpr size_t kWebpSliceFrom = 1;  // pixels
constexpr size_t kWebpSlice = 32u << 10;  // bitstream bytes
#else
constexpr size_t kWebpSliceFrom = 1u << 18;  // pixels
constexpr size_t kWebpSlice = 64u << 10;     // bitstream bytes
#endif

// the decoder's 565 (MODE_RGB_565: r >> 3, g >> 2, b >> 3, the bits the rgba path below keeps) stored high byte first
// (libwebp is built without WEBP_ENABLE_SWAP_16BIT_CSP),
// rows [from, to) into the bitmap's order
void fix565(Bitmap& out, size_t from, size_t to) {
    uint8_t* b = (uint8_t*)out.px.data();
    for (size_t i = from; i < to; i++) out.px[i] = (uint16_t)(b[2 * i] << 8 | b[2 * i + 1]);
}

// a frame without alpha straight into the bitmap's pixels: the decoder converts each stripe of rows it finishes,
// no rgba of the whole frame is made. a big one goes in slices with a yield between them, as decodeWebpFrame's
bool decodeWebp565(const uint8_t* data, size_t size, int w, int h, Bitmap& out) {
    size_t n = (size_t)w * (size_t)h;
    out.px.resize(n);
    uint8_t* o = (uint8_t*)out.px.data();
    bool ok;
    if (n < kWebpSliceFrom) {
        WebPDecoderConfig c;
        if (!WebPInitDecoderConfig(&c)) {
            out.px.clear();
            return false;
        }
        c.output.colorspace = MODE_RGB_565;
        c.output.is_external_memory = 1;
        c.output.u.RGBA.rgba = o;
        c.output.u.RGBA.stride = w * 2;
        c.output.u.RGBA.size = n * 2;
        ok = WebPDecode(data, size, &c) == VP8_STATUS_OK;
        WebPFreeDecBuffer(&c.output);
        if (ok) fix565(out, 0, n);
    } else {
        WebPIDecoder* id = WebPINewRGB(MODE_RGB_565, o, n * 2, w * 2);
        if (!id) {
            out.px.clear();
            return false;
        }
        VP8StatusCode st = VP8_STATUS_SUSPENDED;
        int done = 0;
        for (size_t at = 0; at < size && st == VP8_STATUS_SUSPENDED; at += kWebpSlice) {
            st = WebPIUpdate(id, data, std::min(size, at + kWebpSlice));
            int last = 0;
            if (st == VP8_STATUS_SUSPENDED && WebPIDecGetRGB(id, &last, nullptr, nullptr, nullptr) && last > done) {
                last = std::min(last, h);
                fix565(out, (size_t)done * (size_t)w, (size_t)last * (size_t)w);
                done = last;
            }
            platform::maybeYield();
        }
        WebPIDelete(id);
        ok = st == VP8_STATUS_OK;
        if (ok) fix565(out, (size_t)done * (size_t)w, n);
    }
    if (!ok) out.px.clear();
    return ok;
}
}

bool decodeWebpFrame(const uint8_t* data, size_t size, int w, int h, bool alpha, Bitmap& out) {
    out.w = w;
    out.h = h;
    out.px.clear();
    out.alpha.clear();
    int fw = 0, fh = 0;
    if (w <= 0 || h <= 0 || !WebPGetInfo(data, size, &fw, &fh) || fw != w || fh != h) return false;
    size_t n = (size_t)w * (size_t)h;
    if (!alpha) return decodeWebp565(data, size, w, h, out);
    // not kept: a big background would hold its size per decode thread
    std::unique_ptr<uint8_t[]> rgba(new uint8_t[n * 4]);
    if (n < kWebpSliceFrom) {
        if (!WebPDecodeRGBAInto(data, size, rgba.get(), n * 4, w * 4)) return false;
    } else {
        // a big one (a scrolling background: 16M pixels, most of a second in wasm) goes in
        // slices of its bitstream, with a yield between them: the single thread web build
        // shows the last picture again meanwhile instead of stalling the page. the decoder is shown how far it
        // may read in the caller's bytes (WebPIUpdate); WebPIAppend kept its own copy, made anew and copied whole
        // for every slice
        WebPIDecoder* id = WebPINewRGB(MODE_RGBA, rgba.get(), n * 4, w * 4);
        if (!id) return false;
        VP8StatusCode st = VP8_STATUS_SUSPENDED;
        for (size_t at = 0; at < size && st == VP8_STATUS_SUSPENDED; at += kWebpSlice) {
            st = WebPIUpdate(id, data, std::min(size, at + kWebpSlice));
            platform::maybeYield();
        }
        WebPIDelete(id);
        if (st != VP8_STATUS_OK) return false;
    }
    out.px.resize(n);
    const uint8_t* s = rgba.get();
    uint16_t* d = out.px.data();
    for (size_t i = 0; i < n; i++, s += 4)
        d[i] = (uint16_t)(((s[0] >> 3) << 11) | ((s[1] >> 2) << 5) | (s[2] >> 3));
    if (alpha) {
        out.alpha.resize(n);
        s = rgba.get() + 3;
        uint8_t* a = out.alpha.data();
        for (size_t i = 0; i < n; i++, s += 4) a[i] = *s;
    }
    return true;
}

void webpDeltaStart(const Bitmap& base, int dx, int dy, int w, int h, bool alpha, Bitmap& out) {
    out.w = w;
    out.h = h;
    out.px.assign((size_t)w * (size_t)h, 0);
    if (alpha) out.alpha.assign((size_t)w * (size_t)h, 0);
    else out.alpha.clear();
    // the rows and columns of the frame the base covers
    int u0 = std::max(0, -dx), u1 = std::min(w, base.w - dx);
    int v0 = std::max(0, -dy), v1 = std::min(h, base.h - dy);
    if (u0 >= u1 || v0 >= v1) return;
    size_t n = (size_t)(u1 - u0);
    for (int v = v0; v < v1; v++) {
        size_t s = (size_t)(v + dy) * (size_t)base.w + (size_t)(u0 + dx), d = (size_t)v * (size_t)w + (size_t)u0;
        std::memcpy(&out.px[d], &base.px[s], n * 2);
        if (!alpha) continue;
        if (base.hasAlpha()) std::memcpy(&out.alpha[d], &base.alpha[s], n);
        else std::memset(&out.alpha[d], 0xff, n);
    }
}

bool decodeWebpDelta(const PackedPixels& p, const Bitmap& base, Bitmap& out) {
    bool alpha = p.webpFlags & kWebpFrameAlpha;
    if (p.webpMode == kWebpSame) {
        out = base;
        return base.w == p.w && base.h == p.h && base.hasAlpha() == alpha;
    }
    webpDeltaStart(base, p.webpDx, p.webpDy, p.w, p.h, alpha, out);
    Bitmap piece;
    for (auto& q : p.webpPatches) {
        if (q.x < 0 || q.y < 0 || q.w <= 0 || q.h <= 0 || q.x + q.w > p.w || q.y + q.h > p.h ||
            (size_t)q.off + q.len > p.data.size())
            return false;
        if (!decodeWebpFrame(p.data.data() + q.off, q.len, q.w, q.h, alpha, piece)) return false;
        for (int v = 0; v < q.h; v++) {
            size_t s = (size_t)v * (size_t)q.w, d = (size_t)(q.y + v) * (size_t)p.w + (size_t)q.x;
            if (!q.add) {
                std::memcpy(&out.px[d], &piece.px[s], (size_t)q.w * 2);
                if (alpha) std::memcpy(&out.alpha[d], &piece.alpha[s], (size_t)q.w);
                continue;
            }
            uint16_t* o = &out.px[d];
            const uint16_t* e = &piece.px[s];
            for (int u = 0; u < q.w; u++) o[u] = webpAdd565(o[u], e[u]);
            if (alpha)
                for (int u = 0; u < q.w; u++) out.alpha[d + u] = (uint8_t)(out.alpha[d + u] + piece.alpha[s + u]);
        }
    }
    return true;
}

}
