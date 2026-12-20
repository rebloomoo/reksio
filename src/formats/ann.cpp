#include "formats/ann.h"

#include "engine/game.h"
#include "formats/compression.h"
#include "formats/reader.h"
#include "formats/webpframes.h"
#include "objects/behaviour.h"
#include "platform/vfs.h"

#include <webp/demux.h>

#include <cstring>
#include "formats/ann_riwc.h"

namespace bloomoo::formats {

static uint32_t rd32(const std::vector<uint8_t>& v, size_t o) {
    if (o + 4 > v.size()) return 0;
    return v[o] | (v[o + 1] << 8) | (v[o + 2] << 16) | ((uint32_t)v[o + 3] << 24);
}

static uint16_t rd16(const std::vector<uint8_t>& v, size_t o) {
    if (o + 2 > v.size()) return 0;
    return (uint16_t)(v[o] | (v[o + 1] << 8));
}

uint16_t AnnEvent::loopStart() const { return rd16(raw, 0x26); }
uint16_t AnnEvent::loopEnd() const { return rd16(raw, 0x28); }
uint16_t AnnEvent::loopCount() const { return rd16(raw, 0x2a); }
uint32_t AnnEvent::flags() const { return rd32(raw, 0x32); }
uint8_t AnnEvent::opacity() const { return raw.size() > 0x36 ? raw[0x36] : 0xff; }

// CAnimo::Load3 0x1000447b, after the frame loads
uint32_t AnnFile::animoFlags() const {
    uint32_t f = headerFlags & 0xffff00;
    if (header.size() >= 4 && (std::memcmp(header.data(), "NV+", 4) == 0 || std::memcmp(header.data(), "NVP", 4) == 0))
        f |= 0x200000;
    return f;
}

// CFrame::LoadHeaderNew 0x10003b7f (NV+, 0x20 bytes) / LoadHeaderNew2 0x100052b8 (0x34 bytes):
// w h x y comp (int16), size (u32), extra count (int16), extra dwords from +0x10.
// a count past the buffer (4 / 9) copies stack garbage over the frame's own fields in the dll
// (LoadHeaderNew N 0x100a7800 lst: the loop reads [esp + 0x14 + 4k] for k < +0x90 from a 0x20
// byte buffer), it is cut to the buffer here and is a strictCrash under BLOOMOO_STRICT=1. every
// shipped .ann of both games is NVP with a count of 4 (LoadHeaderNew2 only)
static AnnImage frameHeader(Reader& r, bool nvPlus) {
    AnnImage im;
    auto h = r.bytes(nvPlus ? 0x20 : 0x34);
    im.w = (int16_t)(h[0] | (h[1] << 8));
    im.h = (int16_t)(h[2] | (h[3] << 8));
    im.x = (int16_t)(h[4] | (h[5] << 8));
    im.y = (int16_t)(h[6] | (h[7] << 8));
    im.compression = (int16_t)(h[8] | (h[9] << 8));
    im.dataSize = rd32(h, 0x0a);
    im.extraCount = (int16_t)(h[0x0e] | (h[0x0f] << 8));
    int fit = nvPlus ? 4 : 9;
    if (im.extraCount > fit && objects::strictMode())
        objects::strictCrash(nvPlus ? "CFrame::LoadHeaderNew 0x100a7800 (extra count past the header)"
                                    : "CFrame::LoadHeaderNew2 0x100a7710 (extra count past the header)");
    for (int k = 0; k < im.extraCount && k < fit; k++) im.extra[k] = rd32(h, 0x10 + 4 * k);
    if (!nvPlus) im.name = cstr(std::string(h.begin() + 0x20, h.end()));
    return im;
}

static std::optional<AnnFile> parsePak(const std::string& data, int priorCompression);
static std::optional<AnnFile> parseOld(const std::string& data, int priorCompression);

// a u32 length and a text of it as Load3 reads them. in memory the old reader's bytes; on the game's CFile (risp,
// Load3 0x10009650): new(len + 1), Read(buf, len) with no count test, buf[len] = 0. -1 is a block of 0 bytes and a
// read of the rest of the file past it; below that the new asks for 2 GB or more
static std::string annText(Reader& r, const char* fn) {
    const uint32_t n = r.u32();
    if (!r.onFile()) return cstr(r.str(n));
    const int32_t c = (int32_t)n;
    if (c < -1) {
        if (objects::strictMode()) objects::strictCrash(fn);
        return std::string();
    }
    const size_t rest = r.size() - std::min(r.pos(), r.size());
    auto v = r.read(c, std::min<size_t>((size_t)(uint32_t)(n + 1), rest + 1), fn);
    return cstr(std::string(v.begin(), v.end()));
}

// a frame's name or sound: Read(&len, 4), new(len), Read(buf, len) (no room for a nul). on the game's CFile a
// negative length is a new of 2 GB or more
static std::string annName(Reader& r, const char* fn) {
    const uint32_t n = r.u32();
    if (!r.onFile()) return cstr(r.str(n));
    const int32_t c = (int32_t)n;
    if (c < 0) {
        if (objects::strictMode()) objects::strictCrash(fn);
        return std::string();
    }
    const size_t rest = r.size() - std::min(r.pos(), r.size());
    auto v = r.read(c, std::min<size_t>((size_t)c, rest), fn);
    return cstr(std::string(v.begin(), v.end()));
}

// CAnimo::Load(CFile*) N 0x100abe30 / W 0x100ac600 (W: the vtable slots 4 further) reads 0xc
// bytes, zeroes the 4th and compares 4 bytes: NVI, NV+ and NVP go to Load3 0x1000447b, PAK to
// LoadNew (vt 0x124, parsePak), anything else is the old layout (parseOld). every shipped .ann
// of both games is NVP. frames: CFrame::LoadNew 0x10005916. without `payloads` it stops after
// the frame headers (assetpack's webp copy keeps the file up to there)
static std::optional<AnnFile> parseAnn(const std::string& data, bool payloads, int priorCompression = 0) {
    if (data.size() >= 3 && std::memcmp(data.data(), "PAK", 3) == 0) return parsePak(data, priorCompression);
    bool nv = data.size() >= 3 && (std::memcmp(data.data(), "NVI", 3) == 0 || std::memcmp(data.data(), "NV+", 3) == 0 ||
                                   std::memcmp(data.data(), "NVP", 3) == 0);
    if (!nv) return parseOld(data, priorCompression);
    if (data.size() < 0x2c) return std::nullopt;
    OpenReader open(data);
    Reader& r = open.r();
    AnnFile a;
    auto hdr = r.bytes(0x2c);
    a.header = hdr;
    a.magic = std::string(hdr.begin(), hdr.begin() + 3);
    // author / description: u32 len, len bytes into new[len+1] with a nul at len
    a.author = annText(r, "CAnimo::Load3 0x10009650 (author)");
    a.description = annText(r, "CAnimo::Load3 0x10009650 (description)");
    a.hasText = true;
    int nimg = (int16_t)(hdr[4] | (hdr[5] << 8));  // +0x210
    a.bpp = (int16_t)(hdr[6] | (hdr[7] << 8));     // +0x48
    int nev = (int16_t)(hdr[8] | (hdr[9] << 8));   // +0x21c
    a.fps = rd32(hdr, 0x17);                        // +0x244
    a.headerFlags = rd32(hdr, 0x1b);                // & 0xff -> +0x4c, & 0xffff00 -> +0x224
    a.opacity = hdr[0x1f];                          // +0xf8
    a.word248 = rd16(hdr, 0x20);                    // +0x248
    for (int e = 0; e < nev && r.ok(); e++) {
        AnnEvent ev;
        ev.raw = r.bytes(0x43);
        ev.name = cstr(std::string(ev.raw.begin(), ev.raw.begin() + 0x20));
        uint16_t cnt = (uint16_t)(ev.raw[0x20] | (ev.raw[0x21] << 8));
        if (cnt != 0) {
            for (int i = 0; i < cnt; i++) ev.imageIndex.push_back(r.u16());
            for (int i = 0; i < cnt; i++) {
                AnnFrameRef f;
                auto fr = r.bytes(0x1e);
                f.namePtr = rd32(fr, 0);
                f.extraPtr = rd32(fr, 4);
                f.dx = (int16_t)(fr[8] | (fr[9] << 8));
                f.dy = (int16_t)(fr[10] | (fr[11] << 8));
                f.unk0c = rd32(fr, 0x0c);
                f.soundPtr = rd32(fr, 0x10);
                f.unk14 = rd32(fr, 0x14);
                f.opacity = fr[0x18];
                f.unk19 = fr[0x19];
                f.unk1a = rd32(fr, 0x1a);
                // name: new[len+1] without a nul, the dll string runs to the first nul
                if (f.namePtr) f.name = annName(r, "CAnimo::Load3 0x10009650 (frame name)");
                // extra: 4 bytes into a stack temp, then 12 into new(0xc) (N 0x100aa1e1..0x100aa229);
                // rikwa's and riwc's own: annLoadExtra (ann_rikwa.cpp, here)
                if (f.extraPtr) f.extra = engine::game().annLoadExtra ? engine::game().annLoadExtra(r) : r.bytes(16);
                // sound: new[len], no room for a nul either
                if (f.soundPtr) f.sound = annName(r, "CAnimo::Load3 0x10009650 (frame sound)");
                ev.frames.push_back(std::move(f));
            }
        }
        a.events.push_back(std::move(ev));
    }
    // headers of all frames first, then all pixel data. the frame type follows magic[2]
    bool nvPlus = hdr[2] == '+';
    for (int i = 0; i < nimg && r.ok(); i++) a.images.push_back(frameHeader(r, nvPlus));
    a.pixelStart = r.pos();
    for (auto& im : a.images) {
        im.packed.w = im.w;
        im.packed.h = im.h;
        im.packed.bpp = a.bpp;  // the frame's +0x48 is set from the animo before the header
        im.packed.compression = im.compression;
        if (!payloads) continue;
        im.packed.data = r.bytes(im.dataSize);
        // +0xa0 is extra[3], read when > 0 as an int
        int32_t alphaSize = im.extraCount >= 4 ? (int32_t)im.extra[3] : 0;
        if (0 < alphaSize) im.packed.alpha = r.bytes((size_t)alphaSize);
    }
    a.consumed = r.pos();
    if (!r.ok()) return std::nullopt;
    return a;
}

// CGraphicsObject::GetRealBpp N 0x100ba9b0 / W 0x100baa70
int realBpp(int f) {
    switch (f) {
    case 1: return 8;
    case 2: return 15;
    case 4: return 16;
    case 8: return 24;
    case 0x100: return 2;
    case 0x200: return 4;
    }
    return 0;
}

// CGraphicsObject::GetFlagBpp N 0x100baa30 / W 0x100baaf0
int flagBpp(int b) {
    switch (b) {
    case 2: return 0x100;
    case 4: return 0x200;
    case 8: return 1;
    case 15: return 2;
    case 16: return 4;
    case 24: return 8;
    }
    return 0;
}

// a c string in memory of which only some bytes were written (-1: what the stack or new[] left
// there). running into such a byte, or off the end, reads memory no file sets: a strictCrash,
// cut there with the guard
static std::string knownCstr(const std::vector<int>& m, size_t from, const char* where) {
    std::string out;
    for (size_t i = from; i < m.size(); i++) {
        if (m[i] == 0) return out;
        if (m[i] < 0) break;
        out += (char)m[i];
    }
    if (objects::strictMode()) objects::strictCrash(where);
    return out;
}

// the three events the old layouts make (CAnimo::Load(CFile*) N 0x100abe30 after the frames,
// LoadNew N 0x100ac4f0 for a PAK with no events): new(0x43), "standard" (9 bytes, the rest of
// the name and +0x2c what new left, 0 here), +0x20 the image count as a u16, +0x22 its index
// array (0..n-1, the third event n-1..0), +0x2e 0xf, +0x36 0xff, the others 0
static AnnEvent standardEvent(int e, uint16_t n) {
    AnnEvent ev;
    ev.raw.assign(0x43, 0);
    std::memcpy(ev.raw.data(), "standard", 9);
    ev.raw[0x20] = (uint8_t)n;
    ev.raw[0x21] = (uint8_t)(n >> 8);
    ev.raw[0x2e] = 0xf;
    ev.raw[0x36] = 0xff;
    ev.name = "standard";
    for (int i = 0; i < n; i++) ev.imageIndex.push_back(e == 2 ? (uint16_t)(n - i - 1) : (uint16_t)i);
    return ev;
}

// a new[] of n * 4 bytes for a negative n: the MUL overflows, the size is 0xffffffff and
// operator new[] throws (no handler on the path)
static bool negativeCount(int n, const char* where) {
    if (n >= 0) return false;
    if (objects::strictMode()) objects::strictCrash(where);
    return true;
}

// CAnimo::ReadChunk N 0x100ab9c0 / W 0x100ac190 (vt 0x120, W 0x124) chunk 0, "EXT": a u32 read
// and dropped (the next read goes to the same int), u32 len, len bytes into a 0x100 byte stack
// buffer (no nul written) and CXString::operator=(char*) into +0x1f0; the same for +0x200 into the
// same buffer, so a shorter second text keeps the first one's tail. a length of 0 or below
// leaves the text as it was; past 0x100 bytes the read runs over the security cookie
static bool readExt(Reader& r, AnnFile& a) {
    std::vector<int> buf(0x100, -1);
    auto text = [&](std::string& to, const char* where) {
        int32_t len = r.i32();
        if (!r.ok()) return false;
        if (len <= 0) return true;
        if ((size_t)len > r.size() - r.pos()) return false;
        if (len > 0x100 && objects::strictMode())
            objects::strictCrash("CAnimo::ReadChunk 0x100ab9c0 (EXT text past the 0x100 byte stack buffer)");
        auto b = r.bytes((size_t)len);
        for (size_t i = 0; i < b.size() && i < buf.size(); i++) buf[i] = b[i];
        to = knownCstr(buf, 0, where);
        return true;
    };
    r.u32();
    a.hasText = true;
    if (!text(a.author, "CAnimo::ReadChunk 0x100ab9c0 (EXT author runs into the stack)")) return false;
    return text(a.description, "CAnimo::ReadChunk 0x100ab9c0 (EXT description runs into the stack)");
}

// CAnimo::Load(CFile*) N 0x100abe30 / W 0x100ac600, a magic that is none of NVI / NV+ / NVP /
// PAK: the old layout. type 0, PIK 1, PI2 2 (+0xc4 1), PI3 3 (+0xc4 2); +0xc4 is otherwise the
// one before. no seek back: three 3 byte tags in turn (a nul after them), "EXT" ReadChunk(0),
// "SEQ" ReadChunk(1), "POS" ReadChunk(2), each one that does not match seeks back 3. +0x210 the
// header's i16 at 4, +0x48 GetRealBpp(i16 at 6); a new CFrame per image with the animo's +0xc4,
// CFrame::LoadHeader(file, type); then each frame's +0xc4 again and vt 0xb8 CFrame::Load;
// CAnimo::Convert(the window's depth) N 0x100a8de0 (+0xc4 set: the frames are left as loaded);
// then +0x21c = 3 and three "standard" events. the SEQ event leaks, +0x1e0 stays as POS made it
static std::optional<AnnFile> parseOld(const std::string& data, int prior) {
    OpenReader open(data);
    Reader& r = open.r();
    AnnFile a;
    a.layout = AnnLayout::Old;
    auto hdr = r.bytes(0xc);
    if (!r.ok()) return std::nullopt;
    hdr[3] = 0;
    a.header = hdr;
    a.magic = cstr(std::string(hdr.begin(), hdr.begin() + 3));
    int type = 0, c4 = prior;
    a.usesPriorCompression = true;
    if (std::memcmp(hdr.data(), "PIK", 4) == 0) {
        type = 1;
    } else if (std::memcmp(hdr.data(), "PI2", 4) == 0) {
        type = 2;
        c4 = 1;
        a.usesPriorCompression = false;
    } else if (!engine::game().annNoPi3 && std::memcmp(hdr.data(), "PI3", 4) == 0) {
        // risp's 0x100052b0 has no PI3 test (annNoPi3): such a file is type 0 with +0xd4 as it was
        type = 3;
        c4 = 2;
        a.usesPriorCompression = false;
    }
    a.animoCompression = c4;
    // +0x21c as Flush left it (0), the SEQ event's count, POS's table
    int nev = 0;
    uint16_t seqCount = 0;
    int posBlock = -1;  // -1: +0x1e0 null (Flush), else the entries its new[] holds
    std::vector<AnnFrameRef> posRefs;
    // the tag buffer on the stack: a read at the end of the file leaves it as it was (unwritten
    // the first time: comparing it reads the stack) and moves by what it read; the seek back of
    // 3 from before the start fails and leaves the place
    static const char* tags[3] = {"EXT", "SEQ", "POS"};
    int tb[3] = {-1, -1, -1};
    for (int k = 0; k < 3; k++) {
        size_t at = r.pos();
        size_t got = at < data.size() ? std::min<size_t>(3, data.size() - at) : 0;
        for (size_t i = 0; i < got; i++) tb[i] = (uint8_t)data[at + i];
        r.seek(at + got);
        bool known = tb[0] >= 0 && tb[1] >= 0 && tb[2] >= 0;
        if (!known && objects::strictMode())
            objects::strictCrash("CAnimo::Load(CFile*) 0x100abe30 (a chunk tag read at the end: the stack compared)");
        if (!known || tb[0] != (uint8_t)tags[k][0] || tb[1] != (uint8_t)tags[k][1] || tb[2] != (uint8_t)tags[k][2]) {
            if (r.pos() >= 3) r.seek(r.pos() - 3);
            continue;
        }
        if (k == 0) {
            if (!readExt(r, a)) return std::nullopt;
        } else if (k == 1) {
            // chunk 1: +0x21c 1, one event (name "", +0x2e 0xf, the rest 0, opacity 0), 4 bytes
            // read over +0x20 (the u16 count and two bytes of +0x22), +0x22 = new[count * 2] and
            // count * 4 bytes read into it: past the block for any count
            nev = 1;
            auto c = r.bytes(4);
            if (!r.ok()) return std::nullopt;
            seqCount = (uint16_t)(c[0] | (c[1] << 8));
            if (seqCount != 0 && objects::strictMode())
                objects::strictCrash("CAnimo::ReadChunk 0x100ab9c0 (SEQ: count * 4 bytes into a count * 2 block)");
            if ((size_t)seqCount * 4 > r.size() - r.pos()) return std::nullopt;
            r.skip((size_t)seqCount * 4);
        } else {
            // chunk 2: +0x1e0 = new[+0x21c * 4]; per event new[count * 4] stored at +0x1e0[0]
            // (every event's, the earlier ones leak), per frame a ref (0x1e bytes, the ctor's
            // fields, +0xc then 0) from a 0x21 byte record: dx i16 at 0, dy i16 at 4, opacity at 8
            posBlock = nev;
            for (int e = 0; e < nev; e++) {
                uint16_t cnt = e == 0 ? seqCount : 0;
                posRefs.clear();
                if ((size_t)cnt * 0x21 > r.size() - r.pos()) return std::nullopt;
                for (int i = 0; i < cnt; i++) {
                    auto b = r.bytes(0x21);
                    AnnFrameRef f;
                    f.dx = (int16_t)(b[0] | (b[1] << 8));
                    f.dy = (int16_t)(b[4] | (b[5] << 8));
                    f.opacity = b[8];
                    posRefs.push_back(f);
                }
            }
        }
    }
    int nimg = (int16_t)(hdr[4] | (hdr[5] << 8));
    a.bpp = realBpp((int16_t)(hdr[6] | (hdr[7] << 8)));
    if (negativeCount(nimg, "CAnimo::Load(CFile*) 0x100abe30 (a negative image count: new[] throws)")) return std::nullopt;
    // CFrame(CWindow*) N 0x100a7250 and CFrame::LoadHeader(CFile*, type) N 0x100a7580 / W 0x100a7d40
    // (+0x158 = type): 1, a 0x14 byte header: u32 size (+0x94, +0xb8), u32 alpha size (+0xa0),
    // i16 w, x, h, y, ?, bpp flag; 2, a 0x20 byte one: i16 w, x, h, y, ?, bpp flag, i32 count
    // (+0x90) and count dwords from 0x10 into +0x94.. (past 4 they come from the stack and run
    // over the frame's own fields), +0xc4 2: +0xb8 = +0x94; 0 and 3 read nothing
    std::vector<uint32_t> sizeB8(nimg, 0), size94(nimg, 0);
    std::vector<int32_t> alpha(nimg, 0);
    for (int i = 0; i < nimg; i++) {
        AnnImage im;
        im.compression = c4;
        if (type == 1) {
            auto h = r.bytes(0x14);
            if (!r.ok()) return std::nullopt;
            size94[i] = sizeB8[i] = rd32(h, 0);
            alpha[i] = (int32_t)rd32(h, 4);
            im.w = (int16_t)rd16(h, 8);
            im.x = (int16_t)rd16(h, 0xa);
            im.h = (int16_t)rd16(h, 0xc);
            im.y = (int16_t)rd16(h, 0xe);
            im.packed.bpp = realBpp((int16_t)rd16(h, 0x12));
        } else if (type == 2) {
            auto h = r.bytes(0x20);
            if (!r.ok()) return std::nullopt;
            im.w = (int16_t)rd16(h, 0);
            im.x = (int16_t)rd16(h, 2);
            im.h = (int16_t)rd16(h, 4);
            im.y = (int16_t)rd16(h, 6);
            im.packed.bpp = realBpp((int16_t)rd16(h, 0xa));
            int32_t cnt = (int32_t)rd32(h, 0xc);
            im.extraCount = (int16_t)cnt;
            if (cnt > 4 && objects::strictMode())
                objects::strictCrash("CFrame::LoadHeader 0x100a7580 (extra count past the header)");
            for (int k = 0; k < cnt && k < 4; k++) im.extra[k] = rd32(h, 0x10 + 4 * k);
            size94[i] = im.extra[0];
            alpha[i] = (int32_t)im.extra[3];
            if (c4 == 2) sizeB8[i] = size94[i];
        }
        im.dataSize = sizeB8[i];
        a.images.push_back(std::move(im));
    }
    a.pixelStart = r.pos();
    // CFrame::Load(CFile*) N 0x100a73b0 / W 0x100a7b70 (vt 0xb8), the frame's +0xc4 the animo's
    // first: 1, +0x44 renewed new[+0x94]; 2, +0xc4 = 1, the same; 3, +0xc4 = 2, new[+0xb8] (the old
    // +0x44 not freed); the data read, then an alpha size +0xa0 above 0 reads the plane; 0 and
    // any other read nothing
    for (int i = 0; i < nimg; i++) {
        auto& im = a.images[i];
        im.compression = c4;
        if (type < 1 || type > 3) continue;
        if (type == 2) im.compression = 1;
        if (type == 3) im.compression = 2;
        uint32_t n = type == 3 ? sizeB8[i] : size94[i];
        if (n > r.size() - r.pos()) return std::nullopt;
        im.packed.data = r.bytes(n);
        if (alpha[i] > 0) {
            if ((size_t)alpha[i] > r.size() - r.pos()) return std::nullopt;
            im.packed.alpha = r.bytes((size_t)alpha[i]);
        }
    }
    for (auto& im : a.images) {
        im.packed.w = im.w;
        im.packed.h = im.h;
        im.packed.compression = im.compression;
        im.packed.convertFirst = true;
        im.packed.convert = c4 == 0;
    }
    uint16_t n = (uint16_t)nimg;
    for (int e = 0; e < 3; e++) {
        AnnEvent ev = standardEvent(e, n);
        // +0x1e0 is POS's: null without it (no refs), else posBlock entries, of which [0] holds
        // the last array POS made (seqCount refs)
        if (posBlock >= 0) {
            if (e < posBlock) {
                ev.frames = posRefs;
                if (ev.frames.size() > n) ev.frames.resize(n);
                ev.refsShort = true;
            } else {
                ev.refsPastBlock = true;
            }
        }
        a.events.push_back(std::move(ev));
    }
    a.consumed = r.pos();
    return a;
}

// CAnimo::LoadNew(CFile*) N 0x100ac4f0 / W 0x100accc0 (vt 0x124, W 0x128; Load seeked back to 0):
// a 0x197 byte header: the author from 6 (+0x1f0) and the description from 0x86 (+0x200), as c
// strings (CXString::operator=(char*)); i16 bpp at 0x186 (0 is 15) into +0x48, i16 events at
// 0x188 (+0x21c), i16 images at 4 (+0x210). events above 0: per event a 0x28 byte record, its
// name strcpy'd into a new(0x43) (from the stack, the 0x28 bytes run on into the header buffer),
// +0x20 the u16 at 0x20, +0x26 and +0x28 the u16 at 0x22, +0x2a the u16 at 0x26, +0x2e 0xf, +0x36
// 0xff, the rest of 0x32..0x42 0; +0x22 new[count * 2] with count * 2 bytes read; +0x1e0[e] null
// for no frames, else new[count * 4] of refs, each read from 10 bytes (dx i16 at 0, dy at 2).
// no events: +0x21c 3, the "standard" events, +0x1e0 a new[0xc] nothing writes. then a CFrame
// per image with the animo's +0x48, LoadHeaderNew (the NV+ header), LoadNew per frame, and
// CAnimo::Convert. +0xc4 is left as it was
static std::optional<AnnFile> parsePak(const std::string& data, int prior) {
    OpenReader open(data);
    Reader& r = open.r();
    AnnFile a;
    a.layout = AnnLayout::Pak;
    a.usesPriorCompression = true;
    a.animoCompression = prior;
    auto hdr = r.bytes(0x197);
    if (!r.ok()) return std::nullopt;
    a.header = hdr;
    a.magic = "PAK";
    std::vector<int> hm(hdr.begin(), hdr.end());
    a.author = knownCstr(hm, 6, "CAnimo::LoadNew 0x100ac4f0 (author runs off the header)");
    a.description = knownCstr(hm, 0x86, "CAnimo::LoadNew 0x100ac4f0 (description runs off the header)");
    a.hasText = true;
    int16_t bpp = (int16_t)rd16(hdr, 0x186);
    a.bpp = bpp == 0 ? 15 : bpp;
    int nev = (int16_t)rd16(hdr, 0x188);
    int nimg = (int16_t)rd16(hdr, 4);
    if (negativeCount(nev, "CAnimo::LoadNew 0x100ac4f0 (a negative event count: new[] throws)")) return std::nullopt;
    if (nev > 0) {
        for (int e = 0; e < nev; e++) {
            auto rec = r.bytes(0x28);
            if (!r.ok()) return std::nullopt;
            // the strcpy source: the 0x28 bytes, then the header buffer above them
            std::vector<int> src(rec.begin(), rec.end());
            src.insert(src.end(), hdr.begin(), hdr.end());
            std::vector<int> mem(0x43, -1);
            size_t len = 0;
            while (len < src.size() && src[len] != 0) len++;
            if (len >= src.size() && objects::strictMode())
                objects::strictCrash("CAnimo::LoadNew 0x100ac4f0 (event name runs off the stack buffers)");
            if (len + 1 > 0x43 && objects::strictMode())
                objects::strictCrash("CAnimo::LoadNew 0x100ac4f0 (event name past the 0x43 byte record)");
            for (size_t i = 0; i <= len && i < 0x43; i++) mem[i] = i < len ? src[i] : 0;
            auto put16 = [&](size_t o, uint16_t v) {
                mem[o] = v & 0xff;
                mem[o + 1] = v >> 8;
            };
            uint16_t cnt = rd16(rec, 0x20);
            put16(0x20, cnt);
            put16(0x26, rd16(rec, 0x22));
            put16(0x28, rd16(rec, 0x22));
            put16(0x2a, rd16(rec, 0x26));
            for (size_t o = 0x2e; o < 0x43; o++) mem[o] = 0;
            mem[0x2e] = 0xf;
            mem[0x36] = 0xff;
            // +0x22..+0x25 the index array's pointer, +0x2c / +0x2d what new left
            for (size_t o = 0x22; o < 0x26; o++) mem[o] = -1;
            AnnEvent ev;
            ev.name = knownCstr(mem, 0, "CAnimo::LoadNew 0x100ac4f0 (event name runs into the record's pointer)");
            ev.raw.assign(0x43, 0);
            for (size_t i = 0; i < 0x43; i++)
                if (mem[i] >= 0) ev.raw[i] = (uint8_t)mem[i];
            if ((size_t)cnt * 2 > r.size() - r.pos()) return std::nullopt;
            for (int i = 0; i < cnt; i++) ev.imageIndex.push_back(r.u16());
            if ((size_t)cnt * 10 > r.size() - r.pos()) return std::nullopt;
            for (int i = 0; i < cnt; i++) {
                auto b = r.bytes(10);
                AnnFrameRef f;
                f.dx = (int16_t)(b[0] | (b[1] << 8));
                f.dy = (int16_t)(b[2] | (b[3] << 8));
                f.unk0c = 0xffffffff;
                ev.frames.push_back(f);
            }
            a.events.push_back(std::move(ev));
        }
    } else {
        for (int e = 0; e < 3; e++) {
            AnnEvent ev = standardEvent(e, (uint16_t)nimg);
            ev.refsPastBlock = true;
            a.events.push_back(std::move(ev));
        }
    }
    if (negativeCount(nimg, "CAnimo::LoadNew 0x100ac4f0 (a negative image count: new[] throws)")) return std::nullopt;
    for (int i = 0; i < nimg && r.ok(); i++) {
        AnnImage im = frameHeader(r, true);
        im.packed.bpp = a.bpp;
        a.images.push_back(std::move(im));
    }
    if (!r.ok()) return std::nullopt;
    a.pixelStart = r.pos();
    // CFrame::LoadNew N 0x100a74c0: +0xc0 bytes, then an alpha size +0xa0 above 0
    for (auto& im : a.images) {
        im.packed.w = im.w;
        im.packed.h = im.h;
        im.packed.compression = im.compression;
        im.packed.convertFirst = true;
        im.packed.convert = prior == 0;
        if (im.dataSize > r.size() - r.pos()) return std::nullopt;
        im.packed.data = r.bytes(im.dataSize);
        int32_t alphaSize = im.extraCount >= 4 ? (int32_t)im.extra[3] : 0;
        if (0 < alphaSize) {
            if ((size_t)alphaSize > r.size() - r.pos()) return std::nullopt;
            im.packed.alpha = r.bytes((size_t)alphaSize);
        }
    }
    a.consumed = r.pos();
    return a;
}

// assetpack's webp copy (formats/webpframes.h): the original's metadata, how each frame is
// kept, then one ANMF per key frame or patch. a frame's data is its own bitstreams, the
// patches' end to end; one kept against an earlier frame needs that one decoded first
static std::optional<AnnFile> loadWebpAnn(const std::string& d) {
    const uint8_t* p = (const uint8_t*)d.data();
    size_t at = 16, metaLen = rd32le(p + 12);
    if (metaLen > d.size() - at) return std::nullopt;
    auto a = parseAnn(d.substr(at, metaLen), false);
    at += metaLen;
    if (!a || a->pixelStart != metaLen || d.size() - at < 4) return std::nullopt;
    a->consumed = rd32le(p + 8);
    // BWA3: the rle notes (annRleAlpha) between the meta and the frames: u32 their length, u32 count, each u16 frame,
    // u8 kind (1 past: u8 the byte; 2 bytes: u32 n, n bytes)
    if (d.compare(0, 4, kWebpAnnMagicV3) == 0) {
        size_t len = rd32le(p + at);
        at += 4;
        if (len > d.size() - at || len < 4) return std::nullopt;
        size_t end = at + len, q = at + 4, count = rd32le(p + at);
        for (size_t k = 0; k < count; k++) {
            if (end - q < 3) return std::nullopt;
            size_t i = (size_t)(p[q] | (p[q + 1] << 8));
            uint8_t kind = p[q + 2];
            q += 3;
            if (i >= a->images.size() || !annKeepsRle(a->images[i])) return std::nullopt;
            auto& im = a->images[i];
            if (kind == (uint8_t)AnnImage::RleNote::Past) {
                if (end - q < 1) return std::nullopt;
                im.rleNote = AnnImage::RleNote::Past;
                im.rlePast = p[q++];
            } else if (kind == (uint8_t)AnnImage::RleNote::Bytes) {
                if (end - q < 4) return std::nullopt;
                size_t m = rd32le(p + q);
                q += 4;
                if (m > end - q) return std::nullopt;
                im.rleNote = AnnImage::RleNote::Bytes;
                im.rleBytes.assign(p + q, p + q + m);
                q += m;
            } else
                return std::nullopt;
        }
        if (q != end || d.size() - end < 4) return std::nullopt;
        at = end;
    }
    size_t n = rd32le(p + at);
    at += 4;
    if (n != a->images.size()) return std::nullopt;
    // the bitstreams in the order they come: frame, and its patch (-1 for a key frame)
    std::vector<std::pair<size_t, int>> want;
    auto u16at = [&](size_t o) { return (int)(p[o] | (p[o + 1] << 8)); };
    // the first packer's BWA1: all the flags, then every frame with pixels a key frame
    bool v1 = d.compare(0, 4, kWebpAnnMagicV1) == 0;
    if (v1 && d.size() - at < n) return std::nullopt;
    for (size_t i = 0; i < n; i++) {
        auto& pk = a->images[i].packed;
        if (at >= d.size()) return std::nullopt;
        pk.webp = true;
        pk.webpFlags = p[at++];
        if (!(pk.webpFlags & kWebpFramePixels)) continue;
        if (v1) {
            want.push_back({i, -1});
            continue;
        }
        if (at >= d.size()) return std::nullopt;
        pk.webpMode = p[at++];
        if (pk.webpMode == kWebpKey) {
            want.push_back({i, -1});
            continue;
        }
        if (pk.webpMode != kWebpSame && pk.webpMode != kWebpDelta) return std::nullopt;
        if (d.size() - at < 2) return std::nullopt;
        pk.webpBase = u16at(at);
        at += 2;
        // the base comes first and has pixels of its own
        if ((size_t)pk.webpBase >= i || !(a->images[(size_t)pk.webpBase].packed.webpFlags & kWebpFramePixels))
            return std::nullopt;
        if (pk.webpMode == kWebpSame) continue;
        if (d.size() - at < 5) return std::nullopt;
        pk.webpDx = (int16_t)u16at(at);
        pk.webpDy = (int16_t)u16at(at + 2);
        size_t np = p[at + 4];
        at += 5;
        if (np > kWebpMaxPatches || d.size() - at < np * 8) return std::nullopt;
        for (size_t k = 0; k < np; k++, at += 8) {
            WebpPatch q;
            q.x = u16at(at) & 0x7fff;
            q.add = (u16at(at) & 0x8000) != 0;
            q.y = u16at(at + 2);
            q.w = u16at(at + 4);
            q.h = u16at(at + 6);
            if (q.w <= 0 || q.h <= 0 || q.x + q.w > a->images[i].w || q.y + q.h > a->images[i].h) return std::nullopt;
            pk.webpPatches.push_back(q);
            want.push_back({i, (int)k});
        }
    }
    if (want.empty()) return at == d.size() ? a : std::nullopt;
    WebPData wd = {p + at, d.size() - at};
    WebPDemuxer* dm = WebPDemux(&wd);
    if (!dm) return std::nullopt;
    WebPIterator it;
    size_t got = 0;
    if (WebPDemuxGetFrame(dm, 1, &it)) {
        do {
            if (got >= want.size()) {
                got++;
                break;
            }
            auto [i, k] = want[got];
            auto& im = a->images[i];
            int w = k < 0 ? im.w : im.packed.webpPatches[(size_t)k].w, h = k < 0 ? im.h : im.packed.webpPatches[(size_t)k].h;
            if (it.width != w || it.height != h || it.x_offset != 0 || it.y_offset != 0) break;
            auto& data = im.packed.data;
            if (k >= 0) {
                im.packed.webpPatches[(size_t)k].off = (uint32_t)data.size();
                im.packed.webpPatches[(size_t)k].len = (uint32_t)it.fragment.size;
            }
            data.insert(data.end(), it.fragment.bytes, it.fragment.bytes + it.fragment.size);
            got++;
        } while (WebPDemuxNextFrame(&it));
        WebPDemuxReleaseIterator(&it);
    }
    WebPDemuxDelete(dm);
    if (got != want.size()) return std::nullopt;
    return a;
}

bool annKeepsRle(const AnnImage& im) {
    const int c = im.packed.compression;
    const int32_t alphaSize = im.extraCount >= 4 ? (int32_t)im.extra[3] : 0;
    return (c == CompRle || c == CompLzoRle) && 0 < alphaSize && im.w > 0 && im.h > 0;
}

std::vector<uint8_t> annRleAlpha(const AnnImage& im, const Bitmap& decoded) {
    if (!annKeepsRle(im)) return {};
    const PackedPixels& p = im.packed;
    if (!p.webp) {
        if (p.alpha.empty()) return {};
        if (p.compression == CompLzoRle) return lzoBlockDecompress(p.alpha.data(), p.alpha.size());
        return p.alpha;
    }
    if (im.rleNote == AnnImage::RleNote::Bytes) return im.rleBytes;
    if (!decoded.hasAlpha()) return {};
    return rleCompress8(decoded.alpha, im.w * im.h, true, im.rleNote == AnnImage::RleNote::Past ? im.rlePast : -1);
}

AnnImage::RleNote annRleNoteFor(const AnnImage& orig, const Bitmap& decoded, uint8_t& past) {
    past = 0;
    std::vector<uint8_t> want = annRleAlpha(orig, decoded);
    if (want.empty() || !decoded.hasAlpha()) return AnnImage::RleNote::None;
    const int n = orig.w * orig.h;
    if (rleCompress8(decoded.alpha, n, true, -1) == want) return AnnImage::RleNote::None;
    for (int b = 0; b < 256; b++)
        if (rleCompress8(decoded.alpha, n, true, b) == want) {
            past = (uint8_t)b;
            return AnnImage::RleNote::Past;
        }
    return AnnImage::RleNote::Bytes;
}

std::optional<AnnFile> loadAnn(const std::string& data, int priorCompression) {
    if (isWebpAnn(data)) return loadWebpAnn(data);
    return parseAnn(data, true, priorCompression);
}

Bitmap decodeAnnImage(const AnnFile& a, size_t i) {
    if (i >= a.images.size()) return {};
    const PackedPixels& p = a.images[i].packed;
    if (p.webpBase < 0 || (size_t)p.webpBase >= i) return decodePixels(p);
    Bitmap base = decodeAnnImage(a, (size_t)p.webpBase);
    return decodePixels(p, &base);
}

std::vector<Bitmap> decodeAnnImages(const AnnFile& a) {
    std::vector<Bitmap> out(a.images.size());
    for (size_t i = 0; i < out.size(); i++) {
        const PackedPixels& p = a.images[i].packed;
        bool based = p.webpBase >= 0 && (size_t)p.webpBase < i;
        out[i] = decodePixels(p, based ? &out[(size_t)p.webpBase] : nullptr);
    }
    return out;
}

static void put16(std::string& s, uint16_t v) {
    s += (char)(v & 0xff);
    s += (char)(v >> 8);
}

static void put32(std::string& s, uint32_t v) {
    put16(s, (uint16_t)v);
    put16(s, (uint16_t)(v >> 16));
}

// CGraphicsObject::Compress(compression) N 0x100bad50 / W 0x100baed0: +0xc4 0, the sizes +0xb8,
// +0xbc and +0xc0 are the pixel size (vt 0x84) * h * w; +0xc4 not 4 and 4 asked: __compress of
// +0x44 (+0xb8 bytes) replaces it, +0xbc / +0xc0 its size; an alpha: __compresschar of w * h
// bytes replaces it, +0xa0 its size; +0xc4 = 4. any other compression asked does nothing more
void frameCompress(AnnSaveFrame& f, int compression) {
    if (f.compression == 0) f.sizeB8 = f.sizeBC = f.sizeC0 = (uint32_t)(pixelSize(f.bpp) * f.h * f.w);
    if (f.compression != 4 && compression == 4) {
        f.data = rleCompress16(f.data, (int)f.sizeB8);
        f.sizeC0 = f.sizeBC = (uint32_t)f.data.size();
        if (f.hasAlpha) {
            f.alpha = rleCompress8(f.alpha, f.h * f.w);
            f.m94[3] = (uint32_t)f.alpha.size();
        }
        f.compression = 4;
    }
}

// CFrame::SaveHeaderNew N 0x100a79d0 / W 0x100a8190 (the same): a 0x34 byte stack header, i16 w,
// h, x, y (+0x38, +0x3c, +0x7c, +0x80), i16 the compression asked, u32 +0xc0, i16 +0x90; an alpha
// with +0x90 0 first sets +0x90 = 4 and, +0xa0 0, +0xa0 = vt 200 * vt 0xc4 (h * w); +0x90 dwords
// from +0x94 at 0x10 (past 9 they run over the stack cookie). the bytes after them are the
// stack's, 0 here
std::string frameSaveHeaderNew(AnnSaveFrame& f, int compression) {
    if (f.count90 == 0 && f.hasAlpha) {
        f.count90 = 4;
        if (f.m94[3] == 0) f.m94[3] = (uint32_t)(f.h * f.w);
    }
    std::string s;
    put16(s, (uint16_t)f.w);
    put16(s, (uint16_t)f.h);
    put16(s, (uint16_t)f.x);
    put16(s, (uint16_t)f.y);
    put16(s, (uint16_t)compression);
    put32(s, f.sizeC0);
    put16(s, (uint16_t)f.count90);
    if (engine::game().annSaveHeaderName) {
        // risp 0x10004110: strcpy of the CXObject name (+8) into the 20 bytes at 0x20 first (a null name is a strlen
        // of null; a name of 20 or more runs past the header into the stack), then the dwords from 0x10 (past 4
        // they write over the name)
        s.resize(0x34, '\0');
        if (!f.name) {
            if (objects::strictMode()) objects::strictCrash("CFrame::SaveHeaderNew 0x10004110 (strcpy of a null name)");
        } else {
            if (f.name->size() + 1 > 0x14 && objects::strictMode())
                objects::strictCrash("CFrame::SaveHeaderNew 0x10004110 (a name past the 0x34 byte header)");
            for (size_t i = 0; i < 0x14 && i <= f.name->size(); i++) s[0x20 + i] = i < f.name->size() ? (*f.name)[i] : '\0';
        }
        if (f.count90 > 9 && objects::strictMode())
            objects::strictCrash("CFrame::SaveHeaderNew 0x10004110 (more than 9 dwords into the 0x34 byte header)");
        for (int k = 0; k < f.count90 && k < 9; k++)
            for (int b = 0; b < 4; b++) s[0x10 + 4 * (size_t)k + (size_t)b] = (char)(f.m94[k] >> (8 * b));
        return s;
    }
    if (f.count90 > 9 && objects::strictMode())
        objects::strictCrash("CFrame::SaveHeaderNew 0x100a79d0 (more than 9 dwords into the 0x34 byte header)");
    for (int k = 0; k < f.count90 && k < 9; k++) put32(s, f.m94[k]);
    s.resize(0x34, '\0');
    return s;
}

// CFrame::Save N 0x100a7c90 / W 0x100a8450: compression 1 and an alpha size above 0: +0x44 (+0xb8
// bytes), then +0xb0 (+0xa0) when set; anything else writes nothing
std::string frameSave(const AnnSaveFrame& f, int compression) {
    std::string s;
    if (compression == 1 && 0 < f.alphaSize()) {
        s.append(f.data.begin(), f.data.begin() + std::min<size_t>(f.data.size(), f.sizeB8));
        s.resize(f.sizeB8, '\0');
        if (f.hasAlpha) {
            s.append(f.alpha.begin(), f.alpha.begin() + std::min<size_t>(f.alpha.size(), (size_t)f.alphaSize()));
            s.resize(f.sizeB8 + (size_t)f.alphaSize(), '\0');
        }
    }
    return s;
}

// CAnimo::Save(CFile*, compression) N 0x100a85d0 / W 0x100a8da0 (the same): "PIK" for 0, "PI2" for
// 1, "PI3" for any other, the i16 image count +0x210, the i16 GetFlagBpp(+0x48), then 4 bytes of
// the stack (0 here): the 0xc bytes are all it writes
std::string animoSaveOld(int images, int bpp, int compression) {
    std::string s = compression == 0 ? std::string("PIK", 4) : compression == 1 ? std::string("PI2", 4) : std::string("PI3", 4);
    put16(s, (uint16_t)images);
    put16(s, (uint16_t)flagBpp(bpp));
    s.resize(0xc, '\0');
    return s;
}

// CAnimo::Save3(CFile*, compression) N 0x100aa9b0 / W 0x100ab180 (the same): a 0x2c byte header,
// "NVP", i16 images, bpp, events, 12 bytes strncpy'd from an empty CXString (0), byte 0x16 0, u32
// fps at 0x17, +0x224 | +0x4c at 0x1b, +0xf8 at 0x1f, +0x248 at 0x20, 0x22..0x2b the stack's (0
// here); u32 author length and its text (no nul), the same for the description; per event its
// 0x43 byte record as held (+0x22 a pointer), with frames its index array, then per frame its
// 0x1e byte ref as held and, for a name, u32 strlen + 1 and that many bytes, the same for a
// sound name (the extra block +4 is not written, the loader reads it for a set +4); then per
// image Compress(compression) and SaveHeaderNew(compression), then per image +0x44 (+0xc0 bytes)
// and an alpha (+0xb0, +0xa0 bytes)
std::string animoSave3(AnnSaveAnimo& a, int compression) {
    std::string s("NVP", 4);
    put16(s, (uint16_t)a.frames.size());
    put16(s, (uint16_t)a.bpp);
    put16(s, (uint16_t)a.events.size());
    s.resize(0x17, '\0');
    put32(s, a.fps);
    put32(s, a.flags | a.transparency);
    s += (char)a.opacity;
    put16(s, a.word248);
    s.resize(0x2c, '\0');
    put32(s, (uint32_t)a.author.size());
    s += a.author;
    put32(s, (uint32_t)a.description.size());
    s += a.description;
    for (auto& e : a.events) {
        std::string rec(e.raw.begin(), e.raw.end());
        rec.resize(0x43, '\0');
        s += rec;
        uint16_t cnt = (uint16_t)(e.raw.size() > 0x21 ? (e.raw[0x20] | (e.raw[0x21] << 8)) : 0);
        if (cnt == 0) continue;
        for (int i = 0; i < cnt; i++) put16(s, (uint16_t)(i < (int)e.imageIndex.size() ? e.imageIndex[i] : 0));
        for (int i = 0; i < cnt; i++) {
            // a ref past the event's table: the dll writes what its garbage pointer shows
            if (e.refGarbage(i) && objects::strictMode())
                objects::strictCrash("CAnimo::Save3 0x100aa9b0 (an old layout's frame ref past its table)");
            // an old layout without POS leaves +0x1e0 null: the read of its row faults
            if (!e.refGarbage(i) && i >= (int)e.frames.size() && objects::strictMode())
                objects::strictCrash("CAnimo::Save3 0x100aa9b0 (no frame-ref table)");
            AnnFrameRef f = i < (int)e.frames.size() ? e.frames[i] : AnnFrameRef{};
            put32(s, f.namePtr);
            put32(s, f.extraPtr);
            put16(s, (uint16_t)f.dx);
            put16(s, (uint16_t)f.dy);
            put32(s, f.unk0c);
            put32(s, f.soundPtr);
            put32(s, f.unk14);
            s += (char)f.opacity;
            s += (char)f.unk19;
            put32(s, f.unk1a);
            if (f.namePtr) {
                put32(s, (uint32_t)f.name.size() + 1);
                s += f.name;
                s += '\0';
            }
            // riwc writes the +4 block here (annSaveExtra); rikn and rikwa do not
            if (f.extraPtr && engine::game().annSaveExtra) engine::game().annSaveExtra(s, f.extra);
            if (f.soundPtr) {
                put32(s, (uint32_t)f.sound.size() + 1);
                s += f.sound;
                s += '\0';
            }
        }
    }
    for (auto& f : a.frames) {
        frameCompress(f, compression);
        s += frameSaveHeaderNew(f, compression);
    }
    for (auto& f : a.frames) {
        std::string d(f.data.begin(), f.data.begin() + std::min<size_t>(f.data.size(), f.sizeC0));
        d.resize(f.sizeC0, '\0');
        s += d;
        if (f.hasAlpha) {
            std::string al(f.alpha.begin(), f.alpha.begin() + std::min<size_t>(f.alpha.size(), (size_t)std::max(f.alphaSize(), 0)));
            al.resize((size_t)std::max(f.alphaSize(), 0), '\0');
            s += al;
        }
    }
    return s;
}

bool animoSaveFile(const std::string& path, AnnSaveAnimo& a, int compression) {
    // the open (CFile::Open N 0x100f6600 through vfs) first: Save3, and its Compress, run only
    // on an open file
    if (!platform::vfs().write(path, "")) return false;
    return platform::vfs().write(path, animoSave3(a, compression));
}

}

// ---- riwc and ric (PIKLIB8 decompiles the same as riwc's), from ann_riwc.cpp ----
// riwc's CAnimo::Load3 0x1000a980 and Save3 0x1000b500 (RiWC-Patched/BlooMooDLL.dll, listings read with rea ghidra):
// the frame record's +4 block. rikn reads a u32 it drops and 12 bytes into new(0xc), rikwa new(0x14), and neither
// Save3 writes the block (ann.cpp). riwc reads it as a counted block and writes it back as a c string.
// Load3 is reached in riwc (CAnimo::Load 0x100065b0 calls it at 0x10006b94 for NVI, NV+ and NVP), Save3 through
// CAnimo::Save 0x10007430 (0x10007496); no shipped riwc .ann has a frame record with +4 set (1786 files, 48335
// records, all NVP), so no shipped file takes these paths

namespace bloomoo::formats {

// Load3 listing 0x1000ac66..0x1000acb0: a set +4: fread(&n, 1, 4), new(n), fread(+4, 1, n). no nul is put after it.
// kept as the four count bytes, then the n bytes. a count past the end of the file is a short read: the reader
// runs over and the load fails, as any short file does in the shared loader
std::vector<uint8_t> annLoadExtraRiwc(Reader& r) {
    const uint32_t n = r.u32();
    std::vector<uint8_t> v{(uint8_t)n, (uint8_t)(n >> 8), (uint8_t)(n >> 16), (uint8_t)(n >> 24)};
    const size_t left = r.pos() < r.size() ? r.size() - r.pos() : 0;
    if (n > left) {
        r.skip(n);
        return v;
    }
    auto b = r.bytes(n);
    v.insert(v.end(), b.begin(), b.end());
    return v;
}

// Save3 listing 0x1000b789..0x1000b7e2, after the name and before the sound name: for a set +4, strlen(+4) + 1 as a
// u32 (repne scasb, not ecx), then that many bytes of +4. the block Load3 made has no nul of its own: a block
// without one has strlen run on into the heap after it (strict stops; the guard takes a nul right after it)
void annSaveExtraRiwc(std::string& s, const std::vector<uint8_t>& extra) {
    const size_t n = extra.size() > 4 ? extra.size() - 4 : 0;
    const uint8_t* p = extra.data() + (extra.size() > 4 ? 4 : extra.size());
    size_t len = 0;
    while (len < n && p[len] != 0) len++;
    if (len == n && objects::strictMode())
        objects::strictCrash("CAnimo::Save3 0x1000b500 (the frame's +4 block has no nul: strlen runs past it)");
    const uint32_t w = (uint32_t)len + 1;
    for (int i = 0; i < 4; i++) s += (char)((w >> (8 * i)) & 0xff);
    s.append((const char*)p, len);
    s += '\0';
}

}
