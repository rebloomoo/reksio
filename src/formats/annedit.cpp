#include "formats/annedit.h"

#include "engine/game.h"
#include "objects/behaviour.h"

#include <algorithm>
#include <utility>

namespace bloomoo::formats {

namespace {

void wr16(std::vector<uint8_t>& r, size_t o, uint16_t v) {
    if (r.size() < 0x43) r.resize(0x43, 0);
    r[o] = (uint8_t)(v & 0xff);
    r[o + 1] = (uint8_t)(v >> 8);
}

void wr32(std::vector<uint8_t>& r, size_t o, uint32_t v) {
    wr16(r, o, (uint16_t)v);
    wr16(r, o + 2, (uint16_t)(v >> 16));
}

uint16_t rd16(const std::vector<uint8_t>& r, size_t o) {
    return o + 1 < r.size() ? (uint16_t)(r[o] | (r[o + 1] << 8)) : 0;
}

void put16(std::string& s, uint16_t v) {
    s += (char)(v & 0xff);
    s += (char)(v >> 8);
}

void put32(std::string& s, uint32_t v) {
    put16(s, (uint16_t)v);
    put16(s, (uint16_t)(v >> 16));
}

// the strict stop for a read the dll does through a pointer outside its block; the guard skips
// the function
bool outside(bool bad, const char* where) {
    if (bad && objects::strictMode()) objects::strictCrash(where);
    return bad;
}

// +0x1e4 holds a row per event as long as the event's count; the model's may be shorter (a sound
// pointer it never set is 0)
void fitSounds(AnnSaveAnimo& a) {
    if (a.sounds.size() < a.events.size()) a.sounds.resize(a.events.size());
    for (size_t e = 0; e < a.events.size(); e++)
        if (a.sounds[e].size() < annEventCount(a.events[e])) a.sounds[e].resize(annEventCount(a.events[e]), 0);
}

// `bytes` bytes of buf from `at`: the dll memcpy's them with no test, past the buffer it reads the
// heap (0 here, a strict stop)
std::vector<uint8_t> readBytes(const std::vector<uint8_t>& buf, int64_t at, int64_t bytes, const char* where) {
    std::vector<uint8_t> out(bytes > 0 ? (size_t)bytes : 0, 0);
    if (bytes <= 0) return out;
    outside(at < 0 || at + bytes > (int64_t)buf.size(), where);
    for (int64_t i = 0; i < bytes; i++)
        if (at + i >= 0 && at + i < (int64_t)buf.size()) out[(size_t)i] = buf[(size_t)(at + i)];
    return out;
}

}

uint16_t annEventCount(const AnnEvent& e) { return rd16(e.raw, 0x20); }

void annSetEventCount(AnnEvent& e, uint16_t n) { wr16(e.raw, 0x20, n); }

// __fill_event_info N 0x100a9070: +0x32 0, +0x2e 0xf, +0x22 (the frame list pointer) 0, the words
// +0x20, +0x28, +0x26, +0x2a, +0x2c 0, the name's first byte 0, +0x36 0, +0x37 (word) 0, +0x39 and
// +0x3a 0, +0x3b and +0x3f (dwords) 0. the old list is let go, not freed
void annFillEventInfo(AnnEvent& e) {
    wr32(e.raw, 0x32, 0);
    wr32(e.raw, 0x2e, 0xf);
    wr32(e.raw, 0x22, 0);
    e.imageIndex.clear();
    wr16(e.raw, 0x20, 0);
    wr16(e.raw, 0x28, 0);
    wr16(e.raw, 0x26, 0);
    wr16(e.raw, 0x2a, 0);
    wr16(e.raw, 0x2c, 0);
    e.raw[0] = 0;
    e.name.clear();
    e.raw[0x36] = 0;
    wr16(e.raw, 0x37, 0);
    e.raw[0x39] = 0;
    e.raw[0x3a] = 0;
    wr32(e.raw, 0x3b, 0);
    wr32(e.raw, 0x3f, 0);
}

// __fill_frame_info N 0x100a90c0: +0 and +4 (the name and extra pointers) 0, +0x18 0xff, +8 and
// +0xa 0, +0xc -1, +0x14 and +0x10 (the sound name pointer) 0, +0x19 0, +0x1a (dword) 0. the
// buffers the pointers held are let go
void annFillFrameInfo(AnnFrameRef& f) {
    f.namePtr = 0;
    f.extraPtr = 0;
    f.opacity = 0xff;
    f.dx = 0;
    f.dy = 0;
    f.unk0c = 0xffffffff;
    f.unk14 = 0;
    f.soundPtr = 0;
    f.unk19 = 0;
    f.unk1a = 0;
    f.name.clear();
    f.sound.clear();
    f.extra.clear();
}

// GetLoop N 0x100a9020: out = the words +0x26, +0x28 of +0x1dc[ev], the word +0x2a returned. no test
uint16_t animoGetLoop(const AnnSaveAnimo& a, int ev, uint32_t out[2]) {
    if (outside(ev < 0 || ev >= (int)a.events.size(), "CAnimo::GetLoop 0x100a9020 (event outside +0x1dc)")) return 0;
    const AnnEvent& e = a.events[(size_t)ev];
    out[0] = rd16(e.raw, 0x26);
    out[1] = rd16(e.raw, 0x28);
    return rd16(e.raw, 0x2a);
}

// AddFrame(CGraphicsObject*) N 0x100a8670: +0x228 null: +0x210 = 1 and a 4 byte table, else +0x210
// + 1 and the table grown (the model's vector gives the same either way); a new CFrame(+0x24) (the
// CGraphicsObject(CWindow*) defaults, +0x158..+0x168 0, +0x50 and +0xb5 1) at the end, then
// CGraphicsObject::Copy N 0x100b81d0 (stub 0x100042fa) of src into it, then its SetPosition(CXPoint)
// (vt 0x60, CFrame N 0x10013e70) with src's GetPosition (vt 0xd8, a CFrame's +0x164 / +0x168):
// +0x164 / +0x168 the point, then vt 0x64 (N 0x10013ea0): the offset 0, +0x164 / +0x168 again,
// CGraphicsObject::SetPosition (the copy's anchor is the ctor's 0: +0x7c / +0x80 the point)
//
// Copy: +0xb5 and +0x154 1, w, h, bpp, the clip, x, y, +0x90 from src, +0xc4 0. src +0xc4 not 4:
// a clip with x0 != x1 and y0 != y1 copies the clip's rows (from (y0 * src w + x0) * 2 bytes, the
// pixel size taken as 2, pixel size * clip w bytes a row; the alpha's from y0 * src w + x0, +0xa0 =
// w * h) and clears the clip; else +0x94..+0xa0 from src, the data size and the data, the alpha (h *
// w, +0xa0 = h * w). src +0xc4 4: vt 0x44 (CFrame: DeCompress N 0x100bae80, which does nothing for
// 4), the packed buffers copied as if they were the pixels (data size bytes, the alpha w * h, +0xa0
// = w * h), then src's +0x44 and +0xb0 are deleted and set back to the same pointers: src keeps
// freed buffers. the port keeps src as it is; under BLOOMOO_STRICT=1 that branch is a stop
AnnSaveFrame& animoAddFrame(AnnSaveAnimo& a, AnnSaveFrame& src) {
    // the new CFrame: CGraphicsObject(CWindow*) N 0x100bd340, every size and +0x94..+0xa0 0
    AnnSaveFrame f;
    f.w = src.w;
    f.h = src.h;
    f.bpp = src.bpp;
    f.clipX0 = src.clipX0;
    f.clipY0 = src.clipY0;
    f.clipX1 = src.clipX1;
    f.clipY1 = src.clipY1;
    f.x = src.x;
    f.y = src.y;
    f.count90 = src.count90;
    f.compression = 0;
    const int dataSz = dataSize(src.w, src.h, src.bpp);
    if (src.compression != 4) {
        if (src.clipX0 != src.clipX1 && src.clipY0 != src.clipY1) {
            const int x0 = src.clipX0, y0 = src.clipY0;
            f.w = src.clipX1 - src.clipX0;
            f.h = src.clipY1 - src.clipY0;
            const int pitch = pixelSize(f.bpp) * f.w;
            f.clipX0 = f.clipY0 = f.clipX1 = f.clipY1 = 0;
            f.sizeB8 = (uint32_t)dataSize(f.w, f.h, f.bpp);
            f.data.assign(f.sizeB8 > 0x7fffffff ? 0 : f.sizeB8, 0);
            for (int row = 0; row < f.h; row++) {
                auto r = readBytes(src.data, ((int64_t)src.w * y0 + x0) * 2 + (int64_t)src.w * row * 2, pitch,
                                   "CGraphicsObject::Copy 0x100b81d0 (a clip row outside the data)");
                for (int i = 0; i < pitch && (size_t)pitch * row + i < f.data.size(); i++)
                    f.data[(size_t)pitch * row + i] = r[(size_t)i];
            }
            if (src.hasAlpha) {
                f.hasAlpha = true;
                f.m94[3] = (uint32_t)(f.h * f.w);
                f.alpha.assign((size_t)std::max(0, f.h * f.w), 0);
                for (int row = 0; row < f.h; row++) {
                    auto r = readBytes(src.alpha, (int64_t)src.w * row + (int64_t)src.w * y0 + x0, f.w,
                                       "CGraphicsObject::Copy 0x100b81d0 (a clip row outside the alpha)");
                    for (int i = 0; i < f.w; i++) f.alpha[(size_t)f.w * row + i] = r[(size_t)i];
                }
            }
        } else {
            for (int k = 0; k < 4; k++) f.m94[k] = src.m94[k];
            f.sizeB8 = (uint32_t)dataSz;
            f.data = readBytes(src.data, 0, dataSz, "CGraphicsObject::Copy 0x100b81d0 (the data shorter than its size)");
            if (src.hasAlpha) {
                f.hasAlpha = true;
                f.m94[3] = (uint32_t)(src.h * src.w);
                f.alpha = readBytes(src.alpha, 0, (int64_t)src.h * src.w,
                                    "CGraphicsObject::Copy 0x100b81d0 (the alpha shorter than w * h)");
            }
        }
    } else {
        if (objects::strictMode()) objects::strictCrash("CGraphicsObject::Copy 0x100b81d0 (an RLE source: its buffers freed and kept)");
        f.sizeB8 = (uint32_t)dataSz;
        f.data = readBytes(src.data, 0, dataSz, "CGraphicsObject::Copy 0x100b81d0 (the packed data read as pixels)");
        if (src.hasAlpha) {
            f.hasAlpha = true;
            f.m94[3] = (uint32_t)(src.h * src.w);
            f.alpha = readBytes(src.alpha, 0, (int64_t)src.h * src.w, "CGraphicsObject::Copy 0x100b81d0 (the packed alpha)");
        }
    }
    // SetPosition(src's GetPosition)
    f.posX = src.posX;
    f.posY = src.posY;
    f.offX = f.offY = 0;
    f.x = src.posX;
    f.y = src.posY;
    // risp 0x10006550 then setName(src's getFileName 0x10002590: its +0x18) on the new frame
    if (engine::game().annSaveHeaderName) f.name = src.fileName;
    a.frames.push_back(std::move(f));
    return a.frames.back();
}

// RemoveFrame(int) N 0x100a89e0: index >= +0x210 (signed): false. every event's frame list
// (+0x1dc[e] +0x22, +0x20 words) is walked: a word equal to the index stops that event's walk
// (the result false, the other events still walked); a word above it (signed) is one less. false:
// returned with the lists so changed. else +0x210 - 1, +0x228 rebuilt without the index (a
// negative one drops the first); the frame object is not deleted
bool animoRemoveFrame(AnnSaveAnimo& a, int32_t index) {
    if ((int32_t)a.frames.size() <= index) return false;
    bool ok = true;
    for (auto& e : a.events) {
        int n = annEventCount(e);
        if (outside(n > (int)e.imageIndex.size(), "CAnimo::RemoveFrame 0x100a89e0 (a frame list shorter than its count)"))
            n = (int)e.imageIndex.size();
        for (int j = 0; j < n; j++) {
            uint32_t v = (uint16_t)e.imageIndex[(size_t)j];
            if (v == (uint32_t)index) {
                ok = false;
                break;
            }
            if (index < (int32_t)v) e.imageIndex[(size_t)j] = (uint16_t)(v - 1);
        }
    }
    if (!ok) return false;
    int n = (int)a.frames.size() - 1;
    std::vector<AnnSaveFrame> t;
    t.reserve((size_t)std::max(n, 0));
    for (int j = 0; j < n; j++) t.push_back(a.frames[(size_t)(j < index ? j : j + 1)]);
    a.frames = std::move(t);
    return true;
}

// UpdateSoundFX N 0x100a8b40: +0x1e4[ev][fr] (no test) set: +0x254 cleared when it is that one, the
// CSound deleted (vt 0 with 1); then the slot = sound
void animoUpdateSoundFX(AnnSaveAnimo& a, int ev, int fr, uintptr_t sound) {
    fitSounds(a);
    if (outside(ev < 0 || ev >= (int)a.sounds.size() || fr < 0 || fr >= (int)a.sounds[(size_t)ev].size(),
                "CAnimo::UpdateSoundFX 0x100a8b40 (outside +0x1e4)"))
        return;
    uintptr_t& slot = a.sounds[(size_t)ev][(size_t)fr];
    if (slot) {
        if (a.currentSound == slot) a.currentSound = 0;
        a.deletedSounds.push_back(slot);
        slot = 0;
    }
    slot = sound;
}

// RemoveEvent N 0x100a9790: +0x21c - 1, then the three tables (+0x1dc, +0x1e0, +0x1e4) rebuilt
// without ev, no test: an ev past the end drops the last event, a negative one the first. the
// removed event's record, frame records and sounds are let go. from 0 events the new[] of -1
// elements fails (msvcr80 throws bad_alloc)
void animoRemoveEvent(AnnSaveAnimo& a, int ev) {
    fitSounds(a);
    int n = (int)a.events.size() - 1;
    if (n < 0) {
        if (objects::strictMode()) objects::strictCrash("CAnimo::RemoveEvent 0x100a9790 (new[] of -1 events)");
        return;
    }
    std::vector<AnnEvent> e;
    std::vector<std::vector<uintptr_t>> s;
    for (int j = 0; j < n; j++) {
        size_t from = (size_t)(j < ev ? j : j + 1);
        e.push_back(std::move(a.events[from]));
        s.push_back(std::move(a.sounds[from]));
    }
    a.events = std::move(e);
    a.sounds = std::move(s);
}

// RemoveAllEvents N 0x100a9950: e from 0 while below +0x21c: while +0x1dc[e]'s count is not 0, the
// first frame record of +0x1e0[e] and the first sound of +0x1e4[e] are deleted and nulled, and e
// goes up by one (the loop meant a frame index); then the record, frame row and sound row of the
// event e it stopped at are freed, e + 1. so each run of events with frames loses only their first
// record and sound, and a run that reaches the last event reads the count of +0x1dc[+0x21c], past
// the table. +0x254 is not cleared. last the three tables freed, +0x21c 0
void animoRemoveAllEvents(AnnSaveAnimo& a) {
    fitSounds(a);
    int noe = (int)a.events.size();
    for (int e = 0; e < noe;) {
        while (annEventCount(a.events[(size_t)e]) != 0) {
            auto& row = a.events[(size_t)e].frames;
            // the record itself is deleted; the row goes with the tables below
            if (outside(row.empty(), "CAnimo::RemoveAllEvents 0x100a9950 (no frame row)")) return;
            uintptr_t& s = a.sounds[(size_t)e][0];
            if (s) {
                a.deletedSounds.push_back(s);
                s = 0;
            }
            e++;
            if (outside(e >= noe, "CAnimo::RemoveAllEvents 0x100a9950 (the count past +0x1dc)")) {
                e = noe;
                break;
            }
        }
        if (e >= noe) break;
        e++;
    }
    a.events.clear();
    a.sounds.clear();
}

// ExchangeFrames N 0x100a9b10: ev < +0x21c and both indexes below its count (signed, no lower
// bound): the two words of the frame list and the two frame records exchanged
void animoExchangeFrames(AnnSaveAnimo& a, int ev, int f1, int f2) {
    if (ev >= (int)a.events.size()) return;
    if (outside(ev < 0, "CAnimo::ExchangeFrames 0x100a9b10 (event before +0x1dc)")) return;
    AnnEvent& e = a.events[(size_t)ev];
    int n = annEventCount(e);
    if (f1 >= n || f2 >= n) return;
    if (outside(f1 < 0 || f2 < 0 || n > (int)e.imageIndex.size() || n > (int)e.frames.size(),
                "CAnimo::ExchangeFrames 0x100a9b10 (an index outside the lists)"))
        return;
    std::swap(e.imageIndex[(size_t)f1], e.imageIndex[(size_t)f2]);
    std::swap(e.frames[(size_t)f1], e.frames[(size_t)f2]);
}

// RemoveFrame(int, int) N 0x100a9bb0: ev < +0x21c and fr below its count (signed): the count - 1,
// the frame list and frame record row rebuilt without fr (a negative fr drops the first; from a
// count of 0 the word wraps to 0xffff and the copy reads past the lists); the record is let go,
// +0x1e4's row is not touched
void animoRemoveFrame(AnnSaveAnimo& a, int ev, int fr) {
    if (ev >= (int)a.events.size()) return;
    if (outside(ev < 0, "CAnimo::RemoveFrame 0x100a9bb0 (event before +0x1dc)")) return;
    AnnEvent& e = a.events[(size_t)ev];
    uint16_t n = annEventCount(e);
    if (fr >= (int)n) return;
    uint16_t c = (uint16_t)(n - 1);
    if (outside((int)c + 1 > (int)e.imageIndex.size() || (int)c + 1 > (int)e.frames.size(),
                "CAnimo::RemoveFrame 0x100a9bb0 (the lists shorter than the copy)"))
        return;
    annSetEventCount(e, c);
    std::vector<int> l;
    std::vector<AnnFrameRef> r;
    for (int j = 0; j < (int)c; j++) {
        size_t from = (size_t)(j < fr ? j : j + 1);
        l.push_back(e.imageIndex[from]);
        r.push_back(e.frames[from]);
    }
    e.imageIndex = std::move(l);
    e.frames = std::move(r);
}

// RemoveAllFrames N 0x100a9d60: ev < +0x21c: every frame record of the event deleted, the row
// freed (null), the count 0, the frame list freed (null). +0x1e4's row is not touched
void animoRemoveAllFrames(AnnSaveAnimo& a, int ev) {
    if (ev >= (int)a.events.size()) return;
    if (outside(ev < 0, "CAnimo::RemoveAllFrames 0x100a9d60 (event before +0x1dc)")) return;
    AnnEvent& e = a.events[(size_t)ev];
    if (outside(annEventCount(e) > e.frames.size(), "CAnimo::RemoveAllFrames 0x100a9d60 (the row shorter than the count)"))
        return;
    e.frames.clear();
    annSetEventCount(e, 0);
    e.imageIndex.clear();
}

// ClearWAVEntry N 0x100aaff0: ev -1 is +0x220; the sound name (+0x10) of +0x1e0[ev][fr] (no test)
// freed and null
void animoClearWAVEntry(AnnSaveAnimo& a, int ev, int fr) {
    if (ev == -1) ev = a.currentEvent;
    if (outside(ev < 0 || ev >= (int)a.events.size() || fr < 0 || fr >= (int)a.events[(size_t)ev].frames.size(),
                "CAnimo::ClearWAVEntry 0x100aaff0 (outside +0x1e0)"))
        return;
    AnnFrameRef& f = a.events[(size_t)ev].frames[(size_t)fr];
    f.soundPtr = 0;
    f.sound.clear();
}

// CFrame(CWindow*, CGraphicsObject*) N 0x100a72b0: CGraphicsObject(window, object) N 0x100bd5a0
// (w, h, bpp, the data and alpha pointers, +0xc4, the clip, +0x7c / +0x80 the object's
// GetPosition, the sizes +0xb8..+0xc0, +0x90, +0x94..+0xb0), +0x158..+0x168 0, then +0x168 = +0x80,
// +0x50 1, +0x164 = +0x7c. the buffers are the object's own (shared, +0xb5 0): copied here
AnnSaveFrame frameFromObject(const AnnSaveFrame& src) {
    AnnSaveFrame f;
    f.w = src.w;
    f.h = src.h;
    f.bpp = src.bpp;
    f.data = src.data;
    f.compression = src.compression;
    f.clipX0 = src.clipX0;
    f.clipY0 = src.clipY0;
    f.clipX1 = src.clipX1;
    f.clipY1 = src.clipY1;
    f.x = src.posX;
    f.y = src.posY;
    f.sizeB8 = src.sizeB8;
    f.sizeBC = src.sizeBC;
    f.sizeC0 = src.sizeC0;
    f.count90 = src.count90;
    for (int k = 0; k < 7; k++) f.m94[k] = src.m94[k];
    f.hasAlpha = src.hasAlpha;
    f.alpha = src.alpha;
    f.posX = f.x;
    f.posY = f.y;
    return f;
}

// CFrame(const CFrame&) N 0x100a7330: CGraphicsObject(the source's window +0x24), its defaults
// (no pixels, +0x48 0), +0x158..+0x168 0, +0x50 1
AnnSaveFrame frameFromFrame(const AnnSaveFrame&) {
    AnnSaveFrame f;
    f.bpp = 0;
    return f;
}

// SaveHeader3 N 0x100a78d0: a 0x20 byte stack header: i16 w, h, +0x7c, +0x80, the compression
// given, u32 +0xc0, i16 +0x90, then +0x90 dwords from +0x94 (room for 4: past it they run over
// the stack). +0x90 0 with an alpha: +0x90 = 4 and, +0xa0 0, +0xa0 = vt 200 * vt 0xc4 (h * w)
// first. what no dword covers is the stack's (0 here). written through the file's vt 0x40
std::string frameSaveHeader3(AnnSaveFrame& f, int16_t compression) {
    std::string s;
    put16(s, (uint16_t)f.w);
    put16(s, (uint16_t)f.h);
    put16(s, (uint16_t)f.x);
    put16(s, (uint16_t)f.y);
    put16(s, (uint16_t)compression);
    put32(s, f.sizeC0);
    if (f.count90 == 0 && f.hasAlpha) {
        f.count90 = 4;
        if (f.m94[3] == 0) f.m94[3] = (uint32_t)(f.h * f.w);
    }
    put16(s, (uint16_t)f.count90);
    if (f.count90 > 4 && objects::strictMode())
        objects::strictCrash("CFrame::SaveHeader3 0x100a78d0 (more than 4 dwords into the 0x20 byte header)");
    for (int k = 0; k < f.count90 && k < 4; k++) put32(s, f.m94[k]);
    s.resize(0x20, '\0');
    return s;
}

// SaveHeader N 0x100a7af0: +0x158 = the compression. 1: 0x14 bytes, u32 __get_data_size(w, h,
// +0x48), u32 w * h, i16 w, +0x7c, h, +0x80, two stack bytes (0 here), i16 GetFlagBpp(+0x48). 2 or
// 3: 0x20 bytes, i16 w, +0x7c, h, +0x80, two stack bytes, GetFlagBpp(+0x48), u32 4, the four
// dwords +0x94..+0xa0, and +0x90 = 4. any other: nothing written
std::string frameSaveHeader(AnnSaveFrame& f, int compression) {
    f.compression158 = compression;
    std::string s;
    if (compression == 1) {
        put32(s, (uint32_t)dataSize(f.w, f.h, f.bpp));
        put32(s, (uint32_t)(f.w * f.h));
        put16(s, (uint16_t)f.w);
        put16(s, (uint16_t)f.x);
        put16(s, (uint16_t)f.h);
        put16(s, (uint16_t)f.y);
        put16(s, 0);
        put16(s, (uint16_t)flagBpp(f.bpp));
    } else if (1 < compression && compression < 4) {
        put16(s, (uint16_t)f.w);
        put16(s, (uint16_t)f.x);
        put16(s, (uint16_t)f.h);
        put16(s, (uint16_t)f.y);
        put16(s, 0);
        put16(s, (uint16_t)flagBpp(f.bpp));
        f.count90 = 4;
        put32(s, 4);
        for (int k = 0; k < 4; k++) put32(s, f.m94[k]);
    }
    return s;
}

// SaveNew N 0x100a7c40: the file's vt 0x40 with +0x44 (+0xc0 bytes), then +0xb0 (+0xa0 bytes) when
// set. a size past the buffer reads the heap
std::string frameSaveNew(const AnnSaveFrame& f) {
    auto d = readBytes(f.data, 0, (int64_t)f.sizeC0, "CFrame::SaveNew 0x100a7c40 (+0xc0 past the data)");
    std::string s(d.begin(), d.end());
    if (f.hasAlpha) {
        auto al = readBytes(f.alpha, 0, (int64_t)f.alphaSize(), "CFrame::SaveNew 0x100a7c40 (+0xa0 past the alpha)");
        s.append(al.begin(), al.end());
    }
    return s;
}

}
