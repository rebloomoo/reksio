#include "objects/misc.h"

#include "engine/dllmisc.h"
#include "engine/engine.h"
#include "engine/game.h"
#include "engine/paths.h"
#include "gfx/wrap32.h"
#include "objects/animo.h"
#include "objects/behaviour.h"
#include "objects/canvasobserver.h"
#include "objects/collections.h"
#include "objects/container.h"
#include "objects/freedgfx.h"
#include "objects/gobjstate.h"
#include "objects/image.h"
#include "objects/sequence.h"
#include "objects/structure.h"
#include "objects/variable.h"
#include "objects/x87_math.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "script/xstring.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <optional>

namespace bloomoo::objects {

// ---- CNVLOADER ------------------------------------------------------------------

// CMC_CNVLoader::CMC_CNVLoader 0x10006d84: named CNVLOADER, made once by the application
CnvLoader::CnvLoader(Container* c, const script::CnvElement* e) : Object(c, e ? e->name : "CNVLOADER", TCnvLoader) {
    if (e) initHandlers(c, e);
}

// CMC_CNVLoader_Runner::run 0x10006555: LOAD 0x1000252c sets the loader's scene to the calling
// container first (vcall +0x34), RELEASE 0x10006915 works in that scene
Value CnvLoader::call(script::Ctx& ctx, const std::string& m, script::Args& a) {
    if (m == "LOAD") {
        if (a.empty()) return {};
        if (!engine::game().cnvLoaderOwnScene) scene_ = ctx.cont ? ctx.cont : container_;
        if (auto f = engine::game().cnvLoaderLoad) f(scene_ ? scene_ : container_, a[0].toStr());
        else cnvLoaderLoad(scene_ ? scene_ : container_, a[0].toStr());
        return {};
    }
    if (m == "RELEASE") {
        if (a.empty()) return {};
        if (auto f = engine::game().cnvLoaderRelease) f(scene_ ? scene_ : container_, a[0].toStr());
        else cnvLoaderRelease(scene_ ? scene_ : container_, a[0].toStr());
        return {};
    }
    return Object::call(ctx, m, a);
}

// ---- FONT -------------------------------------------------------------------------

SimpleFont::SimpleFont(std::shared_ptr<const formats::FntFile> f) : fnt(std::move(f)) {
    if (fnt) bmp = fnt->bmp;
}

SimpleFont::~SimpleFont() { releaseStrip("~CSimpleFont6 0x100cec40 (a copied strip deleted again)"); }

void SimpleFont::copyFields(const SimpleFont& o) {
    fnt = o.fnt;
    bmp = o.bmp;
    family = o.family;
    style = o.style;
    size = o.size;
    defColor = o.defColor;
    color = o.color;
    opacity = o.opacity;
    clip = o.clip;
    depth = o.depth;
    x = o.x;
    y = o.y;
}

void SimpleFont::joinShare(const SimpleFont& o) {
    auto& sh = const_cast<SimpleFont&>(o).share_;
    if (!sh) {
        sh = std::make_shared<StripShare>();
        sh->holders.push_back(const_cast<SimpleFont*>(&o));
    }
    share_ = sh;
    share_->holders.push_back(this);
}

void SimpleFont::releaseStrip(const char* fn) {
    if (!share_) return;
    if (share_->deleted) {
        if (strictMode()) strictCrash(fn);
    } else {
        share_->deleted = true;
    }
    auto& h = share_->holders;
    h.erase(std::remove(h.begin(), h.end(), this), h.end());
    share_.reset();
}

SimpleFont::SimpleFont(const SimpleFont& o) {
    copyFields(o);
    joinShare(o);
}

SimpleFont& SimpleFont::operator=(const SimpleFont& o) {
    if (this == &o) return *this;
    // the old strip and arrays are overwritten, not deleted
    if (share_) {
        auto& h = share_->holders;
        h.erase(std::remove(h.begin(), h.end(), this), h.end());
        share_.reset();
    }
    copyFields(o);
    joinShare(o);
    return *this;
}

int SimpleFont::getLetterWidth(char prev, char cur) const {
    if (fnt) return fnt->getLetterWidth(prev, cur);
    return cur == '~' ? 1 : 0;
}

int SimpleFont::getRealLetterWidth(char c) const {
    if (fnt) return fnt->getRealLetterWidth(c);
    return c == '~' ? 1 : 0;
}

void SimpleFont::setColor(int c) {
    // riu 0x1008fce0: CColor(c) (+0xc the value, +0x10 model 5) to the screen's depth through riwc's GetInBPP
    // (riu 0x10014860 = riwc 0x10018230), the strip filled with its low short
    if (engine::game().fontColorInBpp) c = (int)engine::colorGetInBPPRiwc(engine::DllColor((int32_t)c), depth ? *depth : 16);
    if (share_) {
        // one +0x44 for every holder of a copied strip
        if (share_->deleted && strictMode()) strictCrash("CSimpleFont6::setColor 0x100ce800 (a deleted strip)");
        for (SimpleFont* h : share_->holders) std::fill(h->bmp.px.begin(), h->bmp.px.end(), (uint16_t)c);
    } else {
        std::fill(bmp.px.begin(), bmp.px.end(), (uint16_t)c);
    }
    // riwc 0x100d6d90 fills the pixels only: its CSimpleFont6 has no +0x194
    if (!engine::game().fontClipThroughRedraw) color = c;
}

void SimpleFont::setClippingRect(char c, gfx::Rect r) {
    if (r.x1 - r.x0 != 0 && r.y1 - r.y0 != 0) {
        int i = c ? findLetter(c) : -1;
        int cw = fnt ? fnt->cellWidth() : 0;
        // a letter not in the font reads the left trim before the array; such a letter is
        // never drawn, so the offset does not matter
        int off = i >= 0 ? fnt->glyphX(i) : -cw;
        r.x0 += off;
        r.x1 += off;
    }
    clip = r;
}

// the font's +0x50 is 0, so CGraphicsObject::redraw 0x10001933 hands the clip straight to the
// blitter: x1 == x0 or y1 == y0 is the whole strip, an inverted one draws nothing
void SimpleFont::redraw(gfx::Surface& dst) {
    if (auto f = engine::game().fontRedraw) return f(*this, dst);
    if (bmp.px.empty()) return;
    const gfx::Rect* r = nullptr;
    if (clip.x1 - clip.x0 != 0 && clip.y1 - clip.y0 != 0) {
        if (clip.x1 < clip.x0 || clip.y1 < clip.y0) return;
        r = &clip;
    }
    gfx::blit(dst, bmp, x, y, opacity, r);
}

int SimpleFont::drawLetter(gfx::Surface* dst, int px, int py, char prev, char cur) {
    gfx::Rect saved = clip;
    int w = 0, kern = 0;
    if (cur == ' ') {
        w = getLetterWidth(0, 'l');
    } else if (cur == '~') {
        w = 1;
    } else {
        int p = prev ? findLetter(prev) : -1;
        int c = cur ? findLetter(cur) : -1;
        if (c != -1) {
            w = fnt->glyphWidth(c);
            int sx = fnt->glyphX(c);
            if (p >= 0) kern = fnt->kerning[(size_t)fnt->count() * p + c];
            // SetPosition so the inked part lands at px - kerning
            x = px - sx - kern;
            y = py;
            if (clip.x1 - clip.x0 == 0 || clip.y1 - clip.y0 == 0) {
                clip = {sx, 0, sx + w, height()};
            } else {
                int b = std::min(height(), clip.y1);
                int rr = std::min(sx + w, clip.x1 + 1);
                int l = std::max(sx, clip.x0);
                int t = clip.y0 < 0 ? 0 : clip.y0;
                clip = {l, t, rr, b};
            }
            if (dst) redraw(*dst);
            clip = saved;
        }
    }
    return w - kern + 2;
}

FontCollection::~FontCollection() {
    if (fonts.v.use_count() > 1 || *fonts.deleted) {
        if (*fonts.deleted) {
            if (strictMode()) strictCrash("~CFontCollection 0x100b3ce0 (the shared fonts deleted again)");
        } else {
            *fonts.deleted = true;
        }
    }
}

void FontCollection::addFont(std::unique_ptr<SimpleFont> f) {
    if (!base) base = f.get();
    fonts.push_back(std::move(f));
}

// a null font in the list (only risp's unit collection, editbox_risp.cpp, can hold one: the unit had no object of a
// child's name) is a call through null in the dll
static bool nullFont(const std::unique_ptr<SimpleFont>& f, const char* fn) {
    if (f) return false;
    if (strictMode()) strictCrash(fn);
    return true;
}

SimpleFont* FontCollection::get(const std::string& fam, const std::string& sty, int sz) const {
    for (auto& f : fonts) {
        if (nullFont(f, "CFontCollection::get risp 0x1001cd70 (a null font of the unit's collection)")) continue;
        if (script::equalsIgnoreCase(f->family, fam) && script::equalsIgnoreCase(f->style, sty) && f->size == sz)
            return f.get();
    }
    return nullptr;
}

// setColor 0x10004863 / SetOpacity 0x1000583f: every font, not the collection's own field
void FontCollection::setColor(int c) {
    for (auto& f : fonts)
        if (!nullFont(f, "CFontCollection::setColor (a null font of risp's unit collection)")) f->setColor(c);
}

void FontCollection::setOpacity(uint8_t o) {
    for (auto& f : fonts)
        if (!nullFont(f, "CFontCollection::SetOpacity (a null font of risp's unit collection)")) f->opacity = o;
}

// CSimpleFont6::Load(CXString) N 0x100cdb90: the file read, then the strip converted to the
// window's depth (+0x24 +0x70 +0x48); a file that does not open leaves every field 0
std::shared_ptr<const formats::FntFile> loadFontFile(Container* c, const std::string& name) {
    auto data = platform::vfs().read(engine::resolveFile(name, c ? c->fileDir() : ""));
    auto* en = c ? c->engine() : nullptr;
    int depth = en ? en->canvas().bpp : 16;
    if (data)
        if (auto f = formats::loadFnt(*data, depth)) return std::make_shared<formats::FntFile>(std::move(*f));
    return nullptr;
}

// CSimpleFont6(window, element) N 0x100ce9e0 = W 0x100cea60: the fields cleared, +0x190 0xffff
// (+0x194 is not written: uninitialised, 0 here), FILENAME loaded when it is not empty, then
// FAMILY, STYLE and SIZE (getPropertyIntValue). no script element makes one
std::unique_ptr<SimpleFont> SimpleFont::fromElement(Container* c, const script::CnvElement* e) {
    std::string file = e ? e->get("FILENAME") : "";
    auto sf = std::make_unique<SimpleFont>(file.empty() ? nullptr : loadFontFile(c, file));
    if (e) {
        sf->family = e->get("FAMILY");
        sf->style = e->get("STYLE");
        sf->size = e->getInt("SIZE");
    }
    return sf;
}

namespace {

// a byte of a frame's or the strip's buffer the dll reads or writes without a bound
template <class T>
T* cell(std::vector<T>& v, long long i, const char* fn) {
    if (i < 0 || i >= (long long)v.size()) {
        if (strictMode()) strictCrash(fn);
        return nullptr;
    }
    return &v[(size_t)i];
}
template <class T>
T at(const std::vector<T>& v, long long i, const char* fn) {
    if (i < 0 || i >= (long long)v.size()) {
        if (strictMode()) strictCrash(fn);
        return T{};
    }
    return v[(size_t)i];
}

}  // namespace

// getLeftOffset N 0x100cdd40: alpha = +0xb0; columns c from 0 while c < Width (vt 0xc4): a row r
// (r < Height, vt 0xc8) with alpha[Width * r + c] != 0 ends it (c = Width, then c + 1 >= Width),
// a column without one counts. Width < 1: 0. no alpha (+0xb0 null) reads through null
int SimpleFont::getLeftOffset(const formats::Bitmap& f) {
    const char* fn = "CSimpleFont6::getLeftOffset 0x100cdd40 (outside the alpha)";
    int n = 0;
    if (f.w < 1) return 0;
    for (int c = 0; c < f.w; c++) {
        for (int r = 0; r < f.h; r++)
            if (at(f.alpha, (long long)f.w * r + c, fn) != 0) return n;
        n++;
    }
    return n;
}

// getRightOffset N 0x100cde10: the same from c = Width - 1 down to 0 (c < 0 at once: 0)
int SimpleFont::getRightOffset(const formats::Bitmap& f) {
    const char* fn = "CSimpleFont6::getRightOffset 0x100cde10 (outside the alpha)";
    int n = 0;
    for (int c = f.w - 1; c >= 0; c--) {
        for (int r = 0; r < f.h; r++)
            if (at(f.alpha, (long long)f.w * r + c, fn) != 0) return n;
        n++;
    }
    return n;
}

// getKerning N 0x100ce2a0 (lst): w = fa's Width (vt 0xc4, read twice, the second the count), a
// new int[w] (w * 4 with the SETO overflow mask). col runs from w - right[a] - 1 down to left[a]
// (both signed bytes, read anew each step); per col, rows r < w (the width again, not a height):
// p[r] = (fa.alpha[col + r * w] > 0x14) + 2 * (fb.alpha[left[b] + r * w] > 0x14), fb indexed with
// fa's width, both unsigned bytes. then over r < w with prev from 0: p[r] == 3 ends with the count
// as it is, prev 1 then 2 or prev 2 then 1 ends with the count + 1; a col with neither counts.
// the array is deleted on every way out
int SimpleFont::getKerning(int a, const formats::Bitmap& fa, int b, const formats::Bitmap& fb,
                           const std::vector<int8_t>& left, const std::vector<int8_t>& right) {
    const char* fn = "CSimpleFont6::getKerning 0x100ce2a0 (outside a buffer)";
    const int w = fa.w;
    if (w < 0) {
        // new[] of a size above 2 GB (the overflow mask or w * 4) throws
        if (strictMode()) strictCrash("CSimpleFont6::getKerning 0x100ce2a0 (operator new[])");
        return 0;
    }
    std::vector<int> p((size_t)w);
    int count = 0;
    int col = w - at(right, a, fn) - 1;
    // riwc 0x100d68e0 (listing 0x100d6958..0x100d6985): p[r] = 0, then 3 when a's pixel is above 0x14; fb is
    // never read. so any opaque pixel of the column ends it, a clear column counts. unreachable in riwc: only
    // create 0x100d5d80 calls it (0x100d6328), and nothing reaches create
    const bool oneFrame = engine::game().fontKerningOneFrame;
    while (col >= at(left, a, fn)) {
        for (int r = 0; r < w && oneFrame; r++) {
            p[(size_t)r] = 0;
            if (at(fa.alpha, (long long)col + (long long)r * w, fn) > 0x14) p[(size_t)r] = 3;
        }
        for (int r = 0; r < w && !oneFrame; r++) {
            uint8_t va = at(fa.alpha, (long long)col + (long long)r * w, fn);
            uint8_t vb = at(fb.alpha, (long long)at(left, b, fn) + (long long)r * w, fn);
            p[(size_t)r] = 0;
            if (va > 0x14) p[(size_t)r] = 1;
            if (vb > 0x14) p[(size_t)r] += 2;
        }
        int prev = 0;
        for (int r = 0; r < w; r++) {
            int v = p[(size_t)r];
            if (v == 3) return count;
            if ((prev == 1 && v == 2) || (prev == 2 && v == 1)) return count + 1;
            prev = v;
        }
        count++;
        col--;
    }
    return count;
}

// create N 0x100ced00 (lst): new CAnimo(window +0x24, ann) (0x1000739c -> N 0x100af030: in the
// animation manager, Load of the file; it is never deleted, here it stays with the font). a
// CFile on the stack; vt 0x118 flush (the four arrays, CGraphicsObject::Flush; +0x168, the letter
// count, is not touched and nothing below sets it); +0x48 = 16; +0x38 = GetNOF (vt 0x118, +0x210)
// * the animo's Width (+0x38), +0x3c = its Height; CAnimo::Convert(16) (the port's frames are 565
// already, what it leaves). +0x44 = new[GetPixelSize (2) * n * Height * Width], +0xb0 =
// new[n * Height * Width], +0x164 = new[n], both strips zeroed (Width * Height of the font);
// +0x158 = new[n * n] zeroed, +0x15c, +0x160 = new[n] each. per frame i < n: the letter is the
// first byte of event GetEventNo(0)'s frame record i's name (+0x1e0[0][i], its +0, read without a
// check); f = GetFrame(i), its buffer (vt 0x4c, +0x44) and alpha (+0xb0); row = f.Width * (the
// FONT's Height - 1): the pixels and alpha of [0, f.Width) and [row, row + f.Width) zeroed (the
// pixels as f.Width * 2 bytes); for r from 1 while r < f.Height: pixel and alpha f.Width * r and
// f.Width * r - 1 zeroed (a pixel as its two bytes); left[i] = getLeftOffset(f), right[i] =
// getRightOffset(f); for r < f.Height: f.Width pixels and alpha bytes from (the ANIMO's Width) * r
// of f to font.Width * r + the animo's Width * i. then kerning[n * a + b] = -(getKerning(a,
// GetFrame(a), b, GetFrame(b)) - 1) as a byte for every a, b < n. CFile::Open(window, fnt, 0x12,
// "wb") 0x100f6600; 0 (opened): the header "FNT", 0, Width, Height, +0x48, n (0x14 bytes),
// letters (n), kerning (n * n), left (n), right (n), the pixels (Width * Height * 2), the alpha
// (Width * Height); Close. the two strings freed. the port writes through its storage (the save
// folder, never a shipped file)
void SimpleFont::create(Container* c, const std::string& ann, const std::string& fntName) {
    const char* fn = "CSimpleFont6::create 0x100ced00 (outside a buffer)";
    auto an = std::make_shared<Animo>(c, nullptr);
    // vt 0x118 flush, after the CAnimo is made
    releaseStrip("CSimpleFont6::create 0x100ced00 (flush deletes a copied strip again)");
    an->loadFile(ann, true);
    createdAnimos_.push_back(an);
    const int oldCount = fnt ? fnt->count() : 0;
    const int n = an->numImages();
    const int aw = an->imageW(), ah = an->imageH();
    auto f = std::make_shared<formats::FntFile>();
    f->bpp = 16;
    f->w = n * aw;
    f->h = ah;
    const long long px = (long long)f->w * f->h;
    if (n < 0 || px < 0 || px > 0x4000000) {
        if (strictMode()) strictCrash("CSimpleFont6::create 0x100ced00 (operator new[])");
        return;
    }
    f->bmp.w = f->w;
    f->bmp.h = f->h;
    f->bmp.px.assign((size_t)px, 0);
    f->bmp.alpha.assign((size_t)px, 0);
    f->letters.assign((size_t)n, '\0');
    f->kerning.assign((size_t)n * n, 0);
    f->left.assign((size_t)n, 0);
    f->right.assign((size_t)n, 0);
    for (int i = 0; i < n; i++) {
        const formats::AnnFrameRef* rec = an->frameRecord(0, i);
        if (!rec || !rec->namePtr) {
            if (strictMode()) strictCrash("CSimpleFont6::create 0x100ced00 (the frame record's name through null)");
        } else {
            f->letters[(size_t)i] = rec->name.empty() ? '\0' : rec->name[0];
        }
        formats::Bitmap* fr = an->writableImage(i);
        if (!fr) continue;
        if (fr->alpha.empty() && strictMode())
            strictCrash("CSimpleFont6::create 0x100ced00 (a frame without alpha: +0xb0 null)");
        const int fw = fr->w, fh = fr->h;
        const long long row = (long long)fw * (ah - 1);
        for (int k = 0; k < fw; k++) {
            if (auto* p = cell(fr->px, k, fn)) *p = 0;
            if (auto* p = cell(fr->px, row + k, fn)) *p = 0;
        }
        for (int k = 0; k < fw; k++) {
            if (auto* p = cell(fr->alpha, k, fn)) *p = 0;
            if (auto* p = cell(fr->alpha, row + k, fn)) *p = 0;
        }
        for (int r = 1; r < fh; r++) {
            long long e = (long long)fw * r - 1;
            if (auto* p = cell(fr->px, (long long)fw * r, fn)) *p = 0;
            if (auto* p = cell(fr->px, e, fn)) *p = 0;
            if (auto* p = cell(fr->alpha, (long long)fw * r, fn)) *p = 0;
            if (auto* p = cell(fr->alpha, e, fn)) *p = 0;
        }
        f->left[(size_t)i] = (int8_t)getLeftOffset(*fr);
        f->right[(size_t)i] = (int8_t)getRightOffset(*fr);
        for (int r = 0; r < fh; r++) {
            long long src = (long long)aw * r, dst = (long long)f->w * r + (long long)aw * i;
            for (int k = 0; k < fw; k++) {
                if (auto* p = cell(f->bmp.px, dst + k, fn)) *p = at(fr->px, src + k, fn);
                if (auto* p = cell(f->bmp.alpha, dst + k, fn)) *p = at(fr->alpha, src + k, fn);
            }
        }
    }
    for (int a = 0; a < n; a++)
        for (int b = 0; b < n; b++) {
            const formats::Bitmap* fa = an->writableImage(a);
            const formats::Bitmap* fb = an->writableImage(b);
            int k = getKerning(a, *fa, b, *fb, f->left, f->right);
            f->kerning[(size_t)n * a + b] = (int8_t)(uint8_t)(-(k - 1));
        }
    std::string d = "FNT";
    d += '\0';
    auto i32 = [&](int v) {
        for (int k = 0; k < 4; k++) d += (char)((v >> (8 * k)) & 0xff);
    };
    i32(f->w);
    i32(f->h);
    i32(f->bpp);
    i32(n);
    d += f->letters;
    d.append((const char*)f->kerning.data(), f->kerning.size());
    d.append((const char*)f->left.data(), f->left.size());
    d.append((const char*)f->right.data(), f->right.size());
    for (uint16_t v : f->bmp.px) {
        d += (char)(v & 0xff);
        d += (char)(v >> 8);
    }
    d.append((const char*)f->bmp.alpha.data(), f->bmp.alpha.size());
    platform::vfs().write(engine::resolveFile(fntName, c ? c->fileDir() : ""), d);
    // +0x168 kept: a count above the new arrays reads the heap past them (zeros here)
    if (oldCount != n) {
        f->countOverride = oldCount;
        if (oldCount > n) {
            f->letters.resize((size_t)oldCount, '\0');
            f->left.resize((size_t)oldCount, 0);
            f->right.resize((size_t)oldCount, 0);
            f->kerning.resize((size_t)oldCount * oldCount, 0);
        }
    }
    bmp = f->bmp;
    fnt = std::move(f);
}

// the DEF_ name splits on '_': DEF, family, style, size; the font is added even when its file
// does not load (an empty strip then)
Font::Font(Container* c, const script::CnvElement* e) : Object(c, e ? e->name : "", TFont) {
    fonts = std::make_shared<FontCollection>();
    if (!e) return;
    for (auto& p : e->props) {
        if (!script::startsWith(p.name, "DEF_")) continue;
        auto t = script::tokenize(p.name, "_");
        auto sf = std::make_unique<SimpleFont>(loadFontFile(c, p.value));
        if (auto* en = c ? c->engine() : nullptr) sf->depth = &en->canvas().bpp;
        sf->family = t.size() > 1 ? t[1] : "";
        sf->style = t.size() > 2 ? t[2] : "";
        sf->size = t.size() > 3 ? script::toNumber(t[3]) : 0;
        fonts->addFont(std::move(sf));
    }
    initHandlers(c, e);
}

// storing: the +0x4c list's count, then family, style and size of each. loading: the count
// (an int on the stack, read with operator>> 0x10007243), a new CFontCollection(window) into
// +0x48 and a new list into +0x4c (the old ones are left, texts keep theirs), then per entry a
// CSimpleFont6(window) 0x100cd790 with no file, its family, style and size read and set, added
// to both. a count past the end of the archive is whatever the stack held: strict stop, 0 here
void Font::serialize(XArchive& ar) {
    if (ar.storing) {
        ar.putInt((int32_t)fonts->fonts.size());
        for (auto& f : fonts->fonts) {
            ar.putString(f->family);
            ar.putString(f->style);
            ar.putInt(f->size);
        }
        return;
    }
    if (ar.data.size() < ar.pos + 4 && strictMode())
        strictCrash("CMC_Font::serialize 0x1005e5b0 (count past the end: uninitialised)");
    int32_t n = 0;
    ar.getInt(n);
    // each entry is at least 12 bytes; more entries than that read past the end (fread writes
    // nothing, the locals keep what they held)
    size_t left = ar.data.size() > ar.pos ? ar.data.size() - ar.pos : 0;
    if (n > 0 && (size_t)n > left / 12) {
        if (strictMode()) strictCrash("CMC_Font::serialize 0x1005e5b0 (entries past the end)");
        n = (int32_t)(left / 12);
    }
    auto coll = std::make_shared<FontCollection>();
    for (int32_t i = 0; i < n; i++) {
        auto sf = std::make_unique<SimpleFont>(nullptr);
        ar.getString(sf->family);
        ar.getString(sf->style);
        int32_t sz = 0;
        ar.getInt(sz);
        sf->size = sz;
        coll->addFont(std::move(sf));
    }
    fonts = std::move(coll);
}

int packColor(int r, int g, int b) {
    return (int)(int16_t)((((r >> 3) << 6) | ((g >> 2) & 0x3f)) << 5) | ((b >> 3) & 0x1f);
}

int packColor15(int r, int g, int b) {
    return (int)(int16_t)(((((r >> 3) & 0x1f) << 5) | ((g >> 3) & 0x1f)) << 5) | ((b >> 3) & 0x1f);
}

// CMC_Font_Runner::run 0x100042c8
Value Font::call(script::Ctx& ctx, const std::string& m, script::Args& a) {
    if (auto own = engine::game().fontRunner)
        if (Value r; own(*this, ctx, m, a, r)) return r;
    auto argInt = [&](size_t i) { return i < a.size() ? a[i].toInt() : 0; };
    auto argStr = [&](size_t i) { return i < a.size() ? a[i].toStr() : std::string(); };
    // setColor 0x10002f22: the default colour (+0x190) of the collection and of every font,
    // texts pick it up at their next setFont
    // N 0x1005e910 / W 0x1005ed90: the window depth (+0x5c +0x70 +0x48) 15 packs 555, else 565;
    // the CWindow::Invalidate after it is the whole screen, which is drawn every frame here
    if (m == "SETCOLOR") {
        auto* en = container_ ? container_->engine() : nullptr;
        bool b15 = en && en->canvas().bpp == 15;
        // getParameterInteger 0, 1, 2 (rikn 0x1005e932.., riwc 0x10074311.., ric 0x1006f341..)
        const int r = argInt(0), g = argInt(1), bl = argInt(2);
        int c = b15 ? packColor15(r, g, bl) : packColor(r, g, bl);
        fonts->defColor = c;
        for (auto& f : fonts->fonts) f->defColor = c;
        return {};
    }
    // setStyle 0x10007162 calls CSimpleFont6::setFamily and setFamily 0x1000318e setStyle, both
    // on the collection itself, which nothing reads
    if (m == "SETSTYLE") return fonts->family = argStr(0), Value{};
    if (m == "SETFAMILY") return fonts->style = argStr(0), Value{};
    // setSize 0x100030bc
    if (m == "SETSIZE") return fonts->size = argInt(0), Value{};
    // GETHEIGHT is case 5, which run has no case for: CMC_Runner::run 0x10001e79 default, null
    if (m == "GETHEIGHT") return {};
    return Object::call(ctx, m, a);
}

// ---- TEXT ---------------------------------------------------------------------------

// CMElement::getPropertyRectValue N 0x100da1c0: a missing property is the zero rect, else
// CMProperty::getRectValue N 0x100dc1e0: toVector (", \n\r", into a CXArray of 101 zeroed slots)
// and toNumber of elements 0..3 with no size check; a missing element is a null CXString, read
// through (toNumber 0x10005dad: atoi of +0xc). guarded: 0 for it
gfx::Rect propertyRect(const script::CnvElement* e, const std::string& key) {
    if (!e->has(key)) return {};
    auto p = script::tokenize(e->get(key), ", \n\r");
    if (p.size() < 4 && !guardsOn()) strictCrash("CMProperty::getRectValue 0x100dc1e0 (fewer than 4 values)");
    auto at = [&](size_t i) { return i < p.size() ? script::toNumber(p[i]) : 0; };
    return {at(0), at(1), at(2), at(3)};
}

int resolveJustify(const std::string& s) {
    if (auto f = engine::game().resolveJustify) return f(s);
    if (s == "LEFT") return JLeft;
    if (s == "RIGHT") return JRight;
    if (s == "TOP") return JTop;
    if (s == "BOTTOM") return JBottom;
    return JCenter;
}

gfx::Rect commonRect(const gfx::Rect& a, const gfx::Rect& b) {
    gfx::Rect r{std::max(a.x0, b.x0), std::max(a.y0, b.y0), std::min(a.x1, b.x1), std::min(a.y1, b.y1)};
    if (r.x1 < r.x0 || r.y1 < r.y0) return {};
    return r;
}

static bool sameRect(const gfx::Rect& a, const gfx::Rect& b) {
    return a.x0 == b.x0 && a.y0 == b.y0 && a.x1 == b.x1 && a.y1 == b.y1;
}

// a tag without its '>' sends the dll round the string forever
std::string removeTag(const std::string& s, const std::string& tag) {
    std::string out;
    int n = (int)s.size();
    for (int i = 0; i < n; i++) {
        if (s[i] != '<') {
            out += s[i];
            continue;
        }
        if (script::midRange(s, i + 1, std::min(i + 1 + (int)tag.size(), n)) != tag) {
            out += '<';
            continue;
        }
        size_t gt = s.find('>', i);
        if (gt == std::string::npos) {
            if (!guardsOn())
                for (volatile bool spin = true; spin;) {
                }
            break;
        }
        i = (int)gt;
    }
    return out;
}

std::string colouredText(std::string s, int color) {
    if (script::startsWith(s, "<COLOR")) s = removeTag(s, "COLOR");
    if (color != 0) s = "<COLOR" + script::intToString(color) + ">" + s + "<COLOR>";
    return s;
}

// CText6::convTab 0x10003396: a tab is 8 spaces
static std::string convTab(const std::string& s) {
    std::string out;
    for (char ch : s) {
        if (ch == '\t') out.append(8, ' ');
        else out += ch;
    }
    return out;
}

// CText6::checkCode 0x10002635
static bool checkCode(const std::string& t) {
    for (const char* c : {"I", "B", "LS", "US", "U"})
        if (script::equalsIgnoreCase(t, c)) return true;
    return false;
}

HtWord* TextLine::word(int i) const {
    static HtWord scratch;
    if (!ht || i < 0 || i >= (int)ht->words.size()) {
        scratch = HtWord{};
        return &scratch;
    }
    return &ht->words[(size_t)i];
}

SimpleFont* TextLine::addCode(int mode, const std::string& s, SimpleFont* f) {
    TextCode c;
    c.mode = mode;
    if (mode == 2) {
        if (s.empty()) return f;
        c.text = s;
        codes.push_back(c);
        return f;
    }
    if (mode == 1) {
        // a style tag toggles between that style and STANDARD of the current font's family/size
        static const char* kStyles[][2] = {
            {"I", "ITALIC"}, {"B", "BOLD"}, {"LS", "LSTRIKE"}, {"US", "USTRIKE"}, {"U", "UNDERLINE"}};
        SimpleFont* nf = f;
        for (auto& st : kStyles) {
            if (!script::equalsIgnoreCase(s, st[0])) continue;
            if (!f) {
                // the font a failed lookup returned: getStyle through null
                if (!guardsOn()) strictCrash("CText6::addCode 0x100d0ec0");
                return f;
            }
            nf = coll()->get(f->family, script::equalsIgnoreCase(f->style, st[1]) ? "STANDARD" : st[1], f->size);
            break;
        }
        // no such font: the dll returns null and adds nothing
        if (!nf) return guardsOn() ? f : nullptr;
        c.font = nf;
        c.text = "<" + s + ">";
        codes.push_back(c);
        return nf;
    }
    // CTextFormatCode(bpp, mode, text) 0x10003422 (N 0x100d2ef0 = W 0x100d2f70), the bpp from
    // the window (lst 0x100d14e0: this +0x24, +0x70, +0x48)
    if (mode == 5) {
        auto t = script::tokenize(s, ",");
        if (t.size() > 1) {
            c.width = script::toNumber(t[1]);
            // riu 0x1009c7eb: FILD, FMUL 0.5, _ftol
            if (engine::game().textEditCodeHalfWidth) c.width = x87::ftol((double)c.width * 0.5);
        }
        if (t.size() > 2) c.name = t[2];
        if (t.size() > 3) c.text = t[3];
    } else if (mode == 6) {
        // riu 0x1009c650: +0x10 = toNumber of the text, whatever it holds
        if (engine::game().textColorCodeNumber || s.find(',') == std::string::npos) {
            c.color = script::toNumber(s);
        } else {
            auto t = script::tokenize(s, ",");
            auto tok = [&](size_t i) { return i < t.size() ? script::toNumber(t[i]) : 0; };
            // three nextToken with no hasMoreTokens check: an exhausted tokenizer gives a
            // CXString of a null pointer, "" (CXString(char*) 0x10003841), so 0
            c.color = windowDepth() == 15 ? packColor15(tok(0), tok(1), tok(2)) : packColor(tok(0), tok(1), tok(2));
        }
    }
    codes.push_back(c);
    return f;
}

void TextLine::parseText() {
    // the dll asks the font first: no font is a call through null. a single font
    // (isMultifont 0) parses nothing: the codes stay as they were (N 0x100d25a0)
    if (!font || !font->isMultifont()) return;
    codes.clear();
    SimpleFont* f = coll()->base;
    std::string acc;
    int n = (int)text.size();
    for (int i = 0; i < n; i++) {
        char c = text[i];
        if (c == '\t') {
            acc += c;
            addCode(3, "", nullptr);
        } else if (c == '\r' || (c == '|' && !engine::game().textPipeIsLetter)) {
            if (!acc.empty() && acc[0] != '\r') addCode(2, acc, nullptr);
            acc.clear();
            addCode(4, "", nullptr);
        } else if (c == '<') {
            int j = i;
            char ch = 0;
            do {
                ch = j + 1 < n ? text[j + 1] : 0;
                j++;
                if (ch == '>' || ch == '<') break;
            } while (j < n);
            if (j >= n) {
                // no closing bracket: the rest is text
                addCode(2, acc + script::midRange(text, i, j), nullptr);
                acc.clear();
                i = j;
            } else if (ch == '>') {
                std::string tag = script::midRange(text, i + 1, j);
                if (checkCode(tag)) {
                    addCode(2, acc, nullptr);
                    f = addCode(1, tag, f);
                } else if (script::startsWith(tag, "E,")) {
                    addCode(2, acc, nullptr);
                    addCode(5, tag, nullptr);
                } else if (script::startsWith(tag, "COLOR")) {
                    addCode(2, acc, nullptr);
                    addCode(6, script::fromIndex(tag, 5), nullptr);
                } else {
                    // an unknown tag: the '<' is dropped, the rest reads as text
                    continue;
                }
                acc.clear();
                i = j;
            } else {
                // "<...<": text up to the second '<', which is skipped
                addCode(2, acc + script::midRange(text, i, j), nullptr);
                acc.clear();
                i = j;
            }
        } else if (c != '\n') {
            acc += c;
        }
    }
    addCode(2, acc, nullptr);
}

int TextLine::lengthOf(const SimpleFont* f, const std::string& s) {
    if (!f) return 0;
    int w = 0;
    for (size_t k = 0; k < s.size(); k++) w += f->getLetterWidth(k ? s[k - 1] : 0, s[k]) + 2;
    return w;
}

int TextLine::lineLength() const {
    if (!font) return 0;
    // a single font: getLength(font, text) over the whole text (N 0x100d23f0)
    if (!font->isMultifont()) return lengthOf(font.get(), text);
    const SimpleFont* f = coll()->base;
    int w = 0;
    for (auto& c : codes) {
        if (c.mode == 2) w += lengthOf(f, c.text);
        else if (c.mode == 1) f = c.font;
    }
    return w;
}

int TextLine::countWords() const {
    int n = 0;
    for (auto& c : codes)
        if (c.mode == 2) n += script::countChar(c.text, ' ') + 1;
    return n;
}

// a justification that does not belong to the axis leaves that coordinate alone
void TextLine::layout(int w, int h) {
    if (hjust == JLeft) posX = rect.x0;
    else if (hjust == JRight) posX = rect.x1 - w;
    else if (hjust == JCenter) posX = (rect.x1 - rect.x0 - w) / 2 + rect.x0;
    if (vjust == JCenter) posY = (rect.y1 - rect.y0 - h) / 2 + rect.y0;
    else if (vjust == JTop) posY = rect.y0;
    else if (vjust == JBottom) posY = rect.y1 - h;
}

// a justify rect with a size is moved and justified again (Invalidate around it); else
// CGraphicsObject::Move 0x1000555b: the position moved, the old and new box invalidated
void TextLine::move(int dx, int dy) {
    if (rect.x1 - rect.x0 != 0 && rect.y1 - rect.y0 != 0) {
        setJustify({rect.x0 + dx, rect.y0 + dy, rect.x1 + dx, rect.y1 + dy}, hjust, vjust);
        return;
    }
    posX += dx;
    posY += dy;
}

void TextLine::setJustify(const gfx::Rect& r, int hj, int vj) {
    rect = r;
    hjust = hj;
    vjust = vj;
    layout(width, height);
}

// N 0x100d2b40: +0x194 = the font's +0x190 with no null check
void TextLine::setFont(std::shared_ptr<SimpleFont> f) {
    font = std::move(f);
    if (!font) {
        if (!guardsOn()) strictCrash("CText6::setFont 0x100d2b40 (null font)");
        return;
    }
    colorRaw = font->defColor;
    if (!text.empty()) {
        width = lineLength();
        height = font->height();
        parseText();
        setJustify(rect, hjust, vjust);
    }
}

void TextLine::setText(const std::string& s) {
    // riu 0x10099680: convTab only, no colour wrap (its CText6 has no colour field)
    text = engine::game().textNoColor ? convTab(s) : colouredText(convTab(s), colorRaw);
    parseText();
    if (font) {
        width = lineLength();
        height = font->height();
        setJustify(rect, hjust, vjust);
    }
    // riwc 0x100e0ef0 ends here: its CText6 has no hypertext members
    if (engine::game().textNoHypertext) return;
    // +0x198 is always 1 (the constructor ignores its hypertext flag): fresh word info, the x
    // ranges are uninitialised memory in the dll until the next Redraw
    ht = std::make_shared<HtInfo>();
    ht->words.resize((size_t)countWords());
    htDirty = true;
}

void TextLine::setColor(int c) {
    if (colorRaw == c) return;
    colorRaw = c;
    setText(colouredText(text, c));
}

gfx::Rect TextLine::bbox(int dw, int dh) const {
    gfx::Rect b{posX, posY, posX + width, posY + height};
    if (b.x0 < 0) b.x0 = 0;
    if (posY < 0) b.y0 = 0;
    if (dw >= 0) {
        if (dw < b.x1) b.x1 = dw;
        if (dh < height + posY) b.y1 = dh;
    }
    if (clip.x1 != clip.x0 && clip.y1 != clip.y0)
        b = commonRect(b, {clip.x0 + posX, clip.y0 + posY, clip.x1 + posX, clip.y1 + posY});
    return b;
}

void TextLine::redraw(gfx::Surface* dst) {
    if (auto f = engine::game().textRedraw) return f(*this, dst);
    if (!font) {
        htDirty = false;
        return;
    }
    int saved = font->color;
    if (htDirty && ht) {
        ht->y0 = posY;
        ht->y1 = font->height() + posY;
        ht->rowSet = true;
    }
    font->setOpacity(opacity);
    int x = posX;
    if (!font->isMultifont()) {
        // N 0x100d0a39: SetDestiny on the font, then every letter of the text with no clip and
        // no word ranges, drawLetter's advance plus 2 more
        for (size_t k = 0; k < text.size(); k++) {
            char prev = k ? text[k - 1] : 0;
            x += font->drawLetter(dst, x, posY, prev, text[k]) + 2;
        }
        font->setOpacity(0xff);
        font->setColor(saved);
        htDirty = false;
        return;
    }
    SimpleFont* f = coll()->base;
    int wi = 0;
    bool clipped = clip.x1 - clip.x0 != 0 && clip.y1 - clip.y0 != 0;
    for (auto& c : codes) {
        if (c.mode == 1) {
            f = c.font;
            continue;
        }
        if (c.mode == 6) {
            if (c.color != 0 && f) f->setColor(c.color);
            continue;
        }
        if (c.mode != 2 || !f) continue;
        const std::string& s = c.text;
        // a word colour swaps the font colour, the one it replaced comes back after the word
        int keep = 0x10000;
        if (word(wi)->color != 0x10000) {
            keep = f->color;
            f->setColor(word(wi)->color);
        }
        setX0(wi, x);
        for (size_t k = 0; k < s.size(); k++) {
            char prev = k ? s[k - 1] : 0;
            if (s[k] == ' ') {
                setX1(wi, x - 1);
                wi++;
                setX0(wi, x);
                int wc = word(wi)->color;
                if (wc != 0x10000) {
                    if (keep == 0x10000) keep = f->color;
                    f->setColor(wc);
                } else if (keep != 0x10000) {
                    f->setColor(keep);
                    keep = 0x10000;
                }
            }
            if (!clipped) {
                x += f->drawLetter(dst, x, posY, prev, s[k]);
                continue;
            }
            int lx = x - posX;
            gfx::Rect lr{lx, 0, lx + f->getRealLetterWidth(s[k]), height};
            gfx::Rect cr = commonRect(lr, clip);
            if (cr.x1 - cr.x0 == 0 || cr.y1 - cr.y0 == 0) {
                x += f->getLetterWidth(prev, s[k]) + 2;
                continue;
            }
            if (!sameRect(cr, lr)) {
                cr.x0 -= lx;
                cr.x1 -= lx;
                f->setClippingRect(s[k], cr);
            }
            x += f->drawLetter(dst, x, posY, prev, s[k]);
            f->clip = {};
        }
        setX1(wi, x - 1);
    }
    setX1(wi, x);
    font->setOpacity(0xff);
    font->setColor(saved);
    htDirty = false;
}

// a word x range before any Redraw is uninitialised memory in the dll
static int initRead(int v, bool set, const char* where) {
    if (!set && strictMode()) strictCrash(where);
    return v;
}

void TextLine::setX0(int i, int x) {
    HtWord* w = word(i);
    w->x0 = x;
    w->x0Set = true;
}

void TextLine::setX1(int i, int x) {
    HtWord* w = word(i);
    w->x1 = x;
    w->x1Set = true;
}

// CText6::getWordAtXY N 0x100d1df0
int TextLine::lineWordAtXY(int x) const {
    if (!ht) return -1;
    for (size_t k = 0; k < ht->words.size(); k++) {
        const HtWord& w = ht->words[k];
        if (initRead(w.x0, w.x0Set, "CText6::getWordAtXY 0x100d1df0 (uninitialised word)") <= x &&
            x <= initRead(w.x1, w.x1Set, "CText6::getWordAtXY 0x100d1df0 (uninitialised word)"))
            return (int)k;
    }
    return -1;
}

std::string TextLine::lineWordAt(int i) const {
    int counter = 0;
    for (auto& c : codes) {
        if (c.mode != 2) continue;
        const std::string& s = c.text;
        int pos = 0;
        do {
            if (counter >= i) break;
            pos = (int)s.find(' ', (size_t)pos);
            counter++;
            if (pos >= 0) pos++;
        } while (pos != -1);
        if (counter != i) continue;
        // ran off the code's end (N 0x100d1e40 = W 0x100d1ec0): Find(' ', -1) 0x1000716c starts on
        // the byte before the buffer, then Mid(-1, j) or Right(-1) 0x100fd3e0 (CXString(ptr - 1))
        // take it and the text after; guarded as if that byte were 0 (""), strict stop
        if (pos < 0) {
            if (!guardsOn()) strictCrash("CText6::getWordAt 0x100d1e40 (the byte before the text)");
            return "";
        }
        size_t e = s.find(' ', (size_t)pos);
        return e == std::string::npos ? script::fromIndex(s, pos) : script::midRange(s, pos, (int)e);
    }
    return "";
}

int TextLine::lineWordPosX(int i) const {
    if (i == -1) return -1;
    return initRead(word(i)->x0, word(i)->x0Set, "CText6::getWordPosition 0x100d2030 (uninitialised word)") + posX;
}

int TextLine::lineWordWidth(int i) const {
    if (i == -1) return 0;
    const char* w = "CText6::getWordWidth 0x100d2080 (uninitialised word)";
    return initRead(word(i)->x1, word(i)->x1Set, w) - initRead(word(i)->x0, word(i)->x0Set, w);
}

// the loop only ends on a match: a word that is not in this line spins forever
int TextLine::lineSearch(const std::string& w, int start) const {
    int counter = ht ? ht->first : 0;
    for (auto& c : codes) {
        if (c.mode != 2) continue;
        auto toks = script::tokenize(c.text, " \n\t");
        size_t k = 0;
        do {
            std::string t = k < toks.size() ? toks[k] : std::string();
            k++;
            if (t == w && counter >= start) return counter;
            counter++;
            if (k > toks.size() && guardsOn()) break;
        } while (!w.empty());
    }
    return -1;
}

void TextLine::lineSetWordColor(int i, int c) {
    if (i != -1) word(i)->color = c;
}

// CMC_Text::CMC_Text 0x10002833: a missing HJUSTIFY/VJUSTIFY is "", so CENTER. RECT names a
// graphics object (its bounding box) or is a rect. setJustify, setFont, setText, then the
// canvas and Visible. HYPERTEXT is read but CText6 ignores it
Text::Text(Container* c, const script::CnvElement* e) : Object(c, e ? e->name : "", TText) {
    if (auto* en = eng()) depth = &en->canvas().bpp;
    if (!e) return;
    bool toCanvas = e->getBool("TOCANVAS");
    bool vis = e->getBool("VISIBLE");
    std::string txt = e->get("TEXT");
    std::string vj = e->get("VJUSTIFY"), hj = e->get("HJUSTIFY"), r = e->get("RECT");
    vjustProp = vj;
    hjustProp = hj;
    rectProp = r;
    priority = e->getInt("PRIORITY");
    fontName = e->get("FONT");
    auto* fo = c ? dynamic_cast<Font*>(c->getObject(fontName)) : nullptr;
    if (!fo && !guardsOn()) strictCrash("CMC_Font::getFont 0x1005e590");
    gfx::Drawable* g = graphicsObject(c, r);
    setJustify(g ? g->boundingBox() : propertyRect(e, "RECT"), resolveJustify(hj), resolveJustify(vj));
    setFont(fo ? fo->fonts : nullptr);
    setText(txt);
    // riu 0x10071c80: MONITORCOLLISION or MONITORCOLLISIONALPHA set: the scene's vt 0xa0 (monitorCollisions
    // 0x10067130) with the text, MONITORCOLLISIONALPHA (0x100725aa) and the observer (+0x38), before the canvas
    if (engine::game().textMonitorsCollisions) {
        bool mon = e->getBool("MONITORCOLLISION"), alpha = e->getBool("MONITORCOLLISIONALPHA");
#if defined(BLOOMOO_HAS_riu) || defined(BLOOMOO_HAS_risp)
        if (mon || alpha) monitorCollisionsRiu(alpha);
#endif
    }
    if (toCanvas)
        if (auto* en = eng()) en->canvas().put(this, priority);
    visible = vis;
    initHandlers(c, e);
}

// riu (textMonitorsCollisions): the CCollisionObserver of a CMC_Text. here, not in misc_riu.cpp, since they are
// Text's virtuals: every build's vtable needs them, and the flag keeps them riu's
// onCollision 0x10072d30 / onCollisionFinished 0x10072df0: only for the text itself (+0x40) and when the signal
// has a handler (CMC_Object +0x28's byte 3 / 4, the getBehavioursList 0x10072700 index): onSignal (vt 0x5c) of the
// plain name, no ^ part and no parameters
void Text::onCollision(gfx::Drawable* a, gfx::Drawable*) {
    if (auto f = engine::game().textCollision) return f(*this, a, "ONCOLLISION^");
    if (!engine::game().textMonitorsCollisions || a != this || !signalFlag("ONCOLLISION")) return;
    onSignal("ONCOLLISION");
}

void Text::onCollisionFinished(gfx::Drawable* a, gfx::Drawable*) {
    if (auto f = engine::game().textCollision) return f(*this, a, "ONCOLLISIONFINISHED^");
    if (!engine::game().textMonitorsCollisions || a != this || !signalFlag("ONCOLLISIONFINISHED")) return;
    onSignal("ONCOLLISIONFINISHED");
}

Text::~Text() {
    // ~CMC_Text 0x10095370: Invalidate (vt 0x104) of +0x48, >>, delete
    touchFreedGfx(this, "~CMC_Text 0x10095370 (vt 0x104 of the CMultilineText6 ~CButton 0x100a3130 deleted)");
    // that Invalidate (risp 0x1003ed70 vt 0x8c, riu 0x10072670 vt 0x94, ric 0x100a90f0 slot 0x100): a region while
    // they run, so the text's place is drawn again after it is gone
    if (gfx::regionDll()) gfx::Canvas::gfxInvalidate(*this);
    // ~CMC_Text of riu 0x10072670: removeCollisionsMonitoring first, whether or not the text was monitored
#if defined(BLOOMOO_HAS_riu) || defined(BLOOMOO_HAS_risp)
    if (engine::game().textMonitorsCollisions) removeCollisionsMonitoringRiu();
#endif
    // ~CMC_Text N 0x10095370 deletes the CMultilineText6, whose ~CGraphicsObject 0x100bd960 calls
    // onDestroy 0x100017da on each invalidate observer (+0x120), so every DRAWONTO target takes
    // the text out of its queue (removeObject), once per target (+0x120 holds each once): an IMAGE takes out the
    // first entry only (Image::queuedObjectGone)
    if (container_) {
        std::vector<gfx::Drawable*> told;
        for (auto& d : drawnOnto) {
            gfx::Drawable* g = graphicsObject(container_, d.first);
            if (!g || std::find(told.begin(), told.end(), g) != told.end()) continue;
            told.push_back(g);
            if (auto* img = dynamic_cast<Image*>(g)) img->queuedObjectGone(this);
            else g->removeObject(this);
        }
    }
    if (auto* en = eng()) en->forgetDrawable(this);
}

engine::Engine* Text::eng() const { return container_ ? container_->engine() : nullptr; }

// storing: VJUSTIFY, HJUSTIFY, RECT, PRIORITY, FONT, queued (GetPriority != -1), Visible
// (+0x154 of the text) and getText (vt 0x128, +0x15c). loading reads the same into the five
// fields and drops the rest: no text is made, laid out or queued again
void Text::serialize(XArchive& ar) {
    if (ar.storing) {
        auto* en = eng();
        ar.putString(vjustProp);
        ar.putString(hjustProp);
        ar.putString(rectProp);
        ar.putInt(priority);
        ar.putString(fontName);
        ar.putBool(en && en->canvas().contains(this) ? 1 : 0);
        ar.putBool(visible ? 1 : 0);
        ar.putString(text);
        return;
    }
    ar.getString(vjustProp);
    ar.getString(hjustProp);
    ar.getString(rectProp);
    int32_t p = priority;
    ar.getInt(p);
    priority = p;
    ar.getString(fontName);
    uint8_t queued = 0, vis = 0;
    ar.getBool(queued);
    ar.getBool(vis);
    std::string dropped;
    ar.getString(dropped);
}

void Text::setText(const std::string& s) {
    if (singleLine) return TextLine::setText(s);
    // CMultilineText6::setText (risp 0x10043a80 / riu 0x10080940): Invalidate (vt 0x8c / 0x94) before when there is a
    // font, and after the relayout (only with a font)
    const bool rr = gfx::regionDll() != 0;
    if (rr && font) gfx::Canvas::gfxInvalidate(*this);
    std::string t = s;
    // riwc 0x100c51e0 has no replace: the text goes straight to convTab
    if (!engine::game().textNoNbsp)
        for (size_t p = 0; (p = t.find("&NBSP;", p)) != std::string::npos; p++) t.replace(p, 6, " ");
    text = convTab(t);
    if (!font) {
        if (!guardsOn()) strictCrash("CText6::parseText 0x100d25a0");
        return;
    }
    parseText();
    // N 0x100c61c0: isMultifont ? splitMultiText : splitText
    if (font->isMultifont()) splitMultiText();
    else splitText();
    width = textLength();
    height = textHeight();
    setJustify(rect, hjust, vjust);
    if (rr) gfx::Canvas::gfxInvalidate(*this);
}

void Text::setFont(std::shared_ptr<SimpleFont> f) {
    if (singleLine) return TextLine::setFont(std::move(f));
    // CMultilineText6::setFont (risp 0x100439d0 / riu 0x100808a0): with a text, Invalidate before and after
    const bool rr = gfx::regionDll() != 0;
    if (rr && !text.empty()) gfx::Canvas::gfxInvalidate(*this);
    font = std::move(f);
    if (text.empty()) return;
    // width from the lines made with the old font, height of the new font alone
    width = textLength();
    if (!font) {
        if (!guardsOn()) strictCrash("CMultilineText6::setFont 0x100c60b0");
        return;
    }
    height = font->height();
    parseText();
    // N 0x100c60b0: isMultifont ? splitMultiText : splitText
    if (font->isMultifont()) splitMultiText();
    else splitText();
    setJustify(rect, hjust, vjust);
    if (rr) gfx::Canvas::gfxInvalidate(*this);
}

// CMultilineText6::splitText N 0x100c4680 = W 0x100c4700, the single font split: flush, then
// the raw text (+0x15c) through a " " tokenizer; each token is added to the running string
// (a space first when it is not empty); when getLength(font, running) passes the rect width
// the line so far is pushed and both start again at the token. the last line is pushed when the
// running string is not empty. no null lines, no hypertext rows; every line is a CText6 with
// the font, its setText and setColor(+0x194)
void Text::splitText() {
    lines.clear();
    htLines.clear();
    std::vector<std::string> out;
    std::string cur, line;
    int rw = rect.x1 - rect.x0;
    for (const std::string& tok : script::tokenize(text, " ")) {
        if (!cur.empty()) cur += ' ';
        cur += tok;
        if (lengthOf(font.get(), cur) > rw) {
            out.push_back(line);
            cur = tok;
            line = tok;
        }
        line = cur;
    }
    if (!cur.empty()) out.push_back(line);
    for (auto& s : out) {
        auto l = std::make_unique<TextLine>();
        l->depth = depth;
        l->setFont(font);
        l->setText(s);
        l->setColor(colorRaw);
        lines.push_back(std::move(l));
    }
}

void Text::splitMultiText() {
    lines.clear();
    htLines.clear();
    if (!font) return;
    std::vector<std::optional<std::string>> out;
    SimpleFont* f = coll()->base;
    std::string openTag, plain, line;
    int w = 0;
    int rw = rect.x1 - rect.x0;
    for (auto& c : codes) {
        if (c.mode == 1) {
            // one style tag is remembered and opens every wrapped line again
            if (openTag.empty()) openTag = c.text;
            else openTag.clear();
            line += c.text;
            f = c.font;
        } else if (c.mode == 2) {
            const std::string& s = c.text;
            size_t pos = 0;
            for (std::string tok : script::tokenize(s, " ")) {
                // the spaces before a word stay on it
                if (pos < s.size() && s[pos] == ' ')
                    for (size_t q = pos; q < s.size() && s[q] == ' '; q++) tok = " " + tok;
                pos += tok.size();
                plain += tok;
                w += lengthOf(f, tok);
                if (w > rw) {
                    w = lengthOf(f, tok);
                    out.push_back(line);
                    if (!tok.empty() && tok[0] == ' ') tok = tok.substr(1);
                    plain = tok;
                    line = openTag + tok;
                } else {
                    line += tok;
                }
            }
        } else if (c.mode == 4) {
            out.push_back(line);
            w = 0;
            plain.clear();
            line = openTag;
            out.push_back(std::nullopt);
        } else if (c.mode == 5) {
            if (c.width + w > rw) {
                w = 0;
                out.push_back(line);
                plain.clear();
                line = openTag;
            }
            int sp = f ? f->getLetterWidth(0, ' ') : 0;
            int n = c.width / (sp + 2);
            plain += ' ';
            line += ' ';
            for (int k = n - 1; k > 1; k--) {
                plain += '_';
                line += '_';
            }
            // the edit box goes through the CUnit6 at +0x18c, null for a TEXT
            if (!guardsOn()) strictCrash("CMultilineText6::addEditBox 0x100c4bf0");
            w += c.width + 3 * sp;
        } else if (c.mode == 6 && !engine::game().splitMultiNoColor) {
            line += "<COLOR" + script::intToString(c.color) + ">";
        }
    }
    // the last line only when it has text of its own
    if (!plain.empty()) out.push_back(line);

    htLines.assign(out.size(), nullptr);
    for (size_t i = 0; i < out.size(); i++) {
        if (!out[i]) {
            lines.push_back(nullptr);
            continue;
        }
        auto l = std::make_unique<TextLine>();
        l->depth = depth;
        l->setFont(font);
        l->setText(*out[i]);
        l->setColor(colorRaw);
        HtInfo* h = l->ht.get();
        // riwc: a CText6 without hypertext members has no word table to chain
        if (!h) {
            lines.push_back(std::move(l));
            continue;
        }
        htLines[i] = h;
        int j = (int)i - 1;
        while (j >= 0 && !htLines[(size_t)j]) j--;
        h->first = j >= 0 ? htLines[(size_t)j]->first + (int)htLines[(size_t)j]->words.size() : 0;
        lines.push_back(std::move(l));
    }
}

int Text::textLength() const {
    int w = 0;
    for (auto& l : lines)
        if (l) w = std::max(w, l->lineLength());
    return w;
}

int Text::textHeight() const {
    int h = 0;
    const TextLine* prev = nullptr;
    for (size_t i = 0; i < lines.size(); i++) {
        const TextLine* l = lines[i].get();
        if (l) h += l->height;
        else if (i > 0 && !prev) h += font ? font->height() : 0;
        prev = l;
    }
    int n = (int)lines.size();
    return n > 1 ? h - (2 * n - 2) : h;
}

// every line at the text's x, 4 pixels less than its height apart; a break after a break
// also moves x back to 0
void Text::redrawLines(gfx::Surface* dst) {
    int dw = destW, dh = destH;
    int x = posX, y = posY;
    const TextLine* prev = nullptr;
    bool clipped = clip.x1 - clip.x0 != 0 && clip.y1 - clip.y0 != 0;
    for (size_t i = 0; i < lines.size(); i++) {
        TextLine* l = lines[i].get();
        if (l) {
            l->opacity = opacity;
            l->clip = {};
            l->posX = x;
            l->posY = y;
            if (!clipped) {
                l->redraw(dst);
            } else {
                gfx::Rect b = l->bbox(dw, dh);
                b = {b.x0 - posX, b.y0 - posY, b.x1 - posX, b.y1 - posY};
                gfx::Rect c = commonRect(b, clip);
                if (c.x1 - c.x0 != 0 && c.y1 - c.y0 != 0) {
                    int dy = y - posY;
                    l->clip = {c.x0, c.y0 - dy, c.x1, c.y1 - dy};
                    l->redraw(dst);
                }
            }
            y += l->height - 4;
        } else if (i > 0 && !prev) {
            x = 0;
            y += (font ? font->height() : 0) - 4;
        }
        prev = l;
    }
}

void Text::draw(gfx::Surface& dst) {
    if (singleLine) TextLine::redraw(&dst);
    else redrawLines(&dst);
}

// PASTE calls CGraphicsObject::redraw, which skips an object without pixels of its own
void Text::drawAt(gfx::Surface&, int, int) {}

gfx::Rect Text::boundingBox() const {
    // GetBoundingBox N 0x100b8d80: cut to the destiny (+0x2c) when there is one, whether the
    // text is still on the canvas or not
    return bbox(destW, destH);
}

bool Text::isNear(const gfx::Rect& r, int dist) const {
    gfx::Rect b = boundingBox();
    int area = (b.x1 - b.x0) * (b.y1 - b.y0);
    gfx::Rect c = commonRect(b, r);
    double pct = (double)((c.x1 - c.x0) * (c.y1 - c.y0)) * 100.0 / (double)area;
    return (double)dist <= pct;  // 0 / 0 is NaN, false like the fpu compare
}

// a line holds word i when first <= i < first + count
static bool holds(const HtInfo* h, int i) { return h && h->first <= i && i < h->first + (int)h->words.size(); }

HtInfo* Text::getHtLinesInfo(int i) const {
    if (htLines.empty()) return nullptr;
    if (i < 0 || i >= (int)htLines.size()) {
        if (strictMode()) strictCrash("CText6::get_ht_lines_info 0x10022271 (past the line array)");
        return nullptr;
    }
    return htLines[(size_t)i];
}

int Text::getNumWords() const {
    int n = 0;
    for (auto* h : htLines)
        if (h) n += (int)h->words.size();
    return n;
}

int Text::getWordAtXY(int x, int y) const {
    int r = -1;
    for (size_t i = 0; i < htLines.size(); i++) {
        const HtInfo* h = htLines[i];
        if (!h || !lines[i]) continue;
        const char* w = "CMultilineText6::getWordAtXY 0x100c4e60 (uninitialised row)";
        if (initRead(h->y0, h->rowSet, w) > y || y > initRead(h->y1, h->rowSet, w)) continue;
        r = lines[i]->lineWordAtXY(x);
        if (r != -1) r += h->first;
    }
    return r;
}

std::string Text::getWordAt(int i) const {
    for (size_t k = 0; k < htLines.size(); k++)
        if (holds(htLines[k], i) && lines[k]) return lines[k]->lineWordAt(i - htLines[k]->first);
    return "";
}

std::pair<int, int> Text::getWordPosition(int i) const {
    std::pair<int, int> p{-1, -1};
    for (size_t k = 0; k < htLines.size(); k++)
        if (holds(htLines[k], i) && lines[k]) {
            p.first = lines[k]->lineWordPosX(i - htLines[k]->first);
            p.second = initRead(htLines[k]->y0, htLines[k]->rowSet,
                                "CMultilineText6::getWordPosition 0x100c4fc0 (uninitialised row)") +
                       posY;
        }
    return p;
}

int Text::getWordWidth(int i) const {
    int w = 0;
    for (size_t k = 0; k < htLines.size(); k++)
        if (holds(htLines[k], i) && lines[k]) w = lines[k]->lineWordWidth(i - htLines[k]->first);
    return w;
}

int Text::search(const std::string& w, int start) const {
    int r = -1;
    for (auto& l : lines) {
        if (!l) continue;
        r = l->lineSearch(w, start);
        if (r != -1) break;
    }
    return r;
}

void Text::setWordColor(int i, int c) {
    for (size_t k = 0; k < htLines.size(); k++)
        if (holds(htLines[k], i) && lines[k]) {
            lines[k]->lineSetWordColor(i - htLines[k]->first, c);
            return;
        }
}

// fgets in text mode: CR LF read as LF, ^Z ends the file, a line keeps its LF and gets one
// more, and the read that finds the end adds a last LF
void Text::load(const std::string& file) {
    auto data = platform::vfs().read(engine::resolveFile(file, container_ ? container_->fileDir() : ""));
    if (!data) {
        // fopen failed: CFile::eof 0x100024f5 calls feof(NULL)
        if (!guardsOn()) strictCrash("CFile::eof 0x100024f5");
        return;
    }
    std::string d;
    for (size_t i = 0; i < data->size(); i++) {
        char ch = (*data)[i];
        if (ch == 0x1a) break;
        if (ch == '\r' && i + 1 < data->size() && (*data)[i + 1] == '\n') continue;
        d += ch;
    }
    std::string out;
    size_t p = 0;
    bool eof = false;
    while (!eof) {
        std::string line;
        if (p >= d.size()) {
            eof = true;
        } else {
            size_t e = p;
            while (e < d.size() && e - p < 0x27ff && d[e] != '\n') e++;
            if (e < d.size() && d[e] == '\n') e++;
            else if (e >= d.size()) eof = true;
            line = d.substr(p, e - p);
            p = e;
        }
        line = line.c_str();  // CXString from the char buffer
        out += line;
        out += '\n';
    }
    setText(out);
}

// what a CMC_Text_Runner::run case (body N 0x10097680, the 30 cases read) reads through getText
// (+0x48) when a ~CButton (0x100a3130) deleted that CMultilineText6 (freedgfx.h). SETPRIORITY
// 0x10007289 only compares pointers (not listed); DRAWONTO reads it when the target is found
static const FreedCase kFreedTextCases[] = {
    {"GETWORDPOSY", "CMC_Text_Runner::getWordPosY 0x10097330 (the CMultilineText6 ~CButton 0x100a3130 deleted)", 1},
    {"GETNUMWORDS", "CMC_Text_Runner::getNumWords 0x10097640 (the CMultilineText6 ~CButton 0x100a3130 deleted)", 0},
    {"SETFONT", "CMC_Text_Runner::setFont 0x100970c0 (the CMultilineText6 ~CButton 0x100a3130 deleted)", 1},
    {"SETRECT", "CMC_Text_Runner::setRect 0x10096eb0 (the CMultilineText6 ~CButton 0x100a3130 deleted)", 4, 1, 1},
    {"GETHEIGHT", "CMC_Text_Runner::getHeight 0x100969d0 (the CMultilineText6 ~CButton 0x100a3130 deleted)", 0},
    {"MOVE", "CMC_Text_Runner::move 0x100965c0 (the CMultilineText6 ~CButton 0x100a3130 deleted)", 2},
    {"HIDE", "CMC_Text_Runner::hide 0x10096420 (the CMultilineText6 ~CButton 0x100a3130 deleted)", 0},
    {"SETTEXT", "CMC_Text_Runner::setText 0x10095f50 (the CMultilineText6 ~CButton 0x100a3130 deleted)", 1},
    {"GETWORDWIDTH", "CMC_Text_Runner::getWordWidth 0x100973b0 (the CMultilineText6 ~CButton 0x100a3130 deleted)", 1},
    {"SETWORDCOLOR", "CMC_Text_Runner::setWordColor 0x100974b0 (the CMultilineText6 ~CButton 0x100a3130 deleted)", 4},
    {"GETPOSITIONY", "CMC_Text_Runner::getPositionY 0x10096940 (the CMultilineText6 ~CButton 0x100a3130 deleted)", 0},
    {"GETWORDAT", "CMC_Text_Runner::getWordAt 0x100971a0 (the CMultilineText6 ~CButton 0x100a3130 deleted)", 1},
    {"GETPOSITIONX", "CMC_Text_Runner::getPositionX 0x100968f0 (the CMultilineText6 ~CButton 0x100a3130 deleted)", 0},
    {"GETWIDTH", "CMC_Text_Runner::getWidth 0x10096990 (the CMultilineText6 ~CButton 0x100a3130 deleted)", 0},
    {"SETOPACITY", "CMC_Text_Runner::setOpacity 0x10097070 (the CMultilineText6 ~CButton 0x100a3130 deleted)", 1},
    {"SEARCH", "CMC_Text_Runner::search 0x10097420 (the CMultilineText6 ~CButton 0x100a3130 deleted)", 2},
    {"SETJUSTIFY", "CMC_Text_Runner::setJustify 0x10096150 (the CMultilineText6 ~CButton 0x100a3130 deleted)", 3, 6, 6},
    {"GETWORDPOSX", "CMC_Text_Runner::getWordPosX 0x100972b0 (the CMultilineText6 ~CButton 0x100a3130 deleted)", 1},
    {"CLEARCLIPPING", "CMC_Text_Runner::clearClipping 0x100966b0 (the CMultilineText6 ~CButton 0x100a3130 deleted)", 0},
    {"INVALIDATE", "CMC_Text_Runner::invalidate 0x10097620 (the CMultilineText6 ~CButton 0x100a3130 deleted)", 0},
    {"SHOW", "CMC_Text_Runner::show 0x10096400 (the CMultilineText6 ~CButton 0x100a3130 deleted)", 0},
    {"GETWORDATXY", "CMC_Text_Runner::getWordAtXY 0x10097210 (the CMultilineText6 ~CButton 0x100a3130 deleted)", 2},
    {"SETTEXTDOUBLE", "CMC_Text_Runner::setTextDouble 0x10095fc0 (the CMultilineText6 ~CButton 0x100a3130 deleted)", 2},
    {"SETCLIPPING", "CMC_Text_Runner::setClipping 0x100966e0 (the CMultilineText6 ~CButton 0x100a3130 deleted)", 4, 1, 1},
    {"LOAD", "CMC_Text_Runner::load 0x10096640 (the CMultilineText6 ~CButton 0x100a3130 deleted)", 1},
    {"SETPOSITION", "CMC_Text_Runner::setPosition 0x10096440 (the CMultilineText6 ~CButton 0x100a3130 deleted)", 2},
    {"ISNEAR", "CMC_Text_Runner::isNear 0x10096a10 (the CMultilineText6 ~CButton 0x100a3130 deleted)", 5, 2, 2},
    {"SETCOLOR", "CMC_Text_Runner::setColor 0x10096c90 (the CMultilineText6 ~CButton 0x100a3130 deleted)", 3},
};

// CMC_Text_Runner::run 0x100032f6; anything else goes to CMC_Runner::run and its result is
// dropped (null)
Value Text::call(script::Ctx& ctx, const std::string& m, script::Args& a) {
    touchFreedCase(this, kFreedTextCases, m, a.size());
    auto argInt = [&](size_t i) { return i < a.size() ? a[i].toInt() : 0; };
    auto argStr = [&](size_t i) { return i < a.size() ? a[i].toStr() : std::string(); };
    Container* cont = ctx.cont ? ctx.cont : container_;
    if (auto over = engine::game().runnerOverride)
        if (Value r; over(*this, ctx, m, a, r)) return r;
    if (auto own = engine::game().textRunner)
        if (Value r; own(*this, ctx, m, a, r)) return r;
    // setText 0x100022de
    if (m == "SETTEXT") return setText(argStr(0)), Value{};
    // setTextDouble 0x10005b1e: cut after the given count of decimals; a STRING variable
    // argument is cut too (getParameterString hands the variable itself)
    if (m == "SETTEXTDOUBLE") {
        // one getParameterString 0: its text, and the variable it is when that is a STRING
        const Value p0 = a.empty() ? Value::ofStr("") : a[0].convert(VType::Str);
        std::string s = p0.s;
        int n = argInt(1);
        if (n > -1) {
            int dot = (int)s.find('.');
            if (dot >= 0) {
                size_t cnt = (size_t)dot + (size_t)n + 1;
                // Left 0x100061b3 is a strncpy: past the end it pads with NULs and keeps the count
                if (cnt <= s.size()) s.resize(cnt);
                else if (!guardsOn()) s.resize(cnt, '\0');
                auto* v = a.empty() ? nullptr : dynamic_cast<Variable*>(p0.var);
                if (v && v->vtype() == VType::Str) {
                    v->setRaw(Value::ofStr(s));
                    v->onChange(false);
                }
            }
        }
        setText(s);
        return {};
    }
    if (m == "SETJUSTIFY") {
        // setJustify 0x10004a3e: six args are the rect then the two justifies, otherwise a
        // graphics object's bounding box (all zero when not found) then the two
        size_t i = 4;
        gfx::Rect r;
        if (a.size() == 6) {
            r = {argInt(0), argInt(1), argInt(2), argInt(3)};
        } else {
            gfx::Drawable* g = graphicsObject(cont, argStr(0));
            r = g ? g->boundingBox() : gfx::Rect{};
            i = 1;
        }
        setJustify(r, resolveJustify(argStr(i)), resolveJustify(argStr(i + 1)));
        return {};
    }
    // show 0x100056dc / hide 0x1000223e: Visible(true / false)
    if (m == "SHOW") return setVisible(true), Value{};
    if (m == "HIDE") return setVisible(false), Value{};
    // setPosition 0x10005c9a: the justify rect moved to x, y, then setJustify
    if (m == "SETPOSITION") {
        int x = argInt(0), y = argInt(1);
        setJustify({x, y, x + (rect.x1 - rect.x0), y + (rect.y1 - rect.y0)}, hjust, vjust);
        return {};
    }
    // move 0x100020c2 -> CMultilineText6::Move 0x1000530d
    if (m == "MOVE") {
        int dx = argInt(0), dy = argInt(1);
        // CMultilineText6::Move (risp 0x10044bb0 / riu 0x10082180): Invalidate, the rect moved, setJustify,
        // Invalidate
        const bool rr = gfx::regionDll() != 0;
        if (rr) gfx::Canvas::gfxInvalidate(*this);
        setJustify({rect.x0 + dx, rect.y0 + dy, rect.x1 + dx, rect.y1 + dy}, hjust, vjust);
        if (rr) gfx::Canvas::gfxInvalidate(*this);
        return {};
    }
    // load 0x10005c3b
    if (m == "LOAD") {
        // riu 0x10074a1b: vt 0x58 is CGraphicsObject::Load(CXString) 0x100256b0, which ignores the name
        if (engine::game().textLoadNoFile) return {};
        return load(argStr(0)), Value{};
    }
    // clearClipping 0x10005317 / setClipping 0x10005c2c: one arg is a graphics object's
    // bounding box, else four ints; the rect is in the text's own coordinates
    if (m == "CLEARCLIPPING") return clip = {}, Value{};
    if (m == "SETCLIPPING") {
        if (a.size() == 1) {
            gfx::Drawable* g = graphicsObject(cont, argStr(0));
            if (!g) {
                if (!guardsOn()) strictCrash("CMC_Text_Runner::setClipping 0x100966e0");
                return {};
            }
            clip = g->boundingBox();
        } else {
            clip = {argInt(0), argInt(1), argInt(2), argInt(3)};
        }
        return {};
    }
    // getPositionX 0x10003bed / getPositionY 0x10003594: GetPosition
    if (m == "GETPOSITIONX") return Value::ofInt(posX);
    if (m == "GETPOSITIONY") return Value::ofInt(posY);
    // getWidth 0x10004421 / getHeight 0x10001d2f: Width() / Height(), +0x38 / +0x3c
    if (m == "GETWIDTH") return Value::ofInt(width);
    if (m == "GETHEIGHT") return Value::ofInt(height);
    // isNear 0x10006ad2: (name, distance) or (x0, y0, x1, y1, distance)
    if (m == "ISNEAR") {
        if (a.size() == 2) {
            gfx::Drawable* g = graphicsObject(cont, argStr(0));
            if (!g) {
                if (!guardsOn()) strictCrash("CGraphicsObject::isNear 0x100b90c0");
                return Value::ofBool(false);
            }
            // the dll reads the distance as parameter 4 (body 0x10096a10: PUSH 0x4 at 0x10096a7c,
            // vtable +0x3c), past the two given: getParameter 0x1000605f takes whatever the
            // vector's slot 4 holds. guarded: the second argument
            if (!guardsOn()) strictCrash("CMC_Text_Runner::isNear 0x10096a10 (parameter 4 of 2)");
            const bool near = isNear(g->boundingBox(), argInt(1));
            // riu 0x1007539d: the vt 0x88 result is not stored, the return slot stays 0
            if (engine::game().textIsNearNull) return {};
            return Value::ofBool(near);
        }
        // any other count: five getParameter reads (N 0x10096a10 = W 0x10097130, 0x10096afd..), a
        // missing one past the vector; guarded 0
        if (a.size() < 5 && !guardsOn()) strictCrash("CMC_Text_Runner::isNear 0x10096a10 (fewer than 5 parameters)");
        const gfx::Rect box{argInt(0), argInt(1), argInt(2), argInt(3)};
        const int dist = argInt(4);
        const bool near = isNear(box, dist);
        // riu 0x1007547f: the vt 0x84 result is not stored either
        if (engine::game().textIsNearNull) return {};
        return Value::ofBool(near);
    }
    // setPriority 0x10007289
    if (m == "SETPRIORITY") {
        priority = argInt(0);
        if (auto* en = eng()) en->canvas().setPriority(this, priority);
        return {};
    }
    if (m == "SETCOLOR") {
        // setColor 0x10007621: CRefreshScreen+0x48 == 15 (0x10096cdf) packs 555 with every channel
        // masked, else 565 with g and b masked and r only cut by the short
        int r = argInt(0), g = argInt(1), b = argInt(2);
        auto* en = eng();
        setColor(en && en->canvas().bpp == 15 ? packColor15(r, g, b) : packColor(r, g, b));
        color = (uint16_t)colorRaw;
        return {};
    }
    // drawOnto 0x10004f57 (N 0x10096e20 / W 0x10097540): getGraphicsObject(arg 0), the priority
    // is arg 1 with two args, then CGraphicsObject::addObject 0x100bc720 on any graphics object
    // found (it queues with priority 0, not this one). only IMAGE (CGraphicsObject::Redraw)
    // paints its queue; CAnimo::Redraw 0x100078f6 and CMultilineText6::Redraw do not. the text
    // redraws nothing into it: redraw(dest) 0x10001933 skips an object without its own pixels
    if (m == "DRAWONTO") {
        // getParameterString 0 once, then getParameterInteger 1 (rikn 0x10096e3f / 0x10096e6f, riwc 0x100b30fc /
        // 0x100b312c, ric 0x100aab9c / 0x100aabcc)
        const std::string target = argStr(0);
        gfx::Drawable* g = graphicsObject(cont, target);
        int prio = a.size() == 2 ? argInt(1) : 0;
        // drawOnto 0x10004f57: CGraphicsObject::addObject 0x100bc720 on the target
        touchFreedGfx(g, "CGraphicsObject::addObject 0x100bc720 (the target ~CButton 0x100a3130 deleted)");
        if (g) touchFreedGfx(this, "CGraphicsObject::addObject 0x100bc720 (the CMultilineText6 ~CButton 0x100a3130 deleted)");
        if (g) {
            g->addObject(this);
            drawnOnto.emplace_back(target, prio);
        }
        return {};
    }
    // setRect 0x100019b5: one arg is a graphics object's getRect, four are the rect, else nothing
    if (m == "SETRECT") {
        if (a.size() == 1) {
            gfx::Drawable* g = graphicsObject(cont, argStr(0));
            if (!g) {
                if (!guardsOn()) strictCrash("CMC_Text_Runner::setRect 0x10096eb0");
                return {};
            }
            setJustify(g->getRect(), hjust, vjust);
        } else if (a.size() == 4) {
            // getParameterInteger in the dll's order (GameProfile::textSetRectForward)
            int v[4];
            if (engine::game().textSetRectForward)
                for (int k = 0; k < 4; k++) v[k] = argInt((size_t)k);
            else
                for (int k = 3; k >= 0; k--) v[k] = argInt((size_t)k);
            setJustify({v[0], v[1], v[2], v[3]}, hjust, vjust);
        }
        return {};
    }
    // setOpacity 0x10004638: SetOpacity, handed to the lines and their fonts when drawn
    if (m == "SETOPACITY") return opacity = (uint8_t)argInt(0), Value{};
    // setFont 0x1000184d: the FONT's collection
    if (m == "SETFONT") {
        // getParameterString 0 once (rikn 0x10097100, riwc 0x100b3312)
        const std::string fname = argStr(0);
        auto* fo = cont ? dynamic_cast<Font*>(cont->getObject(fname)) : nullptr;
        if (!fo) {
            if (!guardsOn()) strictCrash("CMC_Font::getFont 0x1005e590");
            return {};
        }
        fontName = fname;
        setFont(fo->fonts);
        return {};
    }
    // the word methods index the words of all lines; positions are those of the last Redraw
    if (m == "GETWORDAT") return Value::ofStr(getWordAt(argInt(0)));
    if (m == "GETWORDATXY") {
        // getParameterInteger 0, then 1 (0x1009722f / 0x1009723d)
        const int px = argInt(0);
        const int py = argInt(1);
        return Value::ofInt(getWordAtXY(px, py));
    }
    if (m == "GETWORDPOSX") return Value::ofInt(getWordPosition(argInt(0)).first);
    if (m == "GETWORDPOSY") return Value::ofInt(getWordPosition(argInt(0)).second);
    if (m == "SEARCH") {
        // getParameterString 0, then getParameterInteger 1 (0x1009743f / 0x1009744d)
        const std::string what = argStr(0);
        const int from = argInt(1);
        return Value::ofInt(search(what, from));
    }
    // setWordColor 0x10002b85 (N 0x100974b0 / W 0x10097bd0): (index, r, g, b), packed 555 for a
    // 15 bit window (0x1009750b), else 565
    if (m == "SETWORDCOLOR") {
        auto* en = eng();
        // getParameterInteger 0, 1, 2, 3 in order (0x100974b0)
        const int idx = argInt(0);
        int r = argInt(1), g = argInt(2), b = argInt(3);
        setWordColor(idx, en && en->canvas().bpp == 15 ? packColor15(r, g, b) : packColor(r, g, b));
        return {};
    }
    // invalidate 0x1000560a: Invalidate, the screen here is drawn whole every frame
    if (m == "INVALIDATE") return {};
    if (m == "GETWORDWIDTH") return Value::ofInt(getWordWidth(argInt(0)));
    if (m == "GETNUMWORDS") return Value::ofInt(getNumWords());
    Value r = Object::call(ctx, m, a);
    // riu 0x1007575a: CMC_Runner::run's result is stored (0x1007575f) and returned (GETNAME, GETCLONEINDEX ..)
    if (engine::game().textFallbackResult) return r;
    return {};
}

// ---- STATICFILTER -----------------------------------------------------------------

// +0x48 null (an ACTION the factory does not know): its vtable is read through null
static void nullFilter(const char* fn) {
    if (strictMode()) strictCrash(fn);
}

// a null element is the plain ctor N 0x1008c1f0 / W 0x1008c680 (CMC_Scene::loadCnv's binary
// branch): CMC_Object("temp", 0x7df), +0x48 0, ACTION ""
StaticFilter::StaticFilter(Container* c, const script::CnvElement* e) : Object(c, e ? e->name : "temp", TStaticFilter) {
    if (!e) return;
    action = e->get("ACTION");
    // operator== (case sensitive) in this order: COLORCHANNEL 0x1008dca0, GRAYSCALE 0x1008ddf0,
    // BLUR 0x1008db80, ROTATE 0x1008e190, SCALE 0x1008e2d0, NEGATIVE 0x1008df10, RANDOMJITTER
    // 0x1008e050, WAVES 0x1008e420; anything else leaves +0x48 null. ric's 0x1009f7d0 is the same factory, but its
    // ROTATE settings (0x18 bytes) leave ANGLE (+0x10) as the heap had it and its SCALE settings (0x20) have no
    // BYCENTER or SMOOTH; the port takes the heap's bytes as 0 (every ric LINK of a ROTATE follows its ANGLE)
    static const std::pair<const char*, Kind> kinds[] = {
        {"COLORCHANNEL", Kind::ColorChannel}, {"GRAYSCALE", Kind::GrayScale}, {"BLUR", Kind::Blur},
        {"ROTATE", Kind::Rotate},             {"SCALE", Kind::Scale},         {"NEGATIVE", Kind::Negative},
        {"RANDOMJITTER", Kind::RandomJitter}, {"WAVES", Kind::Waves}};
    for (auto& k : kinds)
        if (action == k.first) {
            kind = k.second;
            break;
        }
    // riu 0x1006c340: COLORCHANNEL, GRAYSCALE, BLUR, ROTATE, SCALE, NEGATIVE only. its ROTATE settings (0x18 bytes,
    // vtable 0x100b6b1c) get id 0x66, CANUNDO 0, CURRENTFRAME 1 and leave ANGLE (+0x10) as the heap had it: kept 0
    if (engine::game().staticFilterRiu && (kind == Kind::RandomJitter || kind == Kind::Waves)) kind = Kind::None;
    initHandlers(c, e);
}

StaticFilter::~StaticFilter() = default;

CxBuf StaticFilter::toStringBuf() const { return cxOfText("Filter"); }

// done N 0x1008c320 / W 0x1008c7b0: with +0x48 set its unlinkAll (vt 4, 0x1005a990): a copy of the
// record list, each through the kind's vt 0x14 (restored as UNLINK does), then CMC_Object::done
void StaticFilter::archive(XArchive& ar) {
    serializeBase(ar);
    // riu's CMC_StaticFilter (vtable 0x100b6c84) keeps CMC_Object's serialize
    if (engine::game().staticFilterRiu) return;
    if (ar.storing) {
        ar.putString(action);
        return;
    }
    ar.getString(action);
    static const std::pair<const char*, Kind> kinds[] = {
        {"COLORCHANNEL", Kind::ColorChannel}, {"GRAYSCALE", Kind::GrayScale}, {"BLUR", Kind::Blur},
        {"ROTATE", Kind::Rotate},             {"SCALE", Kind::Scale},         {"NEGATIVE", Kind::Negative}};
    for (auto& k : kinds)
        if (action == k.first) {
            // the old filter stays linked to its objects, leaked: one filter per object here
            if (!records_.empty() && strictMode())
                strictCrash("CMC_StaticFilter::serialize 0x1008e920 (the old filter leaked with its records)");
            records_.clear();
            kind = k.second;
            // the new filter's ctor settings
            oneAtTime = false;
            canUndo = false;
            currentFrame = true;
            angle = 0;
            smooth = 0;
            channels = "RGB";
            blurSize = 3;
            factorX = factorY = 1.0;
            byCenter = false;
            scaleSmooth = 0;
            maxJitter = 3;
            amplitude = 4;
            density = 1.0;
            offset = 0;
            return;
        }
}

void StaticFilter::done() {
    // riu's vtable 0x100b6c84 has CMC_Object's done: nothing is unlinked or restored
    if (supported() && !engine::game().staticFilterRiu) {
        std::vector<Record*> copy;
        for (auto& r : records_) copy.push_back(r.get());
        for (Record* r : copy) unlink(r);
    }
    Object::done();
}

bool StaticFilter::capAlpha() const {
    // riu's vt 0x44: 1 (0x1000c9e0) for ROTATE and SCALE only
    if (engine::game().staticFilterRiu) return kind == Kind::Rotate || kind == Kind::Scale;
    return kind == Kind::ColorChannel || kind == Kind::Rotate || kind == Kind::Scale || kind == Kind::Waves;
}

// the filter's +0xc, the window: its screen's +0x48
int StaticFilter::bpp() const {
    engine::Engine* en = container_ ? container_->engine() : nullptr;
    return en ? en->canvas().bpp : 16;
}

// CGraphFilterIfc+4 searched by the graphics object (FUN_1005ab10)
StaticFilter::Record* StaticFilter::find(const gfx::Drawable* d) const {
    for (auto& r : records_)
        if (r->gfx == d) return r.get();
    return nullptr;
}

// the kind's vtable 0x24 on a copy: the new pixels and the Move the kernel gives the image
gfx::Rotated StaticFilter::filtered(const formats::Bitmap& b, const gfx::Rect& clip, int imgX, int imgY) const {
    switch (kind) {
    case Kind::ColorChannel: return gfx::Rotated{gfx::colorChannelFilter(b, channels, bpp()), 0, 0};
    case Kind::GrayScale:
        // ric's 0x10027980 ends in its own ToGrayScale (staticfilter_ric.cpp)
        if (engine::game().staticGrayScale) return gfx::Rotated{engine::game().staticGrayScale(b, bpp()), 0, 0};
        return gfx::Rotated{gfx::grayScaleFilter(b, bpp()), 0, 0};
    case Kind::Blur: return gfx::Rotated{gfx::blurFilter(b, blurSize, bpp()), 0, 0};
    case Kind::Rotate:
    case Kind::Scale: return turned(b, geometry());
    case Kind::Negative: {
        gfx::Rotated r{b, 0, 0};
        gfx::negativeFilter(r.bmp, clip, bpp());
        return r;
    }
    case Kind::RandomJitter:
    case Kind::Waves: {
        // the points array is new[] of GetBoundingBox's area (vt 0xe8) and w * h of them are
        // written: the box's left and top are held at 0 (and its right and bottom at the window
        // and the clip), so an image left of or above 0 writes past the array
        if (gfx::pointsPastArray(b.w + imgX - std::max(0, imgX), b.h + imgY - std::max(0, imgY), b.w, b.h) && strictMode())
            strictCrash(kind == Kind::Waves ? "WAVES filter 0x100c1350 (points past the array)"
                                            : "RANDOMJITTER filter 0x100bf0f0 (points past the array)");
        if (kind == Kind::Waves)
            // riwc's 0x10032350 and ric's 0x1002d9a0: the fsin instruction where rikn calls _CIsin
            return gfx::Rotated{gfx::displacementFilter(b, gfx::wavesPoints(b.w, b.h, amplitude, density, offset, engine::game().staticWavesFsin), true), 0, 0};
        return gfx::Rotated{gfx::displacementFilter(b, gfx::randomJitterPoints(b.w, b.h, maxJitter, crtRand), false), 0, 0};
    }
    case Kind::None: break;
    }
    return gfx::Rotated{b, 0, 0};
}

gfx::Rotated StaticFilter::turned(const formats::Bitmap& b, const Geometry& g) const {
    if (kind == Kind::Rotate) {
        // riu's 0x10026b70 (gfx::rotateFilterRiu, its own listing: staticRotateRiu); riwc's 0x10031d60 and ric's
        // 0x1002d3f0: its own angle, fsin / fcos and no SMOOTH (gfx/rotate_riwc_ric.cpp)
        if (auto f = engine::game().staticRotateRiu) return f(b, g.angle, g.smooth);
        if (auto f = engine::game().staticRotate) return f(b, g.angle);
        return gfx::rotateFilter(b, g.angle, g.smooth);
    }
    // SMOOTH above 0 goes to 0x100c0dc0, devil's iluScale with the filter of 0x10232500[min(SMOOTH, 8)]
    if (g.scaleSmooth >= 1) return gfx::scaleSmoothFilter(b, g.factorX, g.factorY, g.byCenter, g.scaleSmooth);
    return gfx::scaleFilter(b, g.factorX, g.factorY, g.byCenter);
}

// the kind's vtable 0x24 for frame image i of an animo (applyAnimo 0x1008c620 and the frame
// change 0x1008d410): the frame's clip is the animo's while it runs. NEGATIVE works in the
// frame's own buffer, every other kind gives new pixels (setSize to theirs, then Move)
void StaticFilter::filterImage(Animo* an, int i) {
    const formats::Bitmap* b = an->imageBitmap(i);
    if (!b) return;
    if (kind == Kind::Negative) {
        if (formats::Bitmap* w = an->writableImage(i)) gfx::negativeFilter(*w, an->clip, bpp());
        return;
    }
    gfx::Rotated r = filtered(*b, an->clip, an->imageX(i), an->imageY(i));
    an->replaceImage(i, std::move(r.bmp), r.moveX, r.moveY);
}

// applyImage 0x1008c600 -> vtable 0x24 on the graphics object itself
void StaticFilter::filterImageObject(Image* im) {
    const formats::Bitmap* b = im->bitmap();
    if (!b) return;
    if (kind == Kind::Negative) {
        if (formats::Bitmap* w = im->writableBitmap()) gfx::negativeFilter(*w, im->clip, bpp());
        return;
    }
    gfx::Rotated rt = filtered(*b, im->clip, im->x, im->y);
    im->setBitmapRef(std::make_shared<formats::Bitmap>(std::move(rt.bmp)), true);
    im->x += rt.moveX;
    im->y += rt.moveY;
}

// applyImage 0x1008c600 -> the kind's vt 0x24 on a TEXT, CANVAS, PATTERN or VIRTUALGRAPHICSOBJECT:
// the same kernels on the CGraphicsObject part (gobjstate.h). unpack (vt 0x2c) does nothing (+0xc4
// is never 4 for them); Size, GetDataPtr and the alpha are read, the new buffer set at +0x44 /
// +0xb0, ROTATE and SCALE setSize (vt 0xd0) and Move (vt 0x6c: ROTATE always, SCALE with
// BYCENTER), which for a TEXT moves its justify rect and lays it out again
bool StaticFilter::readsSource(Kind kind, int32_t w, int32_t h) {
    const int32_t n = wrap32::mul32(w, h);
    if (kind == Kind::ColorChannel) return n > 0;
    if (kind == Kind::GrayScale) return n != 0;
    return w > 0 && h > 0;
}

void StaticFilter::filterOther(gfx::Drawable* d) {
    int w = 0, h = 0, x = 0, y = 0;
    gobjSize(d, w, h);
    gobjPosition(d, x, y);
    formats::Bitmap* data = gobjData(d);
    const gfx::Rect clip = gobjClip(d);
    if (!data) {
        // GetDataPtr 0 (a TEXT or VIRTUALGRAPHICSOBJECT never given a buffer): every kernel that
        // reads a source pixel reads through null; BLUR reads only its inner rows and columns,
        // SCALE only for a new size that is not empty
        bool reads = readsSource(kind, w, h);
        if (kind == Kind::Blur) {
            const int r = blurSize / 2;
            reads = w - 2 * r > 0 && h - 2 * r > 0;
        } else if (kind == Kind::Scale) {
            // its rows and columns loop while 0 < the new h and w (N 0x100c11ae, 0x100c11d1)
            reads = reads && x87::ftol(w * factorX) > 0 && x87::ftol(factorY * h) > 0;
        }
        if (reads) {
            if (strictMode()) strictCrash("CGraphStaticFilter kernel (vt 0x24) on a graphics object with GetDataPtr null");
            return;
        }
    }
    formats::Bitmap src;
    if (data) src = *data;
    if (src.w != w || src.h != h) {
        // the kernels walk Size (+0x38 / +0x3c), not the buffer's own extent
        const size_t n = (size_t)std::max(0, w) * (size_t)std::max(0, h);
        if (data && src.px.size() < n && strictMode())
            strictCrash("CGraphStaticFilter kernel (vt 0x24): Size past the graphics object's buffer");
        src.w = w;
        src.h = h;
        src.px.resize(n, 0);
        if (!src.alpha.empty()) src.alpha.resize(n, 0);
    }
    if (kind == Kind::Negative) {
        // in place: the buffer itself
        if (!data) return;
        if (data->w != w || data->h != h) *data = src;
        gfx::negativeFilter(*data, clip, bpp());
        return;
    }
    gfx::Rotated rt = filtered(src, clip, x, y);
    const int nw = rt.bmp.w, nh = rt.bmp.h;
    gobjSetData(d, std::make_shared<formats::Bitmap>(std::move(rt.bmp)));
    if (kind == Kind::Rotate || kind == Kind::Scale) gobjSetSize(d, nw, nh);
    if (kind == Kind::Rotate || (kind == Kind::Scale && byCenter)) gobjMove(d, rt.moveX, rt.moveY);
}

// backup slot (vt 0x44 0x1008ce50): the data pointer (GetDataPtr), the alpha pointer, the size
// and position are kept, not copies. NEGATIVE changes that same buffer, so its backup is the
// frame's own buffer: made here first, as the dll's frame always has its own
void StaticFilter::backupImage(Animo* an, Record* r, int i) {
    if (kind == Kind::Negative) an->writableImage(i);
    r->saved[(size_t)i] = an->imageState(i);
}

// restore one (vt 0x30 0x1008c850, deleteCurrent from its flag), restore slot (vt 0x34
// 0x1008ca40, always) and restore all (vt 0x38 0x1008cbd0, always): the current data is deleted
// and +0x44 set to the kept pointer. what each kind's kernel leaves outside its caps is what
// the backup holds, so the whole kept state is put back. when the kept pointer is the current
// buffer (NEGATIVE) +0x44 is left pointing at freed memory
void StaticFilter::restoreImage(Animo* an, int i, const Animo::ImageState& st, bool deleteCurrent, const char* fn) {
    if (deleteCurrent && st.bmp && an->imageState(i).bmp == st.bmp && strictMode()) strictCrash(fn);
    an->setImageState(i, st);
}

// FUN_1005a9e0 (vtable 8) -> FUN_1005aad0 / FUN_1008d2d0 (a record) -> FUN_1008cf40 (vtable 0xc)
void StaticFilter::link(gfx::Drawable* d, Object* o) {
    Record* found = find(d);
    const bool riu = engine::game().staticFilterRiu;
    // riu's link 0x1004e1b0 has no ONEATTIME
    if (oneAtTime && !riu)
        // vtable 0x14 on each record by index while the list shrinks: every other one goes
        for (size_t i = 0; i < records_.size(); i++) unlink(records_[i].get());
    // the record found before is not looked at again: once linked, nothing is added
    if (found) return;
    auto rec = std::make_unique<Record>();
    rec->gfx = d;
    rec->obj = o;
    rec->ran = geometry();
    Record* r = rec.get();
    records_.push_back(std::move(rec));
    if (!o) {
        // getType 0x100030d0 of the record's null object
        if (strictMode()) strictCrash("CGraphStaticFilter::apply 0x1008cf5c (no object)");
        return;
    }
    // getType(obj) 2000: the record's graphics object is the CAnimo
    if (o->type() == TAnimo) {
        auto* an = dynamic_cast<Animo*>(d);
        if (!an) return;
        int cur = an->image;
        // N 0x1008cf79..0x1008cf8f: GetFrame(Current()) (vt 0x11c) and its vt 0x48 with no check:
        // a current image of -1 reads frames[-1], or null when there are no frames
        // riu's apply 0x1006d1d0 asks for the current frame (vt 0x9c of vt 0xd8) only with CURRENTFRAME
        if ((cur < 0 || cur >= an->numImages()) && (!riu || currentFrame) && strictMode())
            strictCrash("CGraphStaticFilter::apply 0x1008cf40 (GetFrame of no image)");
        // GetFrame(Current()) bringBackCompressed, CURRENTFRAME 0: the animo's unpack (vt 0x2c):
        // this port keeps no packed frames
        if (canUndo && riu && !(capAlpha() && capGeometry())) {
            // riu's backup all 0x1006ce10: the alpha array is new'd only with vt 0x44, done[] only with vt 0x48,
            // and the loop zeroes data[i], alpha[i] and done[i] of every frame all the same
            if (an->numImages() > 0 && strictMode())
                strictCrash("CGraphStaticFilter backup all 0x1006ce10 (alpha[] or done[] of a kind without them)");
        }
        if (canUndo) {
            // FUN_1008d7f0 (vtable 0x40): the per image backup, the current one or all
            int n = an->numImages();
            r->backups = true;
            r->done.assign((size_t)std::max(0, n), 0);
            r->saved.assign((size_t)std::max(0, n), Animo::ImageState{});
            r->cur = -1;
            if (currentFrame) {
                r->cur = cur;
                if (cur >= 0 && cur < n && !r->done[cur]) {
                    r->done[cur] = 1;
                    backupImage(an, r, cur);  // FUN_1008ce50 (vtable 0x44)
                }
            } else {
                for (int i = 0; i < n; i++) {
                    r->cur = i;
                    backupImage(an, r, i);
                    r->done[i] = 1;
                }
            }
        }
        // FUN_1008c620 (vtable 0x2c): the current image, or every image
        if (currentFrame) filterImage(an, cur);
        else
            for (int i = 0; i < an->numImages(); i++) filterImage(an, i);
        an->updateWithCurrentFrame();
        // CPlayable::addNotifier: the frame change observer (FUN_1008d410). it finds its record
        // by the graphics object (vt 0x1c find of playable - 0x158, the CAnimo), so a player
        // shared with another ANIMO is found whichever object linked it
        observe(r, an);
        an->set(an->image, false);
        return;
    }
    // any other graphics object: e +0x1c 0, CANUNDO: one backup (vt 0x3c 0x1008d670), then the
    // kernel on the object itself
    auto* im = dynamic_cast<Image*>(d);
    if (!im) {
        // a graphics object of no kind gobjOther knows (a MOVIE's CMovie) is not modelled here
        if (!gobjOther(d)) {
            if (strictMode()) strictCrash("CGraphStaticFilter::apply 0x1008cf40 (a graphics object the port does not model)");
            return;
        }
        // TEXT, CANVAS, PATTERN, VIRTUALGRAPHICSOBJECT and the CANVAS_OBSERVER's screen (its +0x44
        // null, so the kernel reads through null: filterOther's strict stop): backup one (vt 0x3c 0x1008d670) keeps
        // GetDataPtr, +0xb0, Size and GetPosition (FUN_1008ce50), then applyImage
        r->cur = 0;
        if (canUndo) {
            r->backups = true;
            r->gobjBmp = gobjDataRef(d);
            r->gobjSame = kind == Kind::Negative;
            gobjSize(d, r->gobjW, r->gobjH);
            gobjPosition(d, r->gobjX, r->gobjY);
        }
        filterOther(d);
        return;
    }
    r->cur = 0;
    if (canUndo) {
        r->backups = true;
        if (kind == Kind::Negative) im->writableBitmap();
        r->imgBmp = im->bitmapRef();
        r->imgOwned = im->bitmapOwned();
        r->imgX = im->x;
        r->imgY = im->y;
    }
    filterImageObject(im);
}

// the frame change observer of a record's animo (link, above; a save state's load)
void StaticFilter::observe(Record* r, Animo* an) {
    std::weak_ptr<int> alive = alive_;
    an->addObserver(r, [this, an, alive](int code) {
        if (code != 2 || alive.expired()) return;
        if (Record* rr = find(static_cast<gfx::Drawable*>(an))) onFrame(rr, an);
    });
}

// FUN_1008d410: the animo shows another image; with CURRENTFRAME and backups the image left
// is restored and the new one filtered
void StaticFilter::onFrame(Record* r, Animo* an) {
    if (engine::game().staticFilterRiu) {
        // riu 0x1006d570, CURRENTFRAME only: e +0x1c = the frame now shown, then done[it] (no CANUNDO test: without
        // backups done[] is null); a frame not done yet is marked, its backup slot (vt 0x3c) taken with CANUNDO and
        // the kernel (vt 0x20) run on it within the animo's clip. the frame left keeps its filtered pixels
        if (!currentFrame) return;
        const int now = an->image;
        if (!r->backups) {
            if (strictMode()) strictCrash("CGraphStaticFilter frame observer 0x1006d570 (done[] null: no CANUNDO at the LINK)");
            return;
        }
        if (now < 0 || now >= (int)r->done.size()) {
            if (strictMode()) strictCrash("CGraphStaticFilter frame observer 0x1006d570 (done[] past its frames)");
            return;
        }
        r->cur = now;
        if (r->done[(size_t)now]) return;
        r->done[(size_t)now] = 1;
        if (canUndo) backupImage(an, r, now);
        r->ran = geometry();
        filterImage(an, now);
        return;
    }
    // riwc 0x100aa0c0 and ric 0x100a1380 have no e +8 test: done[] (null without the arrays) read at the new image
    if (currentFrame && !r->backups && engine::game().staticFilterNoBackupTest && strictMode())
        strictCrash("CGraphStaticFilter frame notifier riwc 0x100aa0c0 / ric 0x100a1380 (no done[]: CANUNDO false at the LINK)");
    if (!currentFrame || !r->backups) return;
    int now = an->image;
    if (now < 0 || now >= (int)r->done.size() || r->done[now]) return;
    if (r->cur != -1 && r->cur < (int)r->done.size() && r->done[r->cur]) {
        // packed (e +0x20[cur] == 4): pack(1), never here; else CANUNDO: FUN_1008ca40 (vtable 0x34)
        if (canUndo) restoreImage(an, r->cur, r->saved[r->cur], true, "CGraphStaticFilter restore slot 0x1008ca40 (freed data)");
        r->done[r->cur] = 0;
    }
    r->cur = now;
    r->done[now] = 1;
    if (canUndo) backupImage(an, r, now);
    r->ran = geometry();
    filterImage(an, now);
}

// FUN_1005aaa0 (vtable 0x10) -> FUN_1008d0e0 (vtable 0x14)
void StaticFilter::unlink(Record* r) {
    if (!r) return;
    const bool animo = r->obj && r->obj->type() == TAnimo;
    Animo* an = animo ? dynamic_cast<Animo*>(r->gfx) : nullptr;
    // Invalidate, CPlayable::removeNotifier, clearLastRefreshed: the screen is drawn whole here
    if (an) an->removeObserver(r);
    // riu's unlink 0x1006d2c0: out of the list, removeNotifier, then with CANUNDO restore all (vt 0x30) for an ANIMO,
    // restore one (vt 0x2c) for the rest, the record deleted; no restore of the current frame first and no pack test
    const bool riu = engine::game().staticFilterRiu;
    bool freed = false;
    // riwc 0x100a9d80 and ric's removeRecord 0x100a1050 have no e +8 test: no arrays (CANUNDO false at the LINK), e +0x1c
    // 0, done[0] read at null
    if (currentFrame && an && !r->backups && engine::game().staticFilterNoBackupTest && strictMode())
        strictCrash("CGraphStaticFilter::removeRecord riwc 0x100a9d80 / ric 0x100a1050 (no done[]: CANUNDO false at the LINK)");
    if (!riu && currentFrame && an && r->backups && r->cur != -1 && r->cur < (int)r->done.size() && r->done[r->cur]) {
        // GetFrame(cur) pack(1); CANUNDO: FUN_1008c850 (vtable 0x30) with !packed, which frees
        // every array but done[]
        if (canUndo) {
            restoreImage(an, r->cur, r->saved[r->cur], true, "CGraphStaticFilter restore one 0x1008c850 (freed data)");
            freed = true;
        }
        r->done[r->cur] = 0;
    }
    // CANUNDO read again now
    if (canUndo) {
        if (an) {
            // FUN_1008cbd0 (vtable 0x38) with animo +0xc4 == 0: only then are the frames still
            // marked restored. without backups (CANUNDO set after the LINK) done[] is null
            if (riu || an->packState() == 0) {
                const int n = an->numImages();
                if (!r->backups && n > 0) {
                    if (strictMode()) strictCrash("CGraphStaticFilter restore all 0x1008cbd0 (no done[]: CANUNDO set after the LINK)");
                } else if (r->backups) {
                    for (int i = 0; i < n && i < (int)r->done.size(); i++)
                        if (r->done[(size_t)i]) {
                            if (freed && strictMode()) strictCrash("CGraphStaticFilter restore all 0x1008cbd0 (freed arrays)");
                            restoreImage(an, i, r->saved[(size_t)i], true, "CGraphStaticFilter restore all 0x1008cbd0 (freed data)");
                        }
                }
            }
            an->set(an->image, false);
            // CURRENTFRAME 0: the animo's pack(1), nothing packed here
        } else if (auto* im = dynamic_cast<Image*>(r->gfx)) {
            // FUN_1008c850 (vtable 0x30) with 1: data[cur] read through null without backups
            if (!r->backups) {
                if (strictMode()) strictCrash("CGraphStaticFilter restore one 0x1008c850 (no backups: CANUNDO set after the LINK)");
            } else {
                if (r->imgBmp && im->bitmapRef() == r->imgBmp && strictMode())
                    strictCrash("CGraphStaticFilter restore one 0x1008c850 (freed data)");
                im->setBitmapRef(r->imgBmp, r->imgOwned);
                if (capGeometry()) {
                    im->x = r->imgX;
                    im->y = r->imgY;
                }
            }
        } else if (gobjOther(r->gfx)) {
            // FUN_1008c850 (vtable 0x30) with 1: the current data deleted, +0x44 / +0xb0 the kept
            // ones; geometry: setSize (vt 0xd0) and SetPosition (vt 0x60) of the kept
            if (!r->backups) {
                if (strictMode()) strictCrash("CGraphStaticFilter restore one 0x1008c850 (no backups: CANUNDO set after the LINK)");
            } else {
                // NEGATIVE changed the kept buffer itself: deleting the current one frees it
                if (r->gobjSame && r->gobjBmp && gobjData(r->gfx)) {
                    if (strictMode()) strictCrash("CGraphStaticFilter restore one 0x1008c850 (freed data)");
                } else {
                    gobjSetData(r->gfx, r->gobjBmp);
                }
                if (capGeometry()) {
                    gobjSetSize(r->gfx, r->gobjW, r->gobjH);
                    gobjSetPosition(r->gfx, r->gobjX, r->gobjY);
                }
            }
        }
    }
    for (auto it = records_.begin(); it != records_.end(); ++it)
        if (it->get() == r) {
            records_.erase(it);
            break;
        }
}

// the settings' vt 0 (key, value): the kind's own keys, then CGraphStaticFilterSettings
// 0x1008b8d0 (CANUNDO, CURRENTFRAME), then CGraphFilterSettingsIfc 0x1005a820 (ONEATTIME); names
// by operator== (case sensitive), toBool equals "true" ignoring case
void StaticFilter::setProperty(const std::string& k, const std::string& v) {
    auto toBool = [](const std::string& s) { return script::equalsIgnoreCase(s, "TRUE"); };
    if (engine::game().staticFilterRiu) {
        // riu: ROTATE 0x1006da20 ANGLE, SCALE 0x1006db50 FACTORX / FACTORY, BLUR 0x1006d6e0 SIZE, COLORCHANNEL
        // 0x1006d920 CHANNELS (GRAYSCALE and NEGATIVE none), then the base 0x1006c800: CANUNDO, CURRENTFRAME
        // (CXString::toBool); no ONEATTIME, SMOOTH or BYCENTER
        switch (kind) {
        case Kind::ColorChannel:
            if (k == "CHANNELS") return void(channels = v);
            break;
        case Kind::Blur:
            if (k == "SIZE") return void(blurSize = script::toNumber(v));
            break;
        case Kind::Rotate:
            if (k == "ANGLE") return void(angle = script::toDouble(v));
            break;
        case Kind::Scale:
            if (k == "FACTORX") return void(factorX = script::toDouble(v));
            if (k == "FACTORY") return void(factorY = script::toDouble(v));
            break;
        default: break;
        }
        if (k == "CANUNDO") canUndo = toBool(v);
        else if (k == "CURRENTFRAME") currentFrame = toBool(v);
        return;
    }
    switch (kind) {
    case Kind::ColorChannel:  // 0x1008bb60
        if (k == "CHANNELS") return void(channels = v);
        break;
    case Kind::Blur:  // 0x1008ba30
        if (k == "SIZE") return void(blurSize = script::toNumber(v));
        break;
    case Kind::Rotate:  // 0x1008bda0; ric's 0x100a19b0 has ANGLE alone
        if (k == "ANGLE") return void(angle = script::toDouble(v));
        if (k == "SMOOTH" && !engine::game().staticFilterKeysRiwcRic) return void(smooth = script::toNumber(v));
        break;
    case Kind::Scale:  // 0x1008bf00; ric's 0x100a1ad0 has FACTORX and FACTORY alone
        if (k == "FACTORX") return void(factorX = script::toDouble(v));
        if (k == "FACTORY") return void(factorY = script::toDouble(v));
        if (engine::game().staticScaleNoByCenter) break;
        if (k == "BYCENTER") return void(byCenter = toBool(v));
        if (k == "SMOOTH" && !engine::game().staticFilterKeysRiwcRic) return void(scaleSmooth = script::toNumber(v));
        break;
    case Kind::RandomJitter:  // 0x1008bc80
        if (k == "MAXJITTER") return void(maxJitter = script::toNumber(v));
        break;
    case Kind::Waves:  // 0x1008c0b0
        if (k == "AMPLITUDE") return void(amplitude = script::toNumber(v));
        if (k == "DENSITY") return void(density = script::toDouble(v));
        if (k == "OFFSET") return void(offset = script::toNumber(v));
        break;
    default: break;
    }
    if (k == "CANUNDO") canUndo = toBool(v);
    else if (k == "CURRENTFRAME") currentFrame = toBool(v);
    // every dll: the base settings' else (N 0x1008b8d0, riwc 0x100a9000, ric 0x100a02d0) goes to the filter settings
    // (riwc 0x10071a70, ric 0x1006c890), which take ONEATTIME into +8
    else if (k == "ONEATTIME") oneAtTime = toBool(v);
}

// CMC_StaticFilter_Runner::run N 0x1008f410 / W 0x1008f8a0: 1 SETPROPERTY 0x1008efb0, 2 LINK
// 0x1008f070, 3 UNLINK 0x1008f180; any other id returns 0 and does nothing (CMC_Runner::run is
// not called)
Value StaticFilter::call(script::Ctx& ctx, const std::string& m, script::Args& a) {
    Container* c = ctx.cont ? ctx.cont : container_;
    // getParameter (runner vt 0x40) reads past the vector for a missing argument
    auto arg = [&](size_t i) -> std::string {
        if (i >= a.size()) {
            if (strictMode()) strictCrash("CMC_Runner::getParameter 0x1007e540 (STATICFILTER)");
            return "";
        }
        return a[i].toStr();
    };
    if (m == "LINK") {
        // getParameterString(0), the container's getObject, getGraphicsObject; set: Invalidate,
        // +0x48 vt 8 (graphics object, object), Invalidate
        std::string n = arg(0);
        Object* o = c ? c->getObject(n) : nullptr;
        gfx::Drawable* d = c ? graphicsObject(c, n) : nullptr;
        if (!d) return {};
        if (!supported()) return nullFilter("CMC_StaticFilter_Runner::link 0x1008f117 (+0x48 null)"), Value{};
        link(d, o);
        return {};
    }
    if (m == "UNLINK") {
        std::string n = arg(0);
        gfx::Drawable* d = c ? graphicsObject(c, n) : nullptr;
        if (!d) return {};
        if (!supported()) return nullFilter("CMC_StaticFilter_Runner::unlink 0x1008f1b3 (+0x48 null)"), Value{};
        unlink(find(d));
        return {};
    }
    if (m == "SETPROPERTY") {
        // both parameters first (no argc test), then +0x48's setProperty 0x1005d4b0, which reads
        // its +8 settings
        std::string k = arg(0), v = arg(1);
        if (!supported()) return nullFilter("CGraphFilterIfc::setProperty 0x1005d4d4 (+0x48 null)"), Value{};
        setProperty(k, v);
        return {};
    }
    return {};
}

}
