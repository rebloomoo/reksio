#pragma once
// CNVLOADER, FONT, TEXT, STATICFILTER
#include "engine/collision.h"
#include "formats/font.h"
#include "gfx/canvas.h"
#include "objects/animo.h"
#include "objects/archive.h"
#include "objects/object.h"

#include <memory>
#include <utility>

namespace bloomoo::engine {
class Engine;
}

namespace bloomoo::gfx {
class GraphicsObject;
}

namespace bloomoo::objects {

class Animo;
class Image;

// CMC_CNVLoader: LOAD(file) brings a cnv's objects into the calling container as a GROUP
// named like the file, RELEASE(file) takes them out again
class CnvLoader : public Object {
public:
    CnvLoader(Container* c, const script::CnvElement* e);
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;

private:
    template <class T>
    friend struct engine::state::StateIo;
    Container* scene_ = nullptr;  // +0x3c after LOAD's setScene
};

// CSimpleFont6: one fnt strip plus the state the dll keeps on it between letters. the vtable
// slots a text calls are virtual here as in the dll, CFontCollection overrides them
class SimpleFont {
public:
    explicit SimpleFont(std::shared_ptr<const formats::FntFile> f = nullptr);
    // ~CSimpleFont6 N 0x100cec40: flush (the strip and the four arrays deleted)
    virtual ~SimpleFont();
    // the compiler made copy ctor N 0x10026ff0 / W 0x10027340 and operator= N 0x100270c0 / W
    // 0x10027410 (the same listings): CGraphicsObject(const&) N 0x10013450 / operator= N 0x10013890
    // memberwise (the strip's pointers +0x44 / +0xb0 among them), then +0x158..+0x168 as dwords,
    // the two strings deep, +0x18c..+0x194. so the copy and the original hold one strip and one
    // set of arrays: setColor of either fills both, and the second flush or destructor deletes
    // them again (strict stop). operator= leaves the old strip undeleted. unreachable in
    // RiKN/RiKwA: the stubs are named only by the export table and the CFontCollection copies,
    // which are themselves export only (Open c)
    SimpleFont(const SimpleFont& o);
    SimpleFont& operator=(const SimpleFont& o);
    // CSimpleFont6(window, element) 0x100ce9e0
    static std::unique_ptr<SimpleFont> fromElement(Container* c, const script::CnvElement* e);
    std::shared_ptr<const formats::FntFile> fnt;  // null when the file did not load
    formats::Bitmap bmp;                          // +0x44 / +0xb0, setColor fills the pixels
    std::string family, style;                    // +0x16c / +0x17c
    int size = 0;                                 // +0x18c
    int defColor = 0xffff;                        // +0x190
    int color = 0;                                // +0x194
    uint8_t opacity = 0xff;                       // +0xf8
    gfx::Rect clip;                               // +0x58, strip coordinates
    // riu (fontColorInBpp): the screen's depth setColor converts to (window +0x18, +0x68, +0x38)
    const int* depth = nullptr;
    int x = 0, y = 0;                             // +0x7c / +0x80

    int width() const { return fnt ? fnt->w : 0; }
    // vt 0xc8 Height
    virtual int height() const { return fnt ? fnt->h : 0; }
    int findLetter(char c) const { return fnt ? fnt->find(c) : -1; }
    // vt 0x120 / 0x124
    virtual int getLetterWidth(char prev, char cur) const;
    virtual int getRealLetterWidth(char c) const;
    // setColor 0x10006299 (vt 0x12c)
    virtual void setColor(int c);
    // SetOpacity (vt 0x3c): +0xf8
    virtual void setOpacity(uint8_t o) { opacity = o; }
    // isMultifont 0x100ce6f0 (vt 0x130): 0
    virtual bool isMultifont() const { return false; }
    // SetClippingRect(char, CXRect) 0x10003fa3: a letter's box to strip coordinates
    void setClippingRect(char c, gfx::Rect r);
    // drawLetter 0x100044f8 (vt 0x11c): the advance (inked width - kerning + 2)
    virtual int drawLetter(gfx::Surface* dst, int x, int y, char prev, char cur);
    // the strip into dst at x, y through the clip: CGraphicsObject::redraw with +0x50 clear (the
    // shared) or, for riwc and ric (misc_riwc_ric.cpp), with +0x50 still 1
    void redraw(gfx::Surface& dst);
    void redrawRiwc(gfx::Surface& dst);

    // create(CXString ann, CXString fnt) N 0x100ced00 / W 0x100ced80 (the same listing but the
    // CAnimo's size, 0x258 / 0x260, and its vtable slots one further in W): a strip built from an
    // ann's frames into this font, then written as a .fnt. unreachable in RiKN/RiKwA: its stub
    // 0x100013e8 is named only by the export table, on both dlls
    void create(Container* c, const std::string& ann, const std::string& fntName);
    // getLeftOffset N 0x100cdd40 / W 0x100cddc0 and getRightOffset N 0x100cde10 / W 0x100cde90:
    // the columns of a frame's alpha (+0xb0) with no byte set, counted from the left / right.
    // unreachable in RiKN/RiKwA: only create calls them (0x100cf115, 0x100cf12a)
    static int getLeftOffset(const formats::Bitmap& f);
    static int getRightOffset(const formats::Bitmap& f);
    // getKerning(int a, CFrame* fa, int b, CFrame* fb) N 0x100ce2a0 / W 0x100ce320, on the left
    // (+0x15c) and right (+0x160) trims create is filling. unreachable in RiKN/RiKwA: only create
    // calls it (0x100cf273)
    static int getKerning(int a, const formats::Bitmap& fa, int b, const formats::Bitmap& fb,
                          const std::vector<int8_t>& left, const std::vector<int8_t>& right);

private:
    template <class T>
    friend struct engine::state::StateIo;
    // the CAnimos create made: the dll never deletes them
    std::vector<std::shared_ptr<Animo>> createdAnimos_;
    // the objects holding one strip since a copy, and whether a flush deleted it
    struct StripShare {
        std::vector<SimpleFont*> holders;
        bool deleted = false;
    };
    std::shared_ptr<StripShare> share_;
    void joinShare(const SimpleFont& o);
    // flush N 0x100cdcb0 on a shared strip: the first deletes it, a later one deletes it again
    void releaseStrip(const char* fn);

protected:
    void copyFields(const SimpleFont& o);
};

// CFontCollection: a CSimpleFont6 holding every DEF_ font of a FONT object, the first one is
// the base font. its own strip is empty; the letter calls go to the base font
// +0x198, the CXVector of fonts a CFontCollection points at; a copy of the collection points at
// the same one
struct FontList {
    using Vec = std::vector<std::unique_ptr<SimpleFont>>;
    std::shared_ptr<Vec> v = std::make_shared<Vec>();
    // ~CFontCollection deleted its fonts (the second one deletes them again)
    std::shared_ptr<bool> deleted = std::make_shared<bool>(false);
    size_t size() const { return v->size(); }
    bool empty() const { return v->empty(); }
    Vec::iterator begin() { return v->begin(); }
    Vec::iterator end() { return v->end(); }
    Vec::const_iterator begin() const { return v->begin(); }
    Vec::const_iterator end() const { return v->end(); }
    const std::unique_ptr<SimpleFont>& operator[](size_t i) const { return (*v)[i]; }
    void push_back(std::unique_ptr<SimpleFont> f) { v->push_back(std::move(f)); }
};

class FontCollection : public SimpleFont {
public:
    FontCollection() = default;
    // ~CFontCollection N 0x100b3ce0: every font deleted, then ~CSimpleFont6
    ~FontCollection() override;
    // the compiler made copy ctor N 0x10027220 / W 0x10027570 and operator= N 0x10027280 / W
    // 0x100275d0: CSimpleFont6's copy (above), then +0x198 (the vector's pointer), +0x19c and
    // +0x1a0 (the base font) as dwords: both collections share one font list. unreachable in
    // RiKN/RiKwA: their stubs are named only by the export table (Open c)
    FontCollection(const FontCollection& o) = default;
    FontCollection& operator=(const FontCollection& o) = default;
    FontList fonts;                                  // +0x198
    SimpleFont* base = nullptr;                      // +0x1a0
    // setBaseFont N 0x100b3d80 / W 0x100b4790 (port-rikn-2): +0x1a0 = the font; unreachable: export table only
    void setBaseFont(SimpleFont* f) { base = f; }
    // the collection's own CSimpleFont6 fields (family, style, size, +0x190, +0x194): only the
    // FONT runner writes them

    void addFont(std::unique_ptr<SimpleFont> f);
    // get 0x10007982: family and style ignoring case, same size
    SimpleFont* get(const std::string& family, const std::string& style, int size) const;
    // Height 0x100b4070 and the letter calls 0x100b3fe0 / 0x100b4010 / 0x100b4040: to the base
    // font, 0 without one
    int height() const override { return base ? base->height() : 0; }
    int getLetterWidth(char prev, char cur) const override { return base ? base->getLetterWidth(prev, cur) : 0; }
    int getRealLetterWidth(char c) const override { return base ? base->getRealLetterWidth(c) : 0; }
    int drawLetter(gfx::Surface* dst, int px, int py, char prev, char cur) override {
        return base ? base->drawLetter(dst, px, py, prev, cur) : 0;
    }
    void setColor(int c) override;
    void setOpacity(uint8_t o) override;
    // isMultifont 0x100b40a0: 1
    bool isMultifont() const override { return true; }
};

// CSimpleFont6::Load(CXString) 0x100cdb90 for a file name of the container's directory
std::shared_ptr<const formats::FntFile> loadFontFile(Container* c, const std::string& name);

// FONT: DEF_<family>_<style>_<size>=file (CMC_Font 0x1000529a)
class Font : public Object {
public:
    Font(Container* c, const script::CnvElement* e);
    std::vector<std::string> signalNames() const override { return {"ONINIT", "ONDONE", "ONSIGNAL"}; }
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;
    // CMC_Font::serialize N 0x1005e5b0 / W 0x1005ea30 (save games, no ^STOREBINARY( in either
    // game); CMC_Object::serialize 0x100016bd first, not written here as for the other types
    void serialize(XArchive& ar);
    // vt 0x98: CMC_Object::serialize 0x100016bd first, then the body above
    void archive(XArchive& ar) override {
        serializeBase(ar);
        serialize(ar);
    }
    std::shared_ptr<FontCollection> fonts;  // +0x48 (the +0x4c list holds the same fonts)
};

// _justify as CMC_Text::resolveJustify 0x10003fbc hands it out
enum Justify { JLeft = 0, JRight = 1, JCenter = 2, JTop = 3, JBottom = 4 };
// exact (case sensitive) match, anything else is CENTER
int resolveJustify(const std::string& s);

// CMElement::getPropertyRectValue N 0x100da1c0 / CMProperty::getRectValue N 0x100dc1e0: a
// missing property the zero rect, else elements 0..3 of the ", \n\r" split; fewer than four read
// a null CXString (guard 0, strictCrash)
gfx::Rect propertyRect(const script::CnvElement* e, const std::string& key);

// CXRect::Common 0x10004efd: max of the mins, min of the maxes, all zero when inverted
gfx::Rect commonRect(const gfx::Rect& a, const gfx::Rect& b);
// CText6::getColoruredText 0x1000295a
std::string colouredText(std::string s, int color);
// CXString::removeTag 0x10005835: every <TAG...> cut out
std::string removeTag(const std::string& s, const std::string& tag);
// the runners' 16 bit colour: 565, sign extended through a short
int packColor(int r, int g, int b);
// the 15 bit branch (CRefreshScreen+0x48 == 15): 555, every channel masked, through a short
int packColor15(int r, int g, int b);

// CTextFormatCode: 1 font, 2 text, 3 tab, 4 line break, 5 edit box, 6 colour. its compiler made
// copy ctor N 0x100c3e80 / W 0x100c3f00 and operator= N 0x100c3f00 / W 0x100c3f80 copy +0x10,
// +0x14, +0x28 (the font pointer, shared), +0x2c as dwords and the strings +0x18, +0x30 deep:
// the implicit copies here, the font pointer shared. unreachable in RiKN/RiKwA: their stubs are
// named only by the export table (Open c)
struct TextCode {
    int mode = 2;
    std::string text;            // +0x18
    SimpleFont* font = nullptr;  // +0x28
    int width = 0;               // +0x2c
    std::string name;            // +0x30
    int color = 0;               // +0x14
};

// hypertext info of a line: words with their x range and colour
// CText6::setText 0x100d2c30 makes the row and each word with operator new and sets only the
// word colour: x0 / x1 and the row's y0 / y1 are uninitialised until a Redraw writes them (0
// here, the set flags say whether a Redraw did; the strict build stops on reading one unset)
struct HtWord {
    int x0 = 0, x1 = 0, color = 0x10000;
    bool x0Set = false, x1Set = false;
};
struct HtInfo {
    int first = 0, y0 = 0, y1 = 0;  // +0 first word in the whole text, +4 / +8 the row
    std::vector<HtWord> words;      // +0xc count, +0x10
    bool rowSet = false;            // y0 / y1 written
};

// CText6: a text parsed into codes, drawn letter by letter
class TextLine {
public:
    virtual ~TextLine() = default;

    std::shared_ptr<SimpleFont> font;      // +0x158, a CFontCollection for a TEXT
    std::string text;                      // +0x15c
    gfx::Rect rect;                        // +0x170 justify rect
    int hjust = JLeft, vjust = JTop;       // +0x184 / +0x180
    std::vector<TextCode> codes;           // +0x188
    int colorRaw = 0xffff;                 // +0x194
    std::shared_ptr<HtInfo> ht;            // *+0x19c
    bool htDirty = true;                   // +0x199
    int posX = 0, posY = 0;                // +0x7c / +0x80
    int width = 0, height = 0;             // +0x38 / +0x3c
    uint8_t opacity = 0xff;                // +0xf8
    gfx::Rect clip;                        // +0x58
    // the window's depth, +0x24 +0x70 +0x48 (CRefreshScreen+0x48), which addCode hands to a
    // colour code; null (no window) reads as 16
    const int* depth = nullptr;
    int windowDepth() const { return depth ? *depth : 16; }

    // setFont 0x10001e51
    virtual void setFont(std::shared_ptr<SimpleFont> f);
    // setText 0x10005ae2
    virtual void setText(const std::string& s);
    // setColor 0x1000245f
    void setColor(int c);
    // setJustify 0x10004c19 (CMultilineText6 0x100066c2 is the same)
    void setJustify(const gfx::Rect& r, int hj, int vj);
    // the position part of setJustify for a text of w x h
    void layout(int w, int h);
    // CText6::Move N 0x100d1a40 (vt 0x6c of a line, no caller)
    void move(int dx, int dy);

    // parseText 0x10005e25, the multi font path (a TEXT's font is always a collection)
    void parseText();
    // getLength 0x10006ec9
    int lineLength() const;
    // getLength(font, s) 0x10002e7d
    static int lengthOf(const SimpleFont* f, const std::string& s);
    // count_words 0x10002d3d
    int countWords() const;
    // GetBoundingBox 0x1000553d, clamped to a destination of dw x dh when dw >= 0
    gfx::Rect bbox(int dw, int dh) const;
    // Redraw 0x10006dc0
    void redraw(gfx::Surface* dst);
    // riwc's CText6::Redraw 0x100e1020 = ric's 0x100d8940 (misc_riwc_ric.cpp, built where riwc or ric is)
    void redrawRiwc(gfx::Surface* dst);

    int lineWordAtXY(int x) const;                          // 0x10002914
    std::string lineWordAt(int i) const;                    // 0x10001014
    int lineWordPosX(int i) const;                          // 0x10004417
    int lineWordWidth(int i) const;                         // 0x10005ad3
    int lineSearch(const std::string& w, int start) const;  // 0x10005ef7
    void lineSetWordColor(int i, int c);                    // 0x10005673

protected:
    // addCode 0x100030e9
    SimpleFont* addCode(int mode, const std::string& s, SimpleFont* f);
    HtWord* word(int i) const;
    // CFontCollection::getBaseFont and get on +0x158, taken without a check on the multi paths
    FontCollection* coll() const { return static_cast<FontCollection*>(font.get()); }
    void setX0(int i, int x);
    void setX1(int i, int x);
};

// TEXT: CMC_Text over a CMultilineText6, the text wrapped into lines inside RECT
class Text : public Object, public gfx::Drawable, public TextLine, public engine::CollisionObserver {
public:
    Text(Container* c, const script::CnvElement* e);
    ~Text() override;
    std::vector<std::string> signalNames() const override {
        return {"ONINIT", "ONDONE", "ONSIGNAL", "ONCOLLISION", "ONCOLLISIONFINISHED"};
    }
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;
    // riu (textMonitorsCollisions, misc_riu.cpp): CMC_Text's CCollisionObserver, onCollision 0x10072d30 /
    // onCollisionFinished 0x10072df0
    void onCollision(gfx::Drawable* a, gfx::Drawable* b) override;
    void onCollisionFinished(gfx::Drawable* a, gfx::Drawable* b) override;
    // CMC_Scene::monitorCollisions 0x10067130 (no guard: the notifier and the monitored text added each time) and
    // CMC_Text::removeCollisionsMonitoring 0x10072eb0 -> CMC_Scene::removeMonitorCollisions 0x10067180
    void monitorCollisionsRiu(bool alpha);
    void removeCollisionsMonitoringRiu();

    bool isVisible() const override { return visible; }
    // CGraphicsObject::Visible (risp 0x10020670 / riu 0x10024760): then Invalidate while the refresh regions run
    void setVisible(bool v) override {
        visible = v;
        if (gfx::regionDll()) gfx::Canvas::gfxInvalidate(*this);
    }
    gfx::Rect clippingRect() const override { return clip; }
    gfx::Rect boundingBox() const override;
    gfx::Rect getRect() const override { return {posX, posY, posX + width, posY + height}; }
    void draw(gfx::Surface& dst) override;
    void drawAt(gfx::Surface& dst, int x, int y) override;
    // a hidden pass: the lines placed and measured (word ranges, hypertext rows), no letter drawn
    void redrawState(int w, int h) override {
        if (singleLine) TextLine::redraw(nullptr);
        else redrawLines(nullptr);
    }
    // riwc's CEditBox6 label (0x1001dd10): a plain CText6 (0x100e0c50), one line, not a
    // CMultilineText6. setText, setFont and the draw are CText6's own
    bool singleLine = false;
    // CGraphicsObject::SetDestiny 0x10006654 (+0x2c): set by __redraw for a drawn (visible)
    // element, by SetBackground and PASTE, and never cleared
    void setDestiny(int w, int h) override { destW = w, destH = h; }
    int destW = -1, destH = -1;

    // CMultilineText6::setText 0x10003fee: &NBSP; and tabs converted, codes split into lines
    void setText(const std::string& s) override;
    // CMultilineText6::setFont 0x10004872
    void setFont(std::shared_ptr<SimpleFont> f) override;
    // CMultilineText6::Load 0x10001ec9
    void load(const std::string& file);
    // CMultilineText6::Redraw 0x10005e70: SetDestiny(+0x2c) on every line, so a line's box is
    // cut to the text's destiny; dst null: nothing drawn
    void redrawLines(gfx::Surface* dst);
    // getLength 0x10002edc: the widest line
    int textLength() const;
    // getHeight 0x10004b56
    int textHeight() const;

    int getNumWords() const;                            // 0x10001005
    int getWordAtXY(int x, int y) const;                // 0x10007a13
    std::string getWordAt(int i) const;                 // 0x100051f5
    std::pair<int, int> getWordPosition(int i) const;   // 0x100011a4
    int getWordWidth(int i) const;                      // 0x10003deb
    int search(const std::string& w, int start) const;  // 0x10004f8e
    void setWordColor(int i, int c);                    // 0x10006ac8
    // isNear(CXRect, int) 0x100028dd: the shared part in percent of the bounding box
    bool isNear(const gfx::Rect& r, int dist) const;

    std::vector<std::unique_ptr<TextLine>> lines;  // +0x1a4, null after a line break
    std::vector<HtInfo*> htLines;                  // +0x19c
    // CText6::get_ht_lines_info(i) N 0x10022260 / W 0x100225b0: +0x19c null (no lines): 0; else
    // its entry i with no bound (strict stops past it, the guard gives null). unreachable in
    // RiKN/RiKwA: no reference but the export table
    HtInfo* getHtLinesInfo(int i) const;
    std::string fontName;                  // +0x84 FONT
    std::string vjustProp, hjustProp, rectProp;  // +0x4c VJUSTIFY, +0x5c HJUSTIFY, +0x6c RECT
    // CMC_Text::serialize N 0x100956e0 / W 0x10095e00 (save games, no ^STOREBINARY( in either
    // game); CMC_Object::serialize 0x100016bd first, not written here as for the other types
    void serialize(XArchive& ar);
    // vt 0x98: CMC_Object::serialize 0x100016bd first, then the body above
    void archive(XArchive& ar) override {
        serializeBase(ar);
        serialize(ar);
    }
    uint16_t color = 0xffff;  // colorRaw as the 16 bit pixel
    bool visible = false;
    int priority = 0;
    std::vector<std::pair<std::string, int>> drawnOnto;  // DRAWONTO targets
    // +0x44 / +0xb0: null from the CGraphicsObject(window) ctor; CMultilineText6::Redraw draws
    // the lines, only the filters reach these (gobjstate.h)
    std::shared_ptr<formats::Bitmap> gobjData;

private:
    engine::Engine* eng() const;
    // splitMultiText 0x10002851
    void splitMultiText();
    // splitText 0x10001ffa
    void splitText();
};

// riu's base CGraphStaticFilter kernel 0x1006d180 (staticfilter_riu.cpp): a packed graphics object unpacked, its
// packed blocks deleted with the flag
void staticFilterBaseKernelRiu(gfx::GraphicsObject& g, bool free);

// STATICFILTER: CMC_StaticFilter (N 0x1008e5a0 / W 0x1008ea30) with its filter object (+0x48, a
// CGraphFilterIfc of the ACTION's kind, null for any other ACTION) and its runner: LINK(name),
// UNLINK(name), SETPROPERTY(key, value)
class StaticFilter : public Object {
public:
    StaticFilter(Container* c, const script::CnvElement* e);
    ~StaticFilter() override;
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;
    // getBehavioursList N 0x1008c350
    std::vector<std::string> signalNames() const override { return {"ONINIT", "ONDONE", "ONSIGNAL"}; }
    // doneFirst N 0x1008c270: true
    bool doneFirst() const override { return true; }
    // toString N 0x1008c3f0 / W 0x1008c880 (vt 0x1c): "Filter"
    CxBuf toStringBuf() const override;
    // done N 0x1008c320: +0x48's unlinkAll (vt 4), then CMC_Object::done
    void done() override;
    // CMC_StaticFilter::serialize N 0x1008e920 / W 0x1008edb0 (vt 0x98, the same listing):
    // CMC_Object::serialize; << ACTION (+0x4c); loading: >> it, then by operator== a new filter of
    // COLORCHANNEL, GRAYSCALE, BLUR, ROTATE, SCALE or NEGATIVE at +0x48 (the old one leaked with
    // its records, never unlinked); RANDOMJITTER, WAVES and anything else leave +0x48 as it was.
    // unreachable in RiKN/RiKwA: vt 0x98 runs only from CMC_Scene::serialize under STOREBINARY (no
    // ^STOREBINARY( in either game)
    void archive(XArchive& ar) override;
    std::string action;  // +0x4c
    // the factory's kinds, by operator== (case sensitive) on ACTION; None leaves +0x48 null
    enum class Kind { None, ColorChannel, GrayScale, Blur, Rotate, Scale, Negative, RandomJitter, Waves };
    Kind kind = Kind::None;
    // a kernel's own test before it reads the source of a w x h object: COLORCHANNEL 0 < w * h, one 32 bit imul
    // (N 0x100b6e66); GRAYSCALE copies that product * 2 bytes, unsigned (0x100b7817: none at 0, new[] fails past
    // 31 bits); the others loop rows and columns, each test signed
    static bool readsSource(Kind kind, int32_t w, int32_t h);
    // the settings (+8 of the filter): +0x8 ONEATTIME, +0xc CANUNDO, +0xd CURRENTFRAME (1 from
    // each ctor), then the kind's own from its ctor
    bool oneAtTime = false, canUndo = false, currentFrame = true;
    double angle = 0;               // ROTATE +0x10
    int smooth = 0;                 // ROTATE +0x18
    std::string channels = "RGB";   // COLORCHANNEL +0x10
    int blurSize = 3;               // BLUR +0x10
    double factorX = 1.0, factorY = 1.0;  // SCALE +0x10, +0x18
    bool byCenter = false;          // SCALE +0x20
    int scaleSmooth = 0;            // SCALE +0x24
    int maxJitter = 3;              // RANDOMJITTER +0x10
    int amplitude = 4;              // WAVES +0x10
    double density = 1.0;           // WAVES +0x18
    int offset = 0;                 // WAVES +0x20
    // +0x48 is set
    bool supported() const { return kind != Kind::None; }
    // the kind's vt 0x48 data, 0x4c alpha, 0x50 geometry, 0x54 alpha owned
    bool capData() const { return kind != Kind::None; }
    bool capAlpha() const;
    bool capGeometry() const { return kind == Kind::Rotate || kind == Kind::Scale; }
    bool capAlphaOwned() const { return kind != Kind::ColorChannel && capAlpha(); }
    // the kind's vt 0x24 on one bitmap: the new pixels and the Move after; inPlace: NEGATIVE,
    // which writes into b itself
    gfx::Rotated filtered(const formats::Bitmap& b, const gfx::Rect& clip, int imgX, int imgY) const;
    // ROTATE's and SCALE's settings as one run of their kernel reads them, and that run
    struct Geometry {
        double angle = 0;
        int smooth = 0;
        double factorX = 1.0, factorY = 1.0;
        bool byCenter = false;
        int scaleSmooth = 0;
    };
    Geometry geometry() const { return {angle, smooth, factorX, factorY, byCenter, scaleSmooth}; }
    gfx::Rotated turned(const formats::Bitmap& b, const Geometry& g) const;
    // CGraphFilterObjectsIfc (FUN_1008d2d0) and its environment (+0x14)
    struct Record {
        gfx::Drawable* gfx = nullptr;   // +0x10
        Object* obj = nullptr;          // +0x18
        bool backups = false;           // e +8: the arrays exist (CANUNDO at link time)
        std::vector<uint8_t> done;      // e +0x18
        int cur = -1;                   // e +0x1c (0 from the ctor 0x1008c450, written before every read)
        int x28 = 1;                    // e +0x28, 1 from the ctor 0x1008c450 (port-rikn-2)
        // for the debug overlay, read only: the settings its last kernel run had (a script sets them anew
        // between two links of one filter)
        Geometry ran;
        std::vector<Animo::ImageState> saved;
        // an IMAGE: pixels and position before
        std::shared_ptr<formats::Bitmap> imgBmp;
        bool imgOwned = false;
        int imgX = 0, imgY = 0;
        // a TEXT, CANVAS, PATTERN or VIRTUALGRAPHICSOBJECT: GetDataPtr, Size, GetPosition before;
        // sameData: the kept pointer is the buffer NEGATIVE then changes in place
        std::shared_ptr<formats::Bitmap> gobjBmp;
        bool gobjSame = false;
        int gobjW = 0, gobjH = 0, gobjX = 0, gobjY = 0;
    };
    const std::vector<std::unique_ptr<Record>>& records() const { return records_; }

private:
    template <class T>
    friend struct engine::state::StateIo;
    void observe(Record* r, Animo* an);
    std::vector<std::unique_ptr<Record>> records_;
    std::shared_ptr<int> alive_ = std::make_shared<int>(0);  // observers outliving the filter stay quiet
    int bpp() const;
    Record* find(const gfx::Drawable* d) const;
    void link(gfx::Drawable* d, Object* o);
    void unlink(Record* r);
    void filterImage(Animo* an, int i);
    void filterImageObject(Image* im);
    // applyImage 0x1008c600 on a TEXT, CANVAS, PATTERN or VIRTUALGRAPHICSOBJECT
    void filterOther(gfx::Drawable* d);
    void restoreImage(Animo* an, int i, const Animo::ImageState& st, bool deleteCurrent, const char* fn);
    void backupImage(Animo* an, Record* r, int i);
    void onFrame(Record* r, Animo* an);
    void setProperty(const std::string& k, const std::string& v);
};

}
