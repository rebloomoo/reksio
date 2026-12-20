#include "tools/assetpack/recode.h"

#include "formats/ann.h"
#include "formats/image.h"
#include "formats/webpframes.h"

#include <algorithm>
#include <climits>
#include <cstring>
#include <functional>
#include <map>
#include <string_view>
#include <vector>

#include <webp/encode.h>
#include <webp/mux.h>

namespace bloomoo::assetpack {

using namespace formats;

namespace {

void put16(std::string& out, uint32_t v) {
    out += (char)(v & 0xff);
    out += (char)((v >> 8) & 0xff);
}

void put32(std::string& out, uint32_t v) {
    for (int i = 0; i < 4; i++) out += (char)((v >> (8 * i)) & 0xff);
}

// one decoded frame as a lossless webp still: exact (the colour under alpha 0 kept), -z effort
bool encodeFrame(const Bitmap& b, int effort, std::string& out) {
    size_t n = (size_t)b.w * (size_t)b.h;
    std::vector<uint8_t> rgba(n * 4);
    for (size_t i = 0; i < n; i++) {
        uint16_t v = b.px[i];
        uint8_t r = v >> 11, g = (v >> 5) & 63, bl = v & 31;
        // zero low bits: a few percent smaller than repeating the top ones
        rgba[4 * i] = (uint8_t)(r << 3);
        rgba[4 * i + 1] = (uint8_t)(g << 2);
        rgba[4 * i + 2] = (uint8_t)(bl << 3);
        rgba[4 * i + 3] = b.hasAlpha() ? b.alpha[i] : 0xff;
    }
    WebPConfig cfg;
    if (!WebPConfigInit(&cfg) || !WebPConfigLosslessPreset(&cfg, effort)) return false;
    cfg.exact = 1;
    WebPPicture pic;
    if (!WebPPictureInit(&pic)) return false;
    pic.use_argb = 1;
    pic.width = b.w;
    pic.height = b.h;
    bool ok = b.hasAlpha() ? WebPPictureImportRGBA(&pic, rgba.data(), b.w * 4)
                           : WebPPictureImportRGBX(&pic, rgba.data(), b.w * 4);
    WebPMemoryWriter wr;
    WebPMemoryWriterInit(&wr);
    pic.writer = WebPMemoryWrite;
    pic.custom_ptr = &wr;
    ok = ok && WebPEncode(&cfg, &pic);
    if (ok) out.assign((const char*)wr.mem, wr.size);
    WebPMemoryWriterClear(&wr);
    WebPPictureFree(&pic);
    return ok;
}

uint8_t frameFlags(const PackedPixels& p, const Bitmap& b) {
    uint8_t f = 0;
    if (b.hasAlpha()) f |= kWebpFrameAlpha;
    if (b.w > 0 && b.h > 0) f |= kWebpFramePixels;
    // decodePixels' strict crash: an rle stage (comp 3 or 4) with no alpha in the file
    if ((p.compression == CompLzoRle || p.compression == CompRle) && p.alpha.empty()) f |= kWebpFrameRleNoAlpha;
    return f;
}

std::optional<std::string> recodeImg(const std::string& orig, int effort) {
    auto f = loadImg(orig);
    if (!f) return std::nullopt;
    std::string out = kWebpImgMagic;
    put32(out, kImgVersion);
    put32(out, (uint32_t)orig.size());
    out.append(orig, 0, 0x28);
    uint8_t flags = frameFlags(f->packed, f->bmp);
    // the decoder takes the size from the header, the bitmap must agree
    if (f->bmp.w != f->packed.w || f->bmp.h != f->packed.h) return std::nullopt;
    out += (char)flags;
    if (flags & kWebpFramePixels) {
        std::string w;
        if (!encodeFrame(f->bmp, effort, w)) return std::nullopt;
        out += w;
    }
    return out;
}

// a demuxed frame's chunks as a webp file again, for the muxer (which takes bare payloads only)
std::string riffWrap(const uint8_t* p, size_t n) {
    std::string out = "RIFF";
    size_t body = 4 + n + (n & 1);
    put32(out, (uint32_t)body);
    out += "WEBP";
    out.append((const char*)p, n);
    if (n & 1) out += '\0';
    return out;
}

// the key frame bitstreams an older packer's copy holds, by frame (empty: none)
std::vector<std::string> olderKeys(const std::string& d, size_t frames) {
    std::vector<std::string> out(frames);
    if (!isWebpAnn(d)) return out;
    if (auto a = loadAnn(d); a && a->images.size() == frames)
        for (size_t i = 0; i < frames; i++) {
            auto& pk = a->images[i].packed;
            if ((pk.webpFlags & kWebpFramePixels) && pk.webpMode == kWebpKey)
                out[i] = riffWrap(pk.data.data(), pk.data.size());
        }
    return out;
}

bool sameBits(const Bitmap& a, const Bitmap& b) {
    return a.w == b.w && a.h == b.h && a.px == b.px && a.alpha == b.alpha;
}

struct Rect {
    int x = 0, y = 0, w = 0, h = 0;
    size_t area() const { return (size_t)w * (size_t)h; }
};

// which pixels of the frame the delta start gets wrong
struct Diff {
    int w = 0, h = 0;
    std::vector<uint8_t> m;
    bool at(int u, int v) const { return m[(size_t)v * (size_t)w + (size_t)u] != 0; }
};

Diff diffOf(const Bitmap& start, const Bitmap& want) {
    Diff d;
    d.w = want.w;
    d.h = want.h;
    size_t n = (size_t)want.w * (size_t)want.h;
    d.m.resize(n);
    bool alpha = want.hasAlpha();
    for (size_t i = 0; i < n; i++) d.m[i] = start.px[i] != want.px[i] || (alpha && start.alpha[i] != want.alpha[i]);
    return d;
}

// the tight box of what differs inside r (w 0 when nothing does)
Rect tight(const Diff& d, Rect r) {
    int x0 = r.x + r.w, x1 = r.x - 1, y0 = r.y + r.h, y1 = r.y - 1;
    for (int v = r.y; v < r.y + r.h; v++)
        for (int u = r.x; u < r.x + r.w; u++)
            if (d.at(u, v)) {
                x0 = std::min(x0, u);
                x1 = std::max(x1, u);
                y0 = std::min(y0, v);
                y1 = std::max(y1, v);
            }
    if (x1 < x0) return {};
    return {x0, y0, x1 - x0 + 1, y1 - y0 + 1};
}

// r cut in two along a row or a column, each half's tight box: the cut that leaves the least
// area. false when no cut leaves less than r
bool bestCut(const Diff& d, Rect r, Rect& a, Rect& b) {
    // per row of r the first and last differing column, per column the first and last row
    std::vector<int> rx0(r.h, INT32_MAX), rx1(r.h, -1), cy0(r.w, INT32_MAX), cy1(r.w, -1);
    for (int v = 0; v < r.h; v++)
        for (int u = 0; u < r.w; u++)
            if (d.at(r.x + u, r.y + v)) {
                rx0[v] = std::min(rx0[v], u);
                rx1[v] = std::max(rx1[v], u);
                cy0[u] = std::min(cy0[u], v);
                cy1[u] = std::max(cy1[u], v);
            }
    size_t best = r.area();
    bool found = false;
    // along rows (lo/hi: the other axis's extent of the lines on each side)
    auto scan = [&](const std::vector<int>& lo, const std::vector<int>& hi, bool rows) {
        int n = (int)lo.size();
        std::vector<Rect> head(n + 1), tail(n + 1);
        int first = -1, last = -1, mn = INT32_MAX, mx = -1;
        for (int t = 0; t < n; t++) {
            if (hi[t] >= 0) {
                if (first < 0) first = t;
                last = t;
                mn = std::min(mn, lo[t]);
                mx = std::max(mx, hi[t]);
            }
            head[t + 1] = first < 0 ? Rect{} : Rect{mn, first, mx - mn + 1, last - first + 1};
        }
        first = -1, last = -1, mn = INT32_MAX, mx = -1;
        for (int t = n - 1; t >= 0; t--) {
            if (hi[t] >= 0) {
                if (last < 0) last = t;
                first = t;
                mn = std::min(mn, lo[t]);
                mx = std::max(mx, hi[t]);
            }
            tail[t] = last < 0 ? Rect{} : Rect{mn, first, mx - mn + 1, last - first + 1};
        }
        for (int t = 1; t < n; t++) {
            if (head[t].w == 0 || tail[t].w == 0) continue;
            size_t s = head[t].area() + tail[t].area();
            if (s >= best) continue;
            best = s;
            found = true;
            // back to frame coordinates: in rows mode x is the column, y the row
            auto place = [&](Rect q) {
                return rows ? Rect{r.x + q.x, r.y + q.y, q.w, q.h} : Rect{r.x + q.y, r.y + q.x, q.h, q.w};
            };
            a = place(head[t]);
            b = place(tail[t]);
        }
    };
    scan(rx0, rx1, true);
    scan(cy0, cy1, false);
    return found;
}

// what differs, in up to kWebpMaxPatches boxes: cut while a cut saves more than `minGain`
// pixels
std::vector<Rect> patchRects(const Diff& d, size_t minGain) {
    struct Box {
        Rect r, a, b;
        size_t gain = 0;
    };
    auto box = [&](Rect r) {
        Box x{r, {}, {}, 0};
        if (bestCut(d, r, x.a, x.b)) x.gain = r.area() - x.a.area() - x.b.area();
        return x;
    };
    std::vector<Box> bs;
    Rect all = tight(d, {0, 0, d.w, d.h});
    if (all.w > 0) bs.push_back(box(all));
    while (!bs.empty() && bs.size() < kWebpMaxPatches) {
        size_t k = 0;
        for (size_t i = 1; i < bs.size(); i++)
            if (bs[i].gain > bs[k].gain) k = i;
        if (bs[k].gain < minGain || bs[k].gain == 0) break;
        Rect b = bs[k].b;
        bs[k] = box(bs[k].a);
        bs.push_back(box(b));
    }
    std::vector<Rect> rs;
    for (auto& x : bs) rs.push_back(x.r);
    return rs;
}

Bitmap crop(const Bitmap& b, Rect r) {
    Bitmap c;
    c.w = r.w;
    c.h = r.h;
    c.px.resize(r.area());
    if (b.hasAlpha()) c.alpha.resize(r.area());
    for (int v = 0; v < r.h; v++) {
        size_t s = (size_t)(r.y + v) * (size_t)b.w + (size_t)r.x, o = (size_t)v * (size_t)r.w;
        std::memcpy(&c.px[o], &b.px[s], (size_t)r.w * 2);
        if (b.hasAlpha()) std::memcpy(&c.alpha[o], &b.alpha[s], (size_t)r.w);
    }
    return c;
}

// bytes a frame costs beyond its bitstreams: its record, and an ANMF chunk and image chunk
// header per bitstream
constexpr size_t kPerStream = 8 + 16 + 8;

// -z 9 takes some fifteen times longer than 8 on patches and makes them 0.2% smaller
constexpr int kPatchEffort = 8;

// earlier frames a delta is tried against (on a sample of the game: 1 saves 12%, 4 20%, 64 24%,
// all of them no more than 64)
constexpr size_t kBases = 64;
// a cut of a patch in two pays when it leaves out this many bytes' worth of pixels
constexpr double kCutBytes = 48;

std::optional<std::string> recodeAnnFrames(const std::string& orig, int effort, const std::string* older) {
    auto a = loadAnn(orig);
    if (!a || a->consumed != orig.size() || a->pixelStart > orig.size()) return std::nullopt;
    size_t n = a->images.size();
    if (n > 0xffff) return std::nullopt;
    std::vector<Bitmap> dec(n);
    std::vector<uint8_t> flags(n);
    for (size_t i = 0; i < n; i++) {
        auto& im = a->images[i];
        dec[i] = decodePixels(im.packed);
        if (dec[i].w != im.w || dec[i].h != im.h) return std::nullopt;
        flags[i] = frameFlags(im.packed, dec[i]);
    }
    std::vector<std::string> keys = older ? olderKeys(*older, n) : std::vector<std::string>(n);

    std::string out = kWebpAnnMagic;
    put32(out, kAnnVersion);
    put32(out, (uint32_t)orig.size());
    put32(out, (uint32_t)a->pixelStart);
    out.append(orig, 0, a->pixelStart);
    put32(out, (uint32_t)n);

    std::vector<std::string> streams;  // in order
    std::vector<int> depth(n, 0);
    std::multimap<size_t, size_t> seen;  // pixel hash -> earlier frame
    auto usable = [&](size_t j) { return (flags[j] & kWebpFramePixels) && !(flags[j] & kWebpFrameRleNoAlpha); };
    int cw = 1, ch = 1;
    for (size_t i = 0; i < n; i++) {
        out += (char)flags[i];
        if (!(flags[i] & kWebpFramePixels)) continue;
        const Bitmap& b = dec[i];
        bool own = !(flags[i] & kWebpFrameRleNoAlpha);  // that one stays a key frame, crash and all
        size_t h = std::hash<std::string_view>()(std::string_view((const char*)b.px.data(), b.px.size() * 2)) ^
                   (std::hash<std::string_view>()(std::string_view((const char*)b.alpha.data(), b.alpha.size())) * 31) ^
                   ((size_t)b.w << 20) ^ (size_t)b.h ^ (b.hasAlpha() ? 0x5bd1e995 : 0);
        // the same pixels as an earlier frame: nothing to store
        if (own) {
            bool same = false;
            for (auto [it, end] = seen.equal_range(h); it != end; ++it)
                if (usable(it->second) && sameBits(dec[it->second], b)) {
                    out += (char)kWebpSame;
                    put16(out, (uint32_t)it->second);
                    depth[i] = depth[it->second];
                    same = true;
                    break;
                }
            if (same) continue;
            seen.insert({h, i});
        }
        // the key frame: the older copy's bitstream when it still gives these pixels
        std::string key;
        if (!keys[i].empty()) {
            Bitmap back;
            if (decodeWebpFrame((const uint8_t*)keys[i].data(), keys[i].size(), b.w, b.h, b.hasAlpha(), back) &&
                sameBits(back, b))
                key = keys[i];
        }
        if (key.empty() && !encodeFrame(b, effort, key)) return std::nullopt;
        size_t keyCost = 1 + kPerStream + key.size();
        // against one of the earlier frames, lined up by their origins or by their corners: the
        // start that leaves the least to patch (by area, at this frame's bytes per pixel; the
        // guess picks as well as encoding the best three would)
        double bpp = (double)key.size() / (double)((size_t)b.w * (size_t)b.h);
        size_t minGain = (size_t)(kCutBytes / std::max(bpp, 0.01));
        struct Try {
            size_t base = 0;
            int dx = 0, dy = 0;
            std::vector<Rect> rects;
            double guess = 0;
            size_t cost = 0;
            std::vector<std::string> bits;
            std::vector<bool> adds;
        } best;
        bool have = false;
        // a patch's x keeps its top bit for `add`
        bool fits = b.w < 0x8000 && b.h < 0x10000;
        for (size_t back = 1, tried = 0; own && fits && back <= i && tried < kBases; back++) {
            size_t j = i - back;
            if (!usable(j) || depth[j] >= kMaxChain) continue;
            tried++;
            auto& p = a->images[i];
            auto& q = a->images[j];
            int ox = p.x - q.x, oy = p.y - q.y;
            for (int k = 0; k < 2; k++) {
                int dx = k ? 0 : ox, dy = k ? 0 : oy;
                if (k && ox == 0 && oy == 0) break;
                if (dx < -32768 || dx > 32767 || dy < -32768 || dy > 32767) continue;
                Bitmap start;
                webpDeltaStart(dec[j], dx, dy, b.w, b.h, b.hasAlpha(), start);
                Try t{j, dx, dy, patchRects(diffOf(start, b), minGain), 8, 0, {}, {}};
                for (auto& r : t.rects) t.guess += 8 + kPerStream + (double)r.area() * bpp;
                if (t.guess < (double)keyCost && (!have || t.guess < best.guess)) best = std::move(t), have = true;
            }
        }
        if (have) {
            best.cost = 1 + 2 + 5;
            Bitmap start;
            webpDeltaStart(dec[best.base], best.dx, best.dy, b.w, b.h, b.hasAlpha(), start);
            for (auto& r : best.rects) {
                // the pixels as they are, or their difference to the start: whichever is smaller
                // (the difference makes a sample of the game 1% smaller)
                std::string s, d;
                Bitmap c = crop(b, r);
                if (!encodeFrame(c, std::min(effort, kPatchEffort), s)) {
                    have = false;
                    break;
                }
                Bitmap under = crop(start, r);
                for (size_t k = 0; k < c.px.size(); k++) c.px[k] = webpSub565(c.px[k], under.px[k]);
                for (size_t k = 0; k < c.alpha.size(); k++) c.alpha[k] = (uint8_t)(c.alpha[k] - under.alpha[k]);
                bool add = encodeFrame(c, std::min(effort, kPatchEffort), d) && d.size() < s.size();
                if (add) s = std::move(d);
                best.cost += 8 + kPerStream + s.size();
                best.bits.push_back(std::move(s));
                best.adds.push_back(add);
            }
        }
        if (have && best.cost < keyCost) {
            auto& bits = best.bits;
            {
                out += (char)kWebpDelta;
                put16(out, (uint32_t)best.base);
                put16(out, (uint32_t)(uint16_t)best.dx);
                put16(out, (uint32_t)(uint16_t)best.dy);
                out += (char)best.rects.size();
                for (size_t k = 0; k < best.rects.size(); k++) {
                    auto& r = best.rects[k];
                    put16(out, (uint32_t)r.x | (best.adds[k] ? 0x8000u : 0));
                    put16(out, (uint32_t)r.y);
                    put16(out, (uint32_t)r.w);
                    put16(out, (uint32_t)r.h);
                    cw = std::max(cw, r.w);
                    ch = std::max(ch, r.h);
                }
                for (auto& s : bits) streams.push_back(std::move(s));
                depth[i] = depth[best.base] + 1;
                continue;
            }
        }
        out += (char)kWebpKey;
        streams.push_back(std::move(key));
        cw = std::max(cw, b.w);
        ch = std::max(ch, b.h);
    }
    if (streams.empty()) return out;
    WebPMux* mux = WebPMuxNew();
    if (!mux) return std::nullopt;
    bool ok = true;
    for (auto& s : streams) {
        WebPMuxFrameInfo fi;
        std::memset(&fi, 0, sizeof fi);
        fi.bitstream.bytes = (const uint8_t*)s.data();
        fi.bitstream.size = s.size();
        fi.duration = 100;
        fi.id = WEBP_CHUNK_ANMF;
        fi.dispose_method = WEBP_MUX_DISPOSE_NONE;
        fi.blend_method = WEBP_MUX_NO_BLEND;
        if (WebPMuxPushFrame(mux, &fi, 1) != WEBP_MUX_OK) {
            ok = false;
            break;
        }
    }
    if (ok) {
        WebPMuxAnimParams ap = {0, 0};
        WebPData wd = {nullptr, 0};
        ok = WebPMuxSetAnimationParams(mux, &ap) == WEBP_MUX_OK && WebPMuxSetCanvasSize(mux, cw, ch) == WEBP_MUX_OK &&
             WebPMuxAssemble(mux, &wd) == WEBP_MUX_OK;
        if (ok) out.append((const char*)wd.bytes, wd.size);
        WebPDataClear(&wd);
    }
    WebPMuxDelete(mux);
    if (!ok) return std::nullopt;
    return out;
}

// the copy, and with `rleNotes` (a game that reads the rle streams of its packed frames, formats/ann.h annRleAlpha)
// the notes of the frames whose stream the coder does not give as it is: then BWA3, the notes right after the meta.
// a copy that needs none stays BWA2, byte for byte the one without
std::optional<std::string> recodeAnn(const std::string& orig, int effort, const std::string* older, bool rleNotes) {
    auto out = recodeAnnFrames(orig, effort, older);
    if (!out || !rleNotes) return out;
    auto a = loadAnn(orig);
    if (!a) return std::nullopt;
    std::string notes;
    uint32_t count = 0;
    for (size_t i = 0; i < a->images.size(); i++) {
        const AnnImage& im = a->images[i];
        if (!annKeepsRle(im)) continue;
        Bitmap b = decodePixels(im.packed);
        uint8_t past = 0;
        AnnImage::RleNote k = annRleNoteFor(im, b, past);
        if (k == AnnImage::RleNote::None) continue;
        put16(notes, (uint32_t)i);
        notes += (char)k;
        if (k == AnnImage::RleNote::Past) notes += (char)past;
        else {
            std::vector<uint8_t> want = annRleAlpha(im, b);
            put32(notes, (uint32_t)want.size());
            notes.append((const char*)want.data(), want.size());
        }
        count++;
    }
    if (!count) return out;
    std::string block;
    put32(block, count);
    block += notes;
    const size_t meta = 16 + (size_t)a->pixelStart;
    std::string v3 = kWebpAnnMagicV3;
    v3.append(*out, 4, meta - 4);
    put32(v3, (uint32_t)block.size());
    v3 += block;
    v3.append(*out, meta, std::string::npos);
    return v3;
}

template <class T>
bool eq(const T& a, const T& b, const char* what, std::string* why) {
    if (a == b) return true;
    if (why) *why = what;
    return false;
}

bool sameBitmap(const Bitmap& a, const Bitmap& b, std::string* why) {
    return eq(a.w, b.w, "bitmap w", why) && eq(a.h, b.h, "bitmap h", why) && eq(a.px, b.px, "pixels", why) &&
           eq(a.alpha, b.alpha, "alpha", why) && eq(a.hasAlpha(), b.hasAlpha(), "has alpha", why);
}

bool samePacked(const PackedPixels& a, const PackedPixels& b, std::string* why) {
    return eq(a.w, b.w, "packed w", why) && eq(a.h, b.h, "packed h", why) && eq(a.bpp, b.bpp, "bpp", why) &&
           eq(a.compression, b.compression, "compression", why);
}

}

Kind imageKind(const std::string& d) {
    if (d.size() >= 0x28 && std::memcmp(d.data(), "PIK", 4) == 0) return Kind::Img;
    if (d.size() >= 0x2c && (std::memcmp(d.data(), "NVI", 3) == 0 || std::memcmp(d.data(), "NV+", 3) == 0 ||
                             std::memcmp(d.data(), "NVP", 3) == 0))
        return Kind::Ann;
    return Kind::None;
}

std::optional<std::string> recode(const std::string& orig, int effort, const std::string* older, bool rleNotes) {
    std::optional<std::string> out;
    switch (imageKind(orig)) {
    case Kind::Img: out = recodeImg(orig, effort); break;
    case Kind::Ann: out = recodeAnn(orig, effort, older, rleNotes); break;
    default: return std::nullopt;
    }
    if (out && !sameDecode(orig, *out, nullptr, rleNotes)) return std::nullopt;
    return out;
}

AnnModes annModes(const std::string& packed) {
    AnnModes m;
    auto a = loadAnn(packed);
    if (!a) return m;
    std::vector<int> depth(a->images.size(), 0);
    for (size_t i = 0; i < a->images.size(); i++) {
        auto& p = a->images[i].packed;
        if (!(p.webpFlags & kWebpFramePixels)) continue;
        if (p.webpMode == kWebpKey) m.key++;
        else if (p.webpMode == kWebpSame) m.same++, depth[i] = depth[(size_t)p.webpBase];
        else m.delta++, m.patches += p.webpPatches.size(), depth[i] = depth[(size_t)p.webpBase] + 1;
        m.chain = std::max(m.chain, depth[i]);
    }
    return m;
}

bool sameDecode(const std::string& x, const std::string& y, std::string* why, bool rleStreams) {
    {
        auto a = loadImg(x), b = loadImg(y);
        if (a || b) {
            if (!a || !b) return eq(1, 0, "only one loads as img", why);
            return eq(a->x, b->x, "x", why) && eq(a->y, b->y, "y", why) && samePacked(a->packed, b->packed, why) &&
                   sameBitmap(a->bmp, b->bmp, why);
        }
    }
    auto a = loadAnn(x), b = loadAnn(y);
    if (!a && !b) return eq(1, 0, "neither loads", why);
    if (!a || !b) return eq(1, 0, "only one loads as ann", why);
    if (!(eq(a->magic, b->magic, "magic", why) && eq(a->bpp, b->bpp, "bpp", why) &&
          eq(a->header, b->header, "header", why) && eq(a->headerFlags, b->headerFlags, "header flags", why) &&
          eq(a->fps, b->fps, "fps", why) && eq(a->opacity, b->opacity, "opacity", why) &&
          eq(a->word248, b->word248, "word248", why) && eq(a->animoFlags(), b->animoFlags(), "animo flags", why) &&
          eq(a->author, b->author, "author", why) && eq(a->description, b->description, "description", why) &&
          eq(a->consumed, b->consumed, "consumed", why) && eq(a->events.size(), b->events.size(), "events", why) &&
          eq(a->images.size(), b->images.size(), "images", why)))
        return false;
    for (size_t e = 0; e < a->events.size(); e++) {
        auto &p = a->events[e], &q = b->events[e];
        if (!(eq(p.name, q.name, "event name", why) && eq(p.raw, q.raw, "event record", why) &&
              eq(p.imageIndex, q.imageIndex, "event images", why) && eq(p.frames.size(), q.frames.size(), "event frames", why)))
            return false;
        for (size_t i = 0; i < p.frames.size(); i++) {
            auto &f = p.frames[i], &g = q.frames[i];
            if (!(eq(f.namePtr, g.namePtr, "frame name ptr", why) && eq(f.extraPtr, g.extraPtr, "frame extra ptr", why) &&
                  eq(f.dx, g.dx, "frame dx", why) && eq(f.dy, g.dy, "frame dy", why) && eq(f.unk0c, g.unk0c, "frame 0c", why) &&
                  eq(f.soundPtr, g.soundPtr, "frame sound ptr", why) && eq(f.unk14, g.unk14, "frame 14", why) &&
                  eq(f.opacity, g.opacity, "frame opacity", why) && eq(f.unk19, g.unk19, "frame 19", why) &&
                  eq(f.unk1a, g.unk1a, "frame 1a", why) && eq(f.name, g.name, "frame name", why) &&
                  eq(f.sound, g.sound, "frame sound", why) && eq(f.extra, g.extra, "frame extra", why)))
                return false;
        }
    }
    auto da = decodeAnnImages(*a), db = decodeAnnImages(*b);
    for (size_t i = 0; i < a->images.size(); i++) {
        auto &p = a->images[i], &q = b->images[i];
        if (!(eq(p.w, q.w, "image w", why) && eq(p.h, q.h, "image h", why) && eq(p.x, q.x, "image x", why) &&
              eq(p.y, q.y, "image y", why) && eq(p.compression, q.compression, "image compression", why) &&
              eq(p.dataSize, q.dataSize, "image data size", why) && eq(p.extraCount, q.extraCount, "image extra count", why) &&
              eq(std::vector<uint32_t>(p.extra, p.extra + 9), std::vector<uint32_t>(q.extra, q.extra + 9), "image extra", why) &&
              eq(p.name, q.name, "image name", why) && samePacked(p.packed, q.packed, why) &&
              sameBitmap(da[i], db[i], why)))
            return false;
        if (rleStreams && !eq(annRleAlpha(p, da[i]), annRleAlpha(q, db[i]), "rle alpha stream", why)) return false;
    }
    return true;
}

}
