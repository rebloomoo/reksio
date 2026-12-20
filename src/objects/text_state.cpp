// FONT and TEXT in a save state (engine/state/registry.h).
//
// FONT, version 1: the CFontCollection's own CSimpleFont6 fields, then a count and the same for every DEF_ font in
// property order. a CSimpleFont6: the strip (+0x44: 0 its file's, 1 one colour and which, 2 its pixels as a PIXL id), +0x16c family, +0x17c
// style, +0x18c size, +0x190 the default colour, +0x194 the colour, +0xf8 opacity, +0x58 the clip. the strip's
// other pixels and the metrics are the fnt file's, read by the start.
//
// TEXT, version 1: the FONT object its collection is (+0x158, a path), the CText6 part (below), the destiny's size
// (+0x2c), FONT (+0x84), the colour as a pixel, visible (+0x154), PRIORITY, the DRAWONTO targets, +0x44 (a PIXL id), then every line
// (+0x1a4: absent after a line break, else a CText6 part), the hypertext rows (+0x19c) as the lines they belong to,
// the CGraphicsObject's validation queue (+0x144) as names with its two marks, whether the canvas has it and at
// what priority; last the element's three strings, told apart from the start's.
// a CText6 part: its font (none, the text's, another FONT), +0x15c the text as kept (colour wrapped), +0x170 the
// justify rect, +0x184 / +0x180 the justifies, +0x194 the colour, +0x199, +0x7c / +0x80 the position, +0x38 / +0x3c
// the size, +0xf8 opacity, +0x58 the clip, the format codes (+0x188: mode, text, the font as its place in the
// collection, width, name, colour), the hypertext row (*+0x19c: first word, y range, each word's x range and
// colour with the "a Redraw wrote it" marks). the codes and lines are stored, not split again: Text::setFont keeps
// lines of the old font, a redraw moves them, SETWORDCOLOR colours words
#include "objects/text_state.h"

#include "engine/runtime.h"
#include "engine/state/pixels.h"
#include "objects/gfx_state.h"
#include "objects/misc.h"
#include "objects/object_state.h"

namespace bloomoo::engine::state {

using objects::Font;
using objects::FontCollection;
using objects::SimpleFont;
using objects::Text;
using objects::TextLine;

template <>
struct StateIo<Font> {
    static void saveFont(SaveCtx& c, Writer& w, const SimpleFont& f, const std::string& who) {
        // setColor fills every pixel of the strip with one value; anything else is the file's or create's
        const auto& px = f.bmp.px;
        const bool files = !f.fnt || px == f.fnt->bmp.px;
        bool filled = !files && !px.empty();
        for (size_t i = 1; filled && i < px.size(); i++) filled = px[i] == px[0];
        w.u8(files ? 0 : filled ? 1 : 2);
        w.u16(files || px.empty() ? 0 : px[0]);
        // (w1 types) a strip that is neither: its pixels
        if (!files && !filled) w.u32(putPixels(c, &f.bmp));
        // no engine code copies a CSimpleFont6 or calls its create (the exports' only callers are the tests): a
        // copy shares its strip with fonts outside every FONT, a created one has letters of no fnt file
        if (f.share_) c.notSerialized("a copied CSimpleFont6, which shares its strip (" + who + ")");
        if (!f.createdAnimos_.empty()) c.notSerialized("a CSimpleFont6 made by create, with the CAnimo it keeps (" + who + ")");
        w.str(f.family), w.str(f.style);
        w.i32(f.size), w.i32(f.defColor), w.i32(f.color);
        w.u8(f.opacity);
        putRect(w, f.clip);
    }
    static void loadFont(LoadCtx& c, Reader& r, SimpleFont& f) {
        uint8_t strip = r.u8();
        uint16_t fill = r.u16();
        if (strip == 2) {
            if (auto b = getPixels(c, r.u32())) f.bmp = *b;
        } else if (strip == 1) std::fill(f.bmp.px.begin(), f.bmp.px.end(), fill);
        else if (f.fnt) f.bmp.px = f.fnt->bmp.px;
        f.family = r.str(), f.style = r.str();
        f.size = r.i32(), f.defColor = r.i32(), f.color = r.i32();
        f.opacity = r.u8();
        f.clip = getRect(r);
    }
    // what the element gives: the fonts with a file, the base font's place
    static std::string made(const Font& o) {
        if (!o.fonts) return "none";
        std::string t;
        int base = -1;
        for (size_t i = 0; i < o.fonts->fonts.size(); i++) {
            const auto& f = o.fonts->fonts[i];
            t += !f ? '-' : f->fnt ? '1' : '0';
            if (f.get() == o.fonts->base) base = (int)i;
        }
        return t + " " + std::to_string(base) + (*o.fonts->fonts.deleted ? " deleted" : "");
    }

    static void save(SaveCtx& c, Writer& w, const Font& o) {
        const std::string path = c.pathOf(&o);
        w.str(made(o));
        if (!o.fonts) return;
        saveFont(c, w, *o.fonts, path);
        w.u32((uint32_t)o.fonts->fonts.size());
        for (size_t i = 0; i < o.fonts->fonts.size(); i++) {
            const auto& f = o.fonts->fonts[i];
            w.flag(f != nullptr);
            if (f) saveFont(c, w, *f, path + " font " + std::to_string(i));
        }
    }
    static void load(LoadCtx& c, Reader& r, Font& o) {
        std::string was = r.str();
        c.sameAsStart("the fonts of " + c.pathOf(&o) + " as serialize made them", was, made(o));
        if (!o.fonts || was != made(o)) return;
        loadFont(c, r, *o.fonts);
        uint32_t n = r.u32();
        for (uint32_t i = 0; i < n && !r.bad; i++) {
            if (!r.flag()) continue;
            if (i < o.fonts->fonts.size() && o.fonts->fonts[i]) loadFont(c, r, *o.fonts->fonts[i]);
            else r.bad = true;
        }
    }
};

template <>
struct StateIo<Text> {
    // the FONT object whose collection f is
    static std::string fontPath(SaveCtx& c, const SimpleFont* f, const std::string& who) {
        if (!f) return {};
        for (auto& [path, o] : c.index.list)
            if (auto* fo = dynamic_cast<Font*>(o); fo && fo->fonts.get() == f) return path;
        c.notSerialized("a text whose font is no FONT object's (" + who + ")");
        return "?";
    }
    static std::shared_ptr<SimpleFont> fontAt(LoadCtx& c, const std::string& path) {
        auto* fo = dynamic_cast<Font*>(c.object(path));
        return fo ? std::static_pointer_cast<SimpleFont>(fo->fonts) : nullptr;
    }

    static void saveLine(SaveCtx& c, Writer& w, const TextLine& l, const SimpleFont* own, const std::string& who) {
        w.u8(!l.font ? 0 : l.font.get() == own ? 1 : 2);
        if (l.font && l.font.get() != own) w.str(fontPath(c, l.font.get(), who));
        w.str(l.text);
        putRect(w, l.rect);
        w.i32(l.hjust), w.i32(l.vjust), w.i32(l.colorRaw);
        w.flag(l.htDirty);
        w.i32(l.posX), w.i32(l.posY), w.i32(l.width), w.i32(l.height);
        w.u8(l.opacity);
        putRect(w, l.clip);
        // a code's font is one of the collection's (parseText takes them from it), or the collection, or none
        const auto* coll = l.font && l.font->isMultifont() ? static_cast<const FontCollection*>(l.font.get()) : nullptr;
        w.u32((uint32_t)l.codes.size());
        for (auto& k : l.codes) {
            int32_t at = k.font ? -3 : -1;
            if (k.font && k.font == l.font.get()) at = -2;
            for (size_t i = 0; coll && at == -3 && i < coll->fonts.size(); i++)
                if (coll->fonts[i].get() == k.font) at = (int32_t)i;
            if (at == -3) c.notSerialized("a format code whose font is not of the text's collection (" + who + ")");
            w.i32(k.mode);
            w.str(k.text);
            w.i32(at);
            w.i32(k.width);
            w.str(k.name);
            w.i32(k.color);
        }
        w.flag(l.ht != nullptr);
        if (!l.ht) return;
        w.i32(l.ht->first), w.i32(l.ht->y0), w.i32(l.ht->y1);
        w.flag(l.ht->rowSet);
        w.u32((uint32_t)l.ht->words.size());
        for (auto& x : l.ht->words) w.i32(x.x0), w.i32(x.x1), w.i32(x.color), w.flag(x.x0Set), w.flag(x.x1Set);
    }

    static void loadLine(LoadCtx& c, Reader& r, TextLine& l, const std::shared_ptr<SimpleFont>& own) {
        uint8_t font = r.u8();
        l.font = font == 0 ? nullptr : font == 1 ? own : fontAt(c, r.str());
        l.text = r.str();
        l.rect = getRect(r);
        l.hjust = r.i32(), l.vjust = r.i32(), l.colorRaw = r.i32();
        l.htDirty = r.flag();
        l.posX = r.i32(), l.posY = r.i32(), l.width = r.i32(), l.height = r.i32();
        l.opacity = r.u8();
        l.clip = getRect(r);
        auto* coll = l.font && l.font->isMultifont() ? static_cast<FontCollection*>(l.font.get()) : nullptr;
        l.codes.clear();
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            objects::TextCode k;
            k.mode = r.i32();
            k.text = r.str();
            int32_t at = r.i32();
            k.width = r.i32();
            k.name = r.str();
            k.color = r.i32();
            if (at == -2) k.font = l.font.get();
            else if (at >= 0 && coll && (size_t)at < coll->fonts.size()) k.font = coll->fonts[(size_t)at].get();
            else if (at != -1) r.bad = true;
            l.codes.push_back(std::move(k));
        }
        l.ht.reset();
        if (!r.flag()) return;
        l.ht = std::make_shared<objects::HtInfo>();
        l.ht->first = r.i32(), l.ht->y0 = r.i32(), l.ht->y1 = r.i32();
        l.ht->rowSet = r.flag();
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            objects::HtWord x;
            x.x0 = r.i32(), x.x1 = r.i32(), x.color = r.i32(), x.x0Set = r.flag(), x.x1Set = r.flag();
            l.ht->words.push_back(x);
        }
    }

    static std::string made(const Text& t) { return t.vjustProp + "|" + t.hjustProp + "|" + t.rectProp + (t.singleLine ? "|1" : "|0"); }

    static void save(SaveCtx& c, Writer& w, const Text& t, const std::string& who) {
        w.str(fontPath(c, t.font.get(), who));
        saveLine(c, w, t, t.font.get(), who);
        w.i32(t.destW), w.i32(t.destH);
        w.str(t.fontName);
        w.u16(t.color);
        w.flag(t.visible);
        w.i32(t.priority);
        w.u32((uint32_t)t.drawnOnto.size());
        for (auto& [name, priority] : t.drawnOnto) w.str(name), w.i32(priority);
        // (w1 types) +0x44 / +0xb0, the pixels a filter gave it
        w.u32(putPixels(c, t.gobjData.get()));
        w.u32((uint32_t)t.lines.size());
        for (auto& l : t.lines) {
            w.flag(l != nullptr);
            if (l) saveLine(c, w, *l, t.font.get(), who);
        }
        w.u32((uint32_t)t.htLines.size());
        for (const objects::HtInfo* h : t.htLines) {
            int32_t at = h ? -2 : -1;
            for (size_t i = 0; h && i < t.lines.size(); i++)
                if (t.lines[i] && t.lines[i]->ht.get() == h) at = (int32_t)i;
            if (at == -2) c.notSerialized("a hypertext row of no line (" + who + ")");
            w.i32(at);
        }
        w.u32((uint32_t)t.validationQueue.size());
        for (const gfx::Drawable* d : t.validationQueue) putGfx(c, w, d, "the validation queue of " + who);
        w.flag(t.hasBackup), w.flag(t.deletedByDll);
        gfx::Canvas& cv = c.rt.canvas();
        w.flag(cv.contains(&t));
        w.i32(cv.priority(&t));
        w.str(made(t));
    }

    static void load(LoadCtx& c, Reader& r, Text& t, const std::string& who) {
        std::shared_ptr<SimpleFont> font = fontAt(c, r.str());
        loadLine(c, r, t, font);
        t.destW = r.i32(), t.destH = r.i32();
        t.fontName = r.str();
        t.color = r.u16();
        t.visible = r.flag();
        t.priority = r.i32();
        t.drawnOnto.clear();
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            std::string name = r.str();
            int priority = r.i32();
            t.drawnOnto.push_back({name, priority});
        }
        t.gobjData = getPixels(c, r.u32());
        t.lines.clear();
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            if (!r.flag()) {
                t.lines.push_back(nullptr);
                continue;
            }
            auto l = std::make_unique<TextLine>();
            l->depth = t.depth;
            loadLine(c, r, *l, font);
            t.lines.push_back(std::move(l));
        }
        t.htLines.clear();
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            int32_t at = r.i32();
            if (at >= 0 && ((size_t)at >= t.lines.size() || !t.lines[(size_t)at])) r.bad = true;
            t.htLines.push_back(at >= 0 && !r.bad ? t.lines[(size_t)at]->ht.get() : nullptr);
        }
        t.validationQueue.clear();
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) t.validationQueue.push_back(getGfx(c, r));
        t.hasBackup = r.flag(), t.deletedByDll = r.flag();
        bool onCanvas = r.flag();
        int canvasPriority = r.i32();
        std::string was = r.str();
        if (r.bad) return;
        c.sameAsStart("the text " + who + " as serialize made it", was, made(t));
        gfx::Canvas& cv = c.rt.canvas();
        if (onCanvas != cv.contains(&t)) c.notSerialized("the text " + who + " put on or taken off the canvas by a script");
        // SETPRIORITY queues it again (CRefreshScreen::SetPriority): the same call for another priority than the start's
        else if (onCanvas && cv.priority(&t) != canvasPriority) cv.setPriority(&t, canvasPriority);
    }

    static void save(SaveCtx& c, Writer& w, const Text& t) { save(c, w, t, c.pathOf(&t)); }
    static void load(LoadCtx& c, Reader& r, Text& t) { load(c, r, t, c.pathOf(&t)); }
};

void saveText(SaveCtx& c, Writer& w, const Text& t, const std::string& who) { StateIo<Text>::save(c, w, t, who); }
void loadText(LoadCtx& c, Reader& r, Text& t, const std::string& who) { StateIo<Text>::load(c, r, t, who); }

void registerTextState(Registry& reg) {
    reg.type<Font>("FONT", 1, kObjs);
    reg.type<Text>("TEXT", 1, kObjs);
}

}
