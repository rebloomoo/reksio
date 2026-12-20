#pragma once
// risp (PIKLib61): CText5 0x10057870..0x10058ed0 and CMultilineText5 0x10058260..0x10058e80 are the same code (risp-text,
// squashed compare; setJustify 0x10058b80 read in the listing). unreachable in risp: their makers CText5 /
// CMultilineText5(CWindow*, CMElement*, CUnit6*) 0x10057c10 / 0x10058340 are called from CUnit6::resolveObjects
// 0x1005def0 only, which CUnit6(CWindow*, CXString) 0x1005cc10 calls (0x1005cfaa) after chDir into COMMON_FOLDER and
// FileExists; RiSP-piklib61 ships no COMMON folder
// CText5 and CMultilineText5 of riu (RiU-piklib71/PIKLIB71.dll): a line of CFont5 letters and a word wrapped stack
// of such lines, both CGraphicsObjects drawn by their own Redraw. the other games' dlls have neither class.
// unreachable in riu: no code of PIKLIB71 or ReksioUfo.exe makes either one (the ctors' only references are the
// export table and CMultilineText5::setText(CXArray*) 0x10098d50, itself only exported; the census's reach closure).
// read with rea ghidra, the decompiles and the listings
#include "gfx/surface.h"
#include "gfx/xrect.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace bloomoo::objects {

class Container;
class Font5;

// what the two classes use of PIKLIB71's CGraphicsObject (0x118 bytes): ctor 0x10023a10 (window +0x18, the
// refresh screen +0x1c 0, the destiny +0x20 0, +0x48 1, +0xec 0, +0x108 0), SetDestiny 0x100265b0, Invalidate
// 0x10025b60. the vtable slots the classes fill are virtual here
class GraphicsObject71 {
public:
    explicit GraphicsObject71(Container* window) : window(window) {}
    virtual ~GraphicsObject71() = default;
    GraphicsObject71(const GraphicsObject71&) = default;
    GraphicsObject71& operator=(const GraphicsObject71&) = default;

    // vt 0x28 setPosition(int, int) 0x10098fc0 (one body for CText5 and CMultilineText5): vt 0x2c with the point
    void setPosition(int x, int y) { setPositionAt(gfx::xrect::Point{x, y}); }
    // vt 0x2c setPosition(CXPoint)
    virtual void setPositionAt(gfx::xrect::Point p) = 0;
    // vt 0x50 Redraw
    virtual void redraw() = 0;
    // vt 0x80 GetBoundingBox
    virtual gfx::Rect getBoundingBox() const = 0;
    // vt 0x94 Invalidate 0x10025b60: with a window and a refresh screen (+0x1c): +0x108 = 1 and
    // CRefreshScreen::Invalidate(GetBoundingBox()). the model keeps the rects it would be handed
    void invalidate();
    // SetDestiny 0x100265b0: +0x20 = d unless the byte +0xec is set
    void setDestiny(gfx::Surface* d) {
        if (!destinyLocked) destiny = d;
    }

    Container* window = nullptr;        // +0x18
    void* refresh = nullptr;            // +0x1c, 0 from the ctor and set by nothing of the two classes
    gfx::Surface* destiny = nullptr;    // +0x20
    uint8_t visible = 1;                // +0x48
    uint8_t destinyLocked = 0;          // +0xec
    uint8_t invalid = 0;                // +0x108
    bool onCanvas = false;              // risp's element ctors: put on the window's refresh screen (CRefreshScreen <<)
    std::vector<gfx::Rect> invalidated;  // what CRefreshScreen::Invalidate was given
};

// CText5 (0x150): +0x118 the text, +0x124 / +0x128 the two justify values, +0x12c the rect, +0x140 / +0x144 the
// position inside the rect, +0x148 the font, +0x14c the space between letters
class Text5 : public GraphicsObject71 {
public:
    // CText5(CWindow*) 0x10097cc0: "" text, both justify values 2, the rect and position 0, no font, spacing 2,
    // then setDefaultFont
    explicit Text5(Container* window);
    // the members alone (risp's element ctor 0x10057c10 sets them inline and calls no setDefaultFont)
    struct MembersOnly {};
    Text5(Container* window, MembersOnly) : GraphicsObject71(window) {}
    // CText5(CWindow*, CXString) 0x10097df0: the same members, then setText and only then setDefaultFont: setText
    // calls setJustify, which asks the null font (getAlphabetHeight reads +0x28 of null): a crash in the dll
    Text5(Container* window, const std::string& s);
    // CText5(CWindow*, CXString, CXPoint) 0x10097f90: setText (the same crash), setPosition(p), setDefaultFont
    Text5(Container* window, const std::string& s, gfx::xrect::Point p);
    // CText5(CWindow*, CXString, CXRect, _justify, _justify) 0x10098150: +0x124 and +0x128 both the second
    // justify value (listing 0x10098209..0x10098213), setText (the same crash), setJustify(rect, first, second),
    // setDefaultFont
    Text5(Container* window, const std::string& s, const gfx::Rect& r, int justify1, int justify2);
    // the compiler's copy ctor 0x1001a080 and operator= 0x1001a3b0: CGraphicsObject memberwise, the text deep, the
    // rest dword by dword (the font is shared, not owned)
    Text5(const Text5&) = default;
    Text5& operator=(const Text5&) = default;
    // ~CText5 0x1001a690: the text freed, ~CGraphicsObject
    ~Text5() override = default;

    // setDefaultFont 0x10098320: the window's application (+0x30) default font (getDefaultFont 0x1009cab0,
    // +0x20); a null one leaves the font as it is
    void setDefaultFont();
    // setFont 0x10098340: +0x148
    void setFont(Font5* f) { font = f; }
    // setText(CXString) 0x10098350: Invalidate, +0x118 = s, setJustify(+0x12c, +0x124, +0x128), Invalidate
    void setText(const std::string& s);
    // vt 0x2c setPosition(CXPoint) 0x100983f0: +0x140, +0x144
    void setPositionAt(gfx::xrect::Point p) override {
        posX = p.x;
        posY = p.y;
    }
    // vt 0x78 getPosition 0x10098410: +0x140, +0x144
    gfx::xrect::Point getPosition() const { return {posX, posY}; }
    // setJustify(CXRect, _justify, _justify) 0x10098430: w = r - l, h = b - t, len = getLengthInPixels, ah = the
    // font's getAlphabetHeight; x: second 1 w - len, 2 (w - len) / 2, else 0; y: first 2 (h - ah) / 2, 4 h - ah,
    // else 0 (the halves cut towards 0); vt 0x28 setPosition(x, y), +0x128 = second, +0x124 = first, +0x12c = r
    void setJustify(const gfx::Rect& r, int justify1, int justify2);
    // vt 0x50 Redraw 0x10098530: when +0x48 is 1: the font's +0x2c (its destiny) = +0x20; over the text's
    // length: a ' ' moves on by the width of 'A' less 3, a letter is drawLetter(+0x140 + rect left + x, +0x144 +
    // rect top) and moves on by what it returns, less 1, plus +0x14c
    void redraw() override;
    // getLengthInPixels 0x100985c0: a ' ' counts the width of 'A', a letter its width plus +0x14c (not the
    // advance Redraw takes)
    int getLengthInPixels() const;
    // move(int, int) 0x10098620: nothing for (0, 0), else Invalidate, the position moved, Invalidate. move(CXPoint)
    // 0x1001a060 calls it
    void move(int dx, int dy);
    void move(gfx::xrect::Point p) { move(p.x, p.y); }
    // vt 0x80 GetBoundingBox 0x10098670: the rect moved by the position
    gfx::Rect getBoundingBox() const override;
    // setSpaceWidth 0x1001a050: +0x14c
    void setSpaceWidth(int w) { spaceWidth = w; }
    // getText 0x100993a0: a copy of +0x118
    std::string getText() const { return text; }

    std::string text;    // +0x118
    int justify1 = 2;    // +0x124
    int justify2 = 2;    // +0x128
    gfx::Rect rect;      // +0x12c (+0x130..+0x13c)
    int posX = 0;        // +0x140
    int posY = 0;        // +0x144
    Font5* font = nullptr;  // +0x148
    int spaceWidth = 2;  // +0x14c
};

// CMultilineText5 (0x150): +0x118 a CXVector of CText5 lines, +0x11c / +0x120 the justify values, +0x124 the font,
// +0x128 the gap between lines, +0x12c the space between letters, +0x130 the rect, +0x144 the text
class MultilineText5 : public GraphicsObject71 {
public:
    // the CXVector(0x65, 0.75) 0x100a61e0 of +0x118. its deleting dtor frees the vector, not the lines in it
    struct Lines {
        std::vector<Text5*> v;
        bool deleted = false;  // the vector was deleted (a copy's dtor deletes it again)
        // the lines the dll leaks (memory only) are freed with the model
        ~Lines() {
            for (Text5* t : v) delete t;
        }
    };

    // CMultilineText5(CWindow*) 0x100986d0: +0x11c / +0x120 2, no font, gap 2, the rect 0, "" text, the vector,
    // +0x12c 2. no setDefaultFont
    explicit MultilineText5(Container* window);
    // the compiler's copy ctor 0x1001a740 and operator= 0x1001aa70: memberwise, the vector pointer too (the two
    // share the lines; the second dtor deletes the vector again), the text deep
    MultilineText5(const MultilineText5&) = default;
    MultilineText5& operator=(const MultilineText5&) = default;
    // ~CMultilineText5 0x10098830: the vector's deleting dtor (the CText5 lines are not deleted), +0x118 0, the
    // text freed
    ~MultilineText5() override;

    // setFont 0x100988c0: +0x124
    void setFont(Font5* f) { font = f; }
    // setDefaultFont 0x10099380: as CText5's
    void setDefaultFont();
    // setText(CXString) 0x100988d0: Invalidate, setText(s, +0x130), setJustify(+0x130, +0x11c, +0x120),
    // Invalidate
    void setText(const std::string& s);
    // setText(CXString, CXRect) 0x100989b0: the words of s (strtok on " " over its copy, up to its first NUL) laid
    // into lines of at most the rect's width: line += " " + word (so the first line starts with a space); when
    // the font's getLengthInPixels(line, +0x12c) passes the width, the line before the word goes to the array
    // and the word starts the next; the last line when it is not empty. then setText(the array), +0x130 = r,
    // +0x144 = s. the array and its strings are deleted after
    void setText(const std::string& s, const gfx::Rect& r);
    // setText(CXArray*) 0x10098d50: every line of the vector deleted (deleting dtor) and the vector emptied (vt
    // 0x48); per string a new CText5(window) (its ctor's setDefaultFont, then setFont(+0x124)) with setText of
    // it, added to the vector; then setSpaceWidth(2)
    void setText(const std::vector<std::string>& lines);
    // vt 0x3c Move(int, int) 0x10098ee0: Invalidate, the rect moved, setJustify(rect, +0x11c, +0x120); no second
    // Invalidate
    void Move(int dx, int dy);
    // vt 0x2c setPosition(CXPoint) 0x10098f60: ah = the font's getAlphabetHeight; line i to (x, y + i * ah) by its
    // vt 0x28 (no gap, the rect left as it is)
    void setPositionAt(gfx::xrect::Point p) override;
    // setJustify(CXRect, _justify, _justify) 0x10099000: ah, n = the line count, w = r - l, top = (b - (n - 1) *
    // gap - t - n * ah) / 2 + t; +0x11c = first, +0x120 = second; per line i: len = its getLengthInPixels, x:
    // second 0 l, 1 r - len (l - len + w), 2 (w - len) / 2 + l, else 0; y: first 2 (ah + gap) * i + top, else 0;
    // its vt 0x28 setPosition(x, y). then +0x130 = r
    void setJustify(const gfx::Rect& r, int justify1, int justify2);
    // vt 0x50 Redraw 0x10099190: with a vector, each line's SetDestiny(+0x20) and Redraw (+0x48 not asked)
    void redraw() override;
    // setSpaceWidth 0x100991e0: +0x12c, and each line's +0x14c
    void setSpaceWidth(int w);
    // getHeightInPixels 0x10099230: (n - 1) * gap + n * ah
    int getHeightInPixels() const;
    // vt 0x80 GetBoundingBox 0x10099270: +0x130
    gfx::Rect getBoundingBox() const override { return rect; }
    // move(int, int) 0x100992b0: the rect moved, nothing else; move(CXPoint) 0x1001a720 calls it
    void move(int dx, int dy);
    void move(gfx::xrect::Point p) { move(p.x, p.y); }
    // getText 0x10099300: a copy of +0x144
    std::string getText() const { return text; }

    std::shared_ptr<Lines> lines;  // +0x118
    int justify1 = 2;              // +0x11c
    int justify2 = 2;              // +0x120
    Font5* font = nullptr;         // +0x124
    int gap = 2;                   // +0x128
    int spaceWidth = 2;            // +0x12c
    gfx::Rect rect;                // +0x130 (+0x134..+0x140)
    std::string text;              // +0x144

private:
    Lines* liveLines(const char* fn) const;
};

}  // namespace bloomoo::objects
