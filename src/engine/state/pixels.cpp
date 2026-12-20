#include "engine/state/pixels.h"

#include "engine/runtime.h"

#include <algorithm>
#include <bit>
#include <unordered_map>

namespace bloomoo::engine::state {

namespace {

struct Pool {
    // every content as its bytes (the kind first), and the buffers as indexes into them
    std::vector<std::vector<uint8_t>> contents;
    std::vector<uint32_t> buffers;
    // a save's: a content by its hash, a buffer's id by its address
    std::unordered_map<uint64_t, std::vector<uint32_t>> byHash;
    std::unordered_map<const void*, uint32_t> ids;
    // a load's: the buffers made so far
    std::vector<std::shared_ptr<formats::Bitmap>> made;
};

Pool& pool(Ctx& c) {
    auto& p = c.scratch["pixels"];
    if (!p) p = std::make_shared<Pool>();
    return *std::static_pointer_cast<Pool>(p);
}

uint32_t content(Pool& p, std::vector<uint8_t> bytes) {
    uint64_t h = fnv64(bytes.data(), bytes.size());
    for (uint32_t i : p.byHash[h])
        if (p.contents[i] == bytes) return i;
    p.contents.push_back(std::move(bytes));
    p.byHash[h].push_back((uint32_t)p.contents.size() - 1);
    return (uint32_t)p.contents.size() - 1;
}

void putWords(Writer& w, const std::vector<uint16_t>& v) {
    w.u32((uint32_t)v.size());
    if (std::endian::native == std::endian::little) w.raw(v.data(), v.size() * 2);
    else
        for (uint16_t x : v) w.u16(x);
}

std::vector<uint16_t> getWords(Reader& r) {
    uint32_t n = r.u32();
    if (!r.need((size_t)n * 2)) return {};
    std::vector<uint16_t> v(n);
    if (std::endian::native == std::endian::little) r.raw(v.data(), (size_t)n * 2);
    else
        for (auto& x : v) x = r.u16();
    return v;
}

bool samePixels(const formats::Bitmap& a, const formats::Bitmap& b) { return a.w == b.w && a.h == b.h && a.px == b.px && a.alpha == b.alpha; }

// the change of base that gives now (pixels.h); false when it is no smaller a thing than the pixels: another size,
// or more than half of the pixels changed
bool putChange(Writer& w, const formats::Bitmap& now, const formats::Bitmap& base) {
    if (now.w != base.w || now.h != base.h || now.px.size() != base.px.size() || now.px.size() != (size_t)now.w * (size_t)now.h) return false;
    const bool alphaToo = now.alpha.size() == base.alpha.size() && now.alpha.size() == now.px.size();
    int x0 = now.w, y0 = now.h, x1 = 0, y1 = 0;
    size_t changed = 0;
    for (int y = 0; y < now.h; y++) {
        const size_t row = (size_t)y * now.w;
        for (int x = 0; x < now.w; x++)
            if (now.px[row + x] != base.px[row + x] || (alphaToo && now.alpha[row + x] != base.alpha[row + x])) {
                x0 = std::min(x0, x), x1 = std::max(x1, x + 1), y0 = std::min(y0, y), y1 = std::max(y1, y + 1);
                changed++;
            }
    }
    if (changed * 2 > now.px.size()) return false;
    if (!changed) x0 = y0 = x1 = y1 = 0;
    w.i32(now.w), w.i32(now.h);
    w.i32(x0), w.i32(y0), w.i32(x1), w.i32(y1);
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) w.u16((uint16_t)(now.px[(size_t)y * now.w + x] ^ base.px[(size_t)y * now.w + x]));
    if (alphaToo) {
        w.u8(1);
        for (int y = y0; y < y1; y++)
            for (int x = x0; x < x1; x++) w.u8((uint8_t)(now.alpha[(size_t)y * now.w + x] ^ base.alpha[(size_t)y * now.w + x]));
    } else if (now.alpha == base.alpha) {
        w.u8(0);
    } else {
        w.u8(2);
        w.bytes(now.alpha);
    }
    return true;
}

// b, a copy of the change's picture, into the changed one
bool getChange(Reader& r, formats::Bitmap& b) {
    int w = r.i32(), h = r.i32();
    int x0 = r.i32(), y0 = r.i32(), x1 = r.i32(), y1 = r.i32();
    if (r.bad || w != b.w || h != b.h || b.px.size() != (size_t)w * (size_t)h || x0 < 0 || y0 < 0 || x1 > w || y1 > h || x0 > x1 || y0 > y1) return false;
    if (!r.need((size_t)(x1 - x0) * (size_t)(y1 - y0) * 2)) return false;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) b.px[(size_t)y * w + x] ^= r.u16();
    uint8_t alpha = r.u8();
    if (alpha == 1) {
        if (b.alpha.size() != b.px.size() || !r.need((size_t)(x1 - x0) * (size_t)(y1 - y0))) return false;
        for (int y = y0; y < y1; y++)
            for (int x = x0; x < x1; x++) b.alpha[(size_t)y * w + x] ^= r.u8();
    } else if (alpha == 2) {
        b.alpha = r.bytes();
    } else if (alpha != 0) {
        return false;
    }
    return !r.bad;
}

// a file's picture (kind 2 or 3, its fields next in r) into b
bool filePicture(LoadCtx& c, Reader& r, uint8_t kind, formats::Bitmap& b) {
    FileRef f = FileRef::load(r);
    int prior = kind == 3 ? r.i32() : 0, index = kind == 3 ? r.i32() : 0;
    if (r.bad) return false;
    c.noteFile(f);
    if (kind == 2) {
        auto d = c.rt.resources().img(f.path);
        if (d && d->bmp) return b = *d->bmp, true;
    } else {
        auto d = c.rt.resources().ann(f.path, prior);
        if (d && index >= 0 && index < (int)d->file.images.size()) return b = d->image(index), true;
    }
    c.why.set(Refusal::DataChanged, "the game data changed: " + f.path);
    return false;
}

std::shared_ptr<formats::Bitmap> make(LoadCtx& c, const std::vector<uint8_t>& bytes) {
    Reader r(bytes);
    uint8_t kind = r.u8();
    auto b = std::make_shared<formats::Bitmap>();
    if (kind == 5) {
        r.u32();
        uint8_t of = r.u8();
        if (of != 2 && of != 3) {
            c.why.set(Refusal::Corrupt, "the state is damaged: a changed picture of no file");
            return nullptr;
        }
        if (!filePicture(c, r, of, *b)) return nullptr;
        formats::Bitmap file = *b;
        if (!getChange(r, *b)) {
            // the file is another picture now (changed game data): it as the data has it, the changes passed over
            if (r.bad) {
                c.why.set(Refusal::Corrupt, "the state is damaged: a changed picture cut short");
                return nullptr;
            }
            *b = std::move(file);
            r.at = r.size;
        }
    } else if (kind == 2 || kind == 3) {
        if (!filePicture(c, r, kind, *b)) return nullptr;
    } else if (kind == 6) {
        b->w = r.i32();
        b->h = r.i32();
        uint32_t n = r.u32();
        uint16_t colour = r.u16();
        if (n > (1u << 28)) r.bad = true;
        else b->px.assign(n, colour);
    } else if (kind == 1) {
        b->w = r.i32();
        b->h = r.i32();
        b->px = getWords(r);
        b->alpha = r.bytes();
    } else {
        c.why.set(Refusal::Corrupt, "the state is damaged: a pixel buffer of another kind");
        return nullptr;
    }
    if (!r.done()) {
        c.why.set(Refusal::Corrupt, "the state is cut short: PIXL");
        return nullptr;
    }
    return b;
}

void savePixels(SaveCtx& c, Writer& w) {
    Pool& p = pool(c);
    w.u32((uint32_t)p.contents.size());
    for (auto& b : p.contents) w.raw(b.data(), b.size());
    w.u32((uint32_t)p.buffers.size());
    for (uint32_t i : p.buffers) w.u32(i);
}

// a content's length is its kind's: each is read through to find the next
void loadPixels(LoadCtx& c, Reader& r) {
    Pool& p = pool(c);
    uint32_t n = r.u32();
    for (uint32_t i = 0; i < n && !r.bad; i++) {
        size_t at = r.at;
        switch (r.u8()) {
        case 0:
            r.bytes();
            break;
        case 1:
            r.i32(), r.i32();
            getWords(r);
            r.bytes();
            break;
        case 2:
            FileRef::load(r);
            break;
        case 3:
            FileRef::load(r);
            r.i32(), r.i32();
            break;
        case 4:
        case 5:
            r.bytes();
            break;
        case 6:
            r.i32(), r.i32(), r.u32(), r.u16();
            break;
        default:
            c.why.set(Refusal::Corrupt, "the state is damaged: a pixel buffer of an unknown kind");
            return;
        }
        if (r.bad) return;
        p.contents.emplace_back(r.p + at, r.p + r.at);
    }
    uint32_t m = r.u32();
    for (uint32_t i = 0; i < m && !r.bad; i++) {
        uint32_t k = r.u32();
        if (k >= p.contents.size()) {
            c.why.set(Refusal::Corrupt, "the state is damaged: a pixel buffer with no content");
            return;
        }
        p.buffers.push_back(k);
    }
    p.made.assign(p.buffers.size(), nullptr);
}

}

uint32_t putPixels(SaveCtx& c, const formats::Bitmap* b, const PixelOrigin* from) {
    if (!b) return 0;
    Pool& p = pool(c);
    if (auto it = p.ids.find(b); it != p.ids.end()) return it->second;
    Writer w, change;
    auto file = [&](Writer& to) {
        to.u8(from->kind == 'A' ? 3 : 2);
        refOf(from->path).save(to);
        if (from->kind == 'A') to.i32(from->prior), to.i32(from->index);
    };
    if (from && from->file && samePixels(*b, *from->file)) {
        file(w);
    } else if (from && from->file && (file(change), putChange(change, *b, *from->file))) {
        w.u8(5);
        w.bytes(change.b);
    } else if (b->alpha.empty() && !b->px.empty() && std::all_of(b->px.begin(), b->px.end(), [&](uint16_t v) { return v == b->px[0]; })) {
        // (the buffer a CGraphicsObject is made with and nothing drew into: a PATTERN's, a cleared CANVAS's; a
        // scene's blank background)
        w.u8(6);
        w.i32(b->w), w.i32(b->h);
        w.u32((uint32_t)b->px.size());
        w.u16(b->px[0]);
    } else {
        w.u8(1);
        w.i32(b->w), w.i32(b->h);
        putWords(w, b->px);
        w.bytes(b->alpha);
    }
    p.buffers.push_back(content(p, std::move(w.b)));
    return p.ids[b] = (uint32_t)p.buffers.size();
}

std::shared_ptr<formats::Bitmap> getPixels(LoadCtx& c, uint32_t id) {
    if (!id) return nullptr;
    Pool& p = pool(c);
    if (id > p.buffers.size()) {
        c.why.set(Refusal::Corrupt, "the state is damaged: a pixel buffer that is not in it");
        return nullptr;
    }
    if (!p.made[id - 1]) p.made[id - 1] = make(c, p.contents[p.buffers[id - 1]]);
    return p.made[id - 1];
}

uint32_t putChanged(SaveCtx& c, const formats::Bitmap& now, const formats::Bitmap& base) {
    Pool& p = pool(c);
    Writer w, change;
    if (putChange(change, now, base)) {
        w.u8(4);
        w.bytes(change.b);
    } else {
        w.u8(1);
        w.i32(now.w), w.i32(now.h);
        putWords(w, now.px);
        w.bytes(now.alpha);
    }
    p.buffers.push_back(content(p, std::move(w.b)));
    return (uint32_t)p.buffers.size();
}

std::shared_ptr<formats::Bitmap> getChanged(LoadCtx& c, uint32_t id, const formats::Bitmap& base) {
    Pool& p = pool(c);
    if (!id || id > p.buffers.size()) {
        c.why.set(Refusal::Corrupt, "the state is damaged: a pixel buffer that is not in it");
        return nullptr;
    }
    const auto& bytes = p.contents[p.buffers[id - 1]];
    if (bytes.empty() || bytes[0] != 4) return getPixels(c, id);
    Reader r(bytes);
    r.u8(), r.u32();
    auto b = std::make_shared<formats::Bitmap>(base);
    if (!getChange(r, *b) || !r.done()) {
        if (r.bad) {
            c.why.set(Refusal::Corrupt, "the state is damaged: a changed picture cut short");
            return nullptr;
        }
        // the base is another picture now (changed game data): it as it is, the changes passed over
        return std::make_shared<formats::Bitmap>(base);
    }
    return b;
}

uint32_t putBytes(SaveCtx& c, const void* data, size_t n) {
    Pool& p = pool(c);
    Writer w;
    w.u8(0);
    w.u32((uint32_t)n);
    w.raw(data, n);
    p.buffers.push_back(content(p, std::move(w.b)));
    return (uint32_t)p.buffers.size();
}

std::vector<uint8_t> getBytes(LoadCtx& c, uint32_t id) {
    Pool& p = pool(c);
    if (!id || id > p.buffers.size()) {
        c.why.set(Refusal::Corrupt, "the state is damaged: a byte buffer that is not in it");
        return {};
    }
    Reader r(p.contents[p.buffers[id - 1]]);
    if (r.u8() != 0) {
        c.why.set(Refusal::Corrupt, "the state is damaged: a byte buffer of another kind");
        return {};
    }
    return r.bytes();
}

void later(LoadCtx& c, std::function<void()> fn) {
    // (a part read after LINK, the unit's file animations: every object is there, done at once)
    if (c.scratch.count("links.ran")) fn();
    else c.links.push_back([fn = std::move(fn)](LoadCtx&) { fn(); });
}

void linksRan(LoadCtx& c) { c.scratch["links.ran"] = std::make_shared<int>(1); }

void registerPixelState(Registry& reg) {
    SectionIo s;
    s.tag = tagOf("PIXL");
    s.version = 1;
    s.saveLast = savePixels;
    s.load = loadPixels;
    reg.section(std::move(s));
}

}
