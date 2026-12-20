// CText5 / CMultilineText5 of riu (PIKLIB71), text5_riu_risp.h. a null font is read through by every member that asks
// it (CFont5's +0x28 or +0x2c of null): strictCrash, the guard takes 0 and goes on
#include "objects/text5_riu_risp.h"

#include "engine/engine.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/font5.h"

#include <cstring>

namespace bloomoo::objects {

namespace {
bool noFont(const Font5* f, const char* fn) {
    if (f) return false;
    if (strictMode()) strictCrash(fn);
    return true;
}
int letterWidth(const Font5* f, char c, const char* fn) { return noFont(f, fn) ? 0 : f->getLetterWidth(c); }
int alphabetHeight(const Font5* f, const char* fn) { return noFont(f, fn) ? 0 : f->getAlphabetHeight(); }

// CApplication::getDefaultFont 0x1009cab0 of the window's +0x30
Font5* defaultFont(Container* window, const char* fn) {
    engine::Engine* en = window ? window->engine() : nullptr;
    if (!en) {
        if (strictMode()) strictCrash(fn);
        return nullptr;
    }
    return en->getDefaultFont();
}
}  // namespace

void GraphicsObject71::invalidate() {
    if (!window || !refresh) return;
    invalid = 1;
    invalidated.push_back(getBoundingBox());
}

// ---- CText5 -------------------------------------------------------------------------------------------------

Text5::Text5(Container* w) : GraphicsObject71(w) { setDefaultFont(); }

Text5::Text5(Container* w, const std::string& s) : GraphicsObject71(w) {
    setText(s);
    setDefaultFont();
}

Text5::Text5(Container* w, const std::string& s, gfx::xrect::Point p) : GraphicsObject71(w) {
    setText(s);
    // the direct call 0x100983f0, not the vtable
    Text5::setPositionAt(p);
    setDefaultFont();
}

Text5::Text5(Container* w, const std::string& s, const gfx::Rect& r, int j1, int j2) : GraphicsObject71(w) {
    justify1 = j2;
    justify2 = j2;
    setText(s);
    setJustify(r, j1, j2);
    setDefaultFont();
}

void Text5::setDefaultFont() {
    if (Font5* f = defaultFont(window, "CText5::setDefaultFont 0x10098320 (the window's +0x30 through null)")) setFont(f);
}

void Text5::setText(const std::string& s) {
    invalidate();
    text = s;
    setJustify(rect, justify1, justify2);
    invalidate();
}

void Text5::setJustify(const gfx::Rect& r, int j1, int j2) {
    const int w = r.x1 - r.x0, h = r.y1 - r.y0;
    const int len = getLengthInPixels();
    const int ah = alphabetHeight(font, "CText5::setJustify 0x10098430 (getAlphabetHeight of a null font)");
    int x = 0, y = 0;
    if (j2 == 1) x = w - len;
    else if (j2 == 2) x = (w - len) / 2;
    if (j1 == 2) y = (h - ah) / 2;
    else if (j1 == 4) y = h - ah;
    setPosition(x, y);
    justify2 = j2;
    justify1 = j1;
    rect = r;
}

void Text5::redraw() {
    if (visible != 1) return;
    if (noFont(font, "CText5::Redraw 0x10098530 (the destiny written into a null font)")) return;
    font->setDestiny(destiny);
    int x = 0;
    for (size_t i = 0; i < text.size(); i++) {
        const char c = text[i];
        if (c == ' ') x += font->getLetterWidth('A') - 3;
        else x += font->drawLetter(posX + rect.x0 + x, posY + rect.y0, c) - 1 + spaceWidth;
    }
}

int Text5::getLengthInPixels() const {
    int len = 0;
    for (size_t i = 0; i < text.size(); i++) {
        const char c = text[i];
        if (c == ' ') len += letterWidth(font, 'A', "CText5::getLengthInPixels 0x100985c0 (a null font)");
        else len += letterWidth(font, c, "CText5::getLengthInPixels 0x100985c0 (a null font)") + spaceWidth;
    }
    return len;
}

void Text5::move(int dx, int dy) {
    if (dx == 0 && dy == 0) return;
    invalidate();
    posX += dx;
    posY += dy;
    invalidate();
}

gfx::Rect Text5::getBoundingBox() const { return {rect.x0 + posX, rect.y0 + posY, rect.x1 + posX, rect.y1 + posY}; }

// ---- CMultilineText5 ----------------------------------------------------------------------------------------

MultilineText5::MultilineText5(Container* w) : GraphicsObject71(w), lines(std::make_shared<Lines>()) {}

MultilineText5::~MultilineText5() {
    if (!lines) return;
    if (lines->deleted) {
        // a copy deleted the vector already: the deleting dtor runs on freed memory
        if (strictMode()) strictCrash("~CMultilineText5 0x10098830 (the vector a copy deleted, deleted again)");
        return;
    }
    lines->deleted = true;
}

MultilineText5::Lines* MultilineText5::liveLines(const char* fn) const {
    if (lines && !lines->deleted) return lines.get();
    if (strictMode()) strictCrash(fn);
    return nullptr;
}

void MultilineText5::setDefaultFont() {
    if (Font5* f = defaultFont(window, "CMultilineText5::setDefaultFont 0x10099380 (the window's +0x30 through null)"))
        setFont(f);
}

void MultilineText5::setText(const std::string& s) {
    invalidate();
    setText(s, rect);
    setJustify(rect, justify1, justify2);
    invalidate();
}

void MultilineText5::setText(const std::string& s, const gfx::Rect& r) {
    const char* fn = "CMultilineText5::setText 0x100989b0 (getLengthInPixels of a null font)";
    // the by value copy strtok cuts up: its buffer ends at the first NUL
    std::string buf(s.c_str());
    const int width = r.x1 - r.x0;
    std::vector<std::string> arr;
    std::string line, before;
    size_t p = 0;
    auto token = [&](std::string& out) {
        while (p < buf.size() && buf[p] == ' ') p++;
        if (p >= buf.size()) return false;
        size_t e = buf.find(' ', p);
        if (e == std::string::npos) e = buf.size();
        out = buf.substr(p, e - p);
        p = e < buf.size() ? e + 1 : e;
        return true;
    };
    std::string tok;
    while (token(tok)) {
        before = line;
        line += " ";
        line += tok;
        const int len = noFont(font, fn) ? 0 : font->getLengthInPixels(line, spaceWidth);
        if (len > width) {
            arr.push_back(before);
            line = tok;
        }
    }
    if (!line.empty()) arr.push_back(line);
    setText(arr);
    rect = r;
    text = s;
}

void MultilineText5::setText(const std::vector<std::string>& in) {
    if (lines) {
        if (Lines* l = liveLines("CMultilineText5::setText 0x10098d50 (the vector a copy deleted)")) {
            for (Text5* t : l->v) delete t;
            l->v.clear();
        }
    }
    for (const std::string& s : in) {
        auto* t = new Text5(window);
        t->setFont(font);
        t->setText(s);
        if (Lines* l = liveLines("CMultilineText5::setText 0x10098d50 (vt 0x24 of the vector a copy deleted)"))
            l->v.push_back(t);
        else
            delete t;
    }
    setSpaceWidth(2);
}

void MultilineText5::Move(int dx, int dy) {
    invalidate();
    rect.x1 += dx;
    rect.x0 += dx;
    rect.y1 += dy;
    rect.y0 += dy;
    setJustify(rect, justify1, justify2);
}

void MultilineText5::setPositionAt(gfx::xrect::Point p) {
    const int ah = alphabetHeight(font, "CMultilineText5::setPosition 0x10098f60 (getAlphabetHeight of a null font)");
    Lines* l = liveLines("CMultilineText5::setPosition 0x10098f60 (the vector a copy deleted)");
    if (!l) return;
    int y = p.y;
    for (Text5* t : l->v) {
        t->setPosition(p.x, y);
        y += ah;
    }
}

void MultilineText5::setJustify(const gfx::Rect& r, int j1, int j2) {
    const int w = r.x1 - r.x0;
    const int ah = alphabetHeight(font, "CMultilineText5::setJustify 0x10099000 (getAlphabetHeight of a null font)");
    Lines* l = liveLines("CMultilineText5::setJustify 0x10099000 (the vector a copy deleted)");
    if (!l) return;
    const int n = (int)l->v.size();
    const int top = (r.y1 - (n - 1) * gap - r.y0 - n * ah) / 2 + r.y0;
    justify1 = j1;
    justify2 = j2;
    for (int i = 0; i < n; i++) {
        Text5* t = l->v[(size_t)i];
        const int len = t->getLengthInPixels();
        int x = 0, y = 0;
        if (j2 == 0) x = r.x0;
        else if (j2 == 1) x = r.x0 - len + w;
        else if (j2 == 2) x = (w - len) / 2 + r.x0;
        if (j1 == 2) y = (ah + gap) * i + top;
        t->setPosition(x, y);
    }
    rect = r;
}

void MultilineText5::redraw() {
    if (!lines) return;
    Lines* l = liveLines("CMultilineText5::Redraw 0x10099190 (the vector a copy deleted)");
    if (!l) return;
    for (Text5* t : l->v) {
        t->setDestiny(destiny);
        t->redraw();
    }
}

void MultilineText5::setSpaceWidth(int w) {
    spaceWidth = w;
    Lines* l = liveLines("CMultilineText5::setSpaceWidth 0x100991e0 (the vector a copy deleted)");
    if (!l) return;
    for (Text5* t : l->v) t->spaceWidth = spaceWidth;
}

int MultilineText5::getHeightInPixels() const {
    const int ah = alphabetHeight(font, "CMultilineText5::getHeightInPixels 0x10099230 (getAlphabetHeight of a null font)");
    Lines* l = liveLines("CMultilineText5::getHeightInPixels 0x10099230 (the vector a copy deleted)");
    const int n = l ? (int)l->v.size() : 0;
    return (n - 1) * gap + n * ah;
}

void MultilineText5::move(int dx, int dy) {
    rect.x0 += dx;
    rect.x1 += dx;
    rect.y0 += dy;
    rect.y1 += dy;
}

}  // namespace bloomoo::objects
