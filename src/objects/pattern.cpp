#include "objects/pattern.h"

#include "engine/engine.h"
#include "engine/game.h"
#include "objects/archive.h"
#include "objects/behaviour.h"
#include "objects/collections.h"
#include "objects/container.h"
#include "objects/freedgfx.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <algorithm>

namespace bloomoo::objects {

// CMC_Pattern::CMC_Pattern(container, element) 0x10005d7b: TOCANVAS, VISIBLE, LAYERS, PRIORITY,
// WIDTH, HEIGHT, GRIDX, GRIDY (0 counts as 1); CPattern::CPattern 0x10005c40 allocates
// layers x (WIDTH / GRIDX) x (HEIGHT / GRIDY) empty cells. LAYERS of 0 or less counts as 1 (N 0x10079517,
// W 0x100799a7, riwc 0x10092d40, ric 0x1008af50: ric's DRAGON patterns say LAYERS=0 and fill layer 0)
PatternObject::PatternObject(Container* c, const script::CnvElement* e) : GfxButton(c, e ? e->name : "", TPattern) {
    if (!e) return;
    toCanvas = e->getBool("TOCANVAS");
    bool vis = e->getBool("VISIBLE");
    layers = e->getInt("LAYERS");
    priority = e->getInt("PRIORITY");
    width = e->getInt("WIDTH");
    height = e->getInt("HEIGHT");
    gridX = e->getInt("GRIDX");
    gridY = e->getInt("GRIDY");
    if (gridX == 0) gridX = 1;
    if (gridY == 0) gridY = 1;
    if (layers <= 0) layers = 1;
    // CPattern(window, size, grid, layers) N 0x100c63f0: +0x160 new[layers * 4], +0x164 new[] of
    // layers CXVectors, per layer new[cols * 4], per column new[rows * 4], each cleared; the counts
    // overflow-checked into -1, so a negative cols, or a negative rows with columns, is a new[] of
    // near 4 GB (bad_alloc, not caught). guard: none of them, strictCrash
    if ((width / gridX < 0 || (width / gridX > 0 && height / gridY < 0)) && strictMode())
        strictCrash("CPattern::CPattern 0x100c63f0 (a negative column or row count)");
    cols = std::max(0, width / gridX);
    rows = std::max(0, height / gridY);
    // CGraphicsObject(window, size, bpp, data) 0x100bd0c0 called with data 0 (0x100c6429 XOR EDI,EDI /
    // PUSH EDI; W 0x100c64a9, riwc 0x100cb1de, ric 0x100c226e): +0x44 stays null, no pixel buffer
    gobjData = nullptr;
    lists.resize(layers);
    visible = vis;
    if (toCanvas)
        if (auto* en = eng()) en->canvas().put(this, priority);
    initHandlers(c, e);
    verifyBehaviours();
}

void PatternObject::archive(XArchive& ar) {
    serializeBase(ar);
    auto* en = eng();
    if (ar.storing) {
        int prio = en ? en->canvas().priority(this) : -1;
        ar.putBool(visible);
        ar.putInt(prio);
        ar.putInt(width);
        ar.putInt(height);
        ar.putInt(gridX);
        ar.putInt(gridY);
        ar.putInt(layers);
        return;
    }
    uint8_t vis = 0;
    int32_t prio = 0, w = width, h = height, gx = gridX, gy = gridY, n = 0;
    ar.getBool(vis);
    ar.getInt(prio);
    ar.getInt(w);
    ar.getInt(h);
    ar.getInt(gx);
    ar.getInt(gy);
    ar.getInt(n);
    width = w;
    height = h;
    gridX = gx;
    gridY = gy;
    // CPattern(window, size, grid, layers) N 0x100c63f0: width / gridX, height / gridY
    if (gridX == 0 || gridY == 0) {
        if (strictMode()) strictCrash("CPattern::CPattern 0x100c63f0 (a grid of 0: integer divide)");
        return;
    }
    if (en) en->canvas().remove(this);
    layers = (int)n;
    // CPattern(window, size, grid, layers) N 0x100c63f0: +0x160 new[layers * 4], +0x164 new[] of
    // layers CXVectors, per layer new[cols * 4], per column new[rows * 4], each cleared; the counts
    // overflow-checked into -1, so a negative layer count, or a negative cols or rows with layers,
    // is a new[] of near 4 GB (bad_alloc, not caught). guard: none of them, strictCrash
    if ((layers < 0 || (layers > 0 && (width / gridX < 0 || (width / gridX > 0 && height / gridY < 0)))) &&
        strictMode())
        strictCrash("CPattern::CPattern 0x100c63f0 (a negative layer, column or row count)");
    layers = std::max(0, layers);
    cols = std::max(0, width / gridX);
    rows = std::max(0, height / gridY);
    // the new CPattern's +0x44 is null (0x100bd0c0 with data 0)
    gobjData = nullptr;
    lists.clear();
    lists.resize(layers);
    x = y = 0;
    visible = vis != 0;
    if (prio > -1 && en) en->canvas().put(this, prio);
}

PatternObject::~PatternObject() {
    // ~CMC_Pattern 0x10079660: the delete of +0x4c
    touchFreedGfx(this, "~CMC_Pattern 0x10079660 (delete of the CPattern ~CButton 0x100a3130 deleted)");
    if (auto* en = eng()) en->forgetDrawable(this);
}

// getBehavioursList 0x1000573b
std::vector<std::string> PatternObject::signalNames() const {
    return {"ONINIT", "ONDONE", "ONSIGNAL", "ONFOCUSON", "ONFOCUSOFF", "ONCLICK", "ONRELEASE"};
}

void PatternObject::init() { Object::init(); }

// CMC_Pattern::done 0x100799a0: vt 0x128 of +0x4c, then CMC_Object::done (ONDONE) (W 0x10079e30, riwc
// 0x10093520, ric 0x1008b730 the same)
void PatternObject::done() {
    touchFreedGfx(this, "CMC_Pattern::done 0x100799a0 (vt 0x128 of the CPattern ~CButton 0x100a3130 deleted)");
    removeAll();
    Object::done();
}

bool PatternObject::inGrid(int col, int row, int layer) const {
    return layer >= 0 && layer < layers && col >= 0 && col < cols && row >= 0 && row < rows;
}

PatternObject::Entry* PatternObject::cell(int col, int row, int layer) {
    if (!inGrid(col, row, layer)) return nullptr;
    for (auto& e : lists[layer])
        if (e->col == col && e->row == row) return e.get();
    return nullptr;
}

// an object destroyed elsewhere no longer counts (CPattern::onDestroy 0x100037d3 is empty in
// the dll, which keeps the dead pointer)
bool PatternObject::live(Entry& e) { return e.gfx && gfxObject(container_, e.gfxName) == e.gfx; }

void PatternObject::erase(int layer, Entry* e) {
    auto& l = lists[layer];
    l.erase(std::remove_if(l.begin(), l.end(), [e](const std::unique_ptr<Entry>& p) { return p.get() == e; }), l.end());
}

void PatternObject::add(const std::string& alias, int col, int row, int layer, gfx::Drawable* d,
                        const std::string& name, int info, const std::string& infoStr) {
    if (!d) {
        // riwc 0x100cbfd0 has no null test: the entry's +0x50 byte and vt 0x108 are written
        // through the null object
        if (engine::game().patternAddNoNullCheck && strictMode()) strictCrash("CPattern::add 0x100cbfd0 (null graphics object)");
        return;
    }
    if (!inGrid(col, row, layer)) {
        // the grid arrays are indexed without a check
        if (strictMode()) strictCrash("CPattern::add 0x100c7e30");
        return;
    }
    // a taken cell loses its old entry first
    if (Entry* old = cell(col, row, layer)) erase(layer, old);
    auto e = std::make_unique<Entry>();
    e->col = col;
    e->row = row;
    e->alias = alias;
    e->gfx = d;
    e->gfxName = name;
    e->info = info;
    e->infoStr = infoStr;
    lists[layer].push_back(std::move(e));
}

void PatternObject::removeAt(int col, int row, int layer) {
    if (!inGrid(col, row, layer)) {
        if (strictMode()) strictCrash("CPattern::remove 0x100c78d0");
        return;
    }
    if (Entry* e = cell(col, row, layer)) erase(layer, e);
}

// the dll walks each layer list by index up to the count it had at the start while removing,
// so an entry right after a removed one is skipped
void PatternObject::removeAlias(const std::string& alias) {
    for (int l = 0; l < layers; l++) {
        auto& list = lists[l];
        int n = (int)list.size();
        for (int i = 0; i < n; i++) {
            if (i >= (int)list.size()) break;
            if (list[i]->alias == alias) list.erase(list.begin() + i);
        }
    }
}

void PatternObject::removeAll() {
    for (auto& l : lists) l.clear();
}

PatternObject::Entry* PatternObject::aliasEntry(const std::string& alias) {
    for (auto& l : lists)
        for (auto& e : l)
            if (e->alias == alias) return e.get();
    return nullptr;
}

bool PatternObject::hitEntry(Entry& e, int lx, int ly, bool ignoreVisible, bool ignoreAlpha, int minAlpha,
                             bool& early) {
    early = false;
    if (e.locked || !live(e)) return false;
    if (!ignoreVisible && !gfxVisibleFlag(e.gfx)) return false;
    int ox, oy;
    gfxPosition(e.gfx, ox, oy);
    gfxSetPosition(e.gfx, gridX * e.col, gridY * e.row);
    bool hit = false;
    if (e.gfx->boundingBox().contains(lx, ly)) {
        if (ignoreAlpha) {
            early = true;
            return true;
        }
        // GetPixel(-1, ClientCoords(point)) 0x100020cc reads the alpha channel; without one the
        // dll reads through a null pointer
        int a = 0xff;
        if (e.gfx->hasAlpha()) a = e.gfx->alphaAt(lx, ly);
        else if (strictMode()) strictCrash("CGraphicsObject::GetPixel 0x100020cc");
        hit = a > minAlpha;
    }
    gfxSetPosition(e.gfx, ox, oy);
    return hit;
}

PatternObject::Entry* PatternObject::graphicsAt(int px, int py, bool ignoreVisible, bool ignoreAlpha, int layer,
                                                int minAlpha) {
    int lx = px - x, ly = py - y;
    if (layer < 0) layer = layers - 1;
    if (layer >= layers) {
        if (strictMode()) strictCrash("CPattern::getGraphicsObject 0x100c6ce0");
        return nullptr;
    }
    // the top layer means every layer from the top down, any other just that one
    bool all = layer == layers - 1;
    for (int l = layer; all ? l >= 0 : l == layer; l--) {
        auto list = std::vector<Entry*>();
        for (auto& e : lists[l]) list.push_back(e.get());
        for (Entry* e : list) {
            bool early;
            if (hitEntry(*e, lx, ly, ignoreVisible, ignoreAlpha, minAlpha, early)) return e;
        }
    }
    return nullptr;
}

PatternObject::Entry* PatternObject::entryAt(int px, int py, bool ignoreVisible, bool ignoreAlpha) {
    int lx = px - x, ly = py - y;
    for (int l = 0; l < layers; l++)
        for (auto& e : lists[l]) {
            bool early;
            if (hitEntry(*e, lx, ly, ignoreVisible, ignoreAlpha, 0, early)) return e.get();
        }
    return nullptr;
}

// patterns inside each other recurse without end in the dll
static int depth = 0;

int PatternObject::redrawDepth() { return depth; }

void PatternObject::drawEntries(gfx::Surface* dst, formats::Bitmap* into, int px, int py, int w, int h) {
    if (depth > 8 && guardsOn()) return;
    struct Depth {
        Depth() { depth++; }
        ~Depth() { depth--; }
    } d;
    for (int l = 0; l < layers; l++) {
        std::vector<Entry*> list;
        for (auto& e : lists[l]) list.push_back(e.get());
        for (Entry* e : list) {
            if (e->locked || !live(*e) || !gfxVisibleFlag(e->gfx)) continue;
            if (e->gfx == this && guardsOn()) continue;
            int ox, oy;
            gfxPosition(e->gfx, ox, oy);
            gfxSetPosition(e->gfx, gridX * e->col + px, gridY * e->row + py);
            if (dst) e->gfx->draw(*dst);
            else if (into) objects::redrawInto(*into, e->gfx);
            else e->gfx->redrawState(w, h);
            gfxSetPosition(e->gfx, ox, oy);
        }
    }
}

void PatternObject::draw(gfx::Surface& dst) { drawEntries(&dst, nullptr, x, y); }
void PatternObject::drawAt(gfx::Surface& dst, int px, int py) { drawEntries(&dst, nullptr, px, py); }
void PatternObject::redrawState(int w, int h) { drawEntries(nullptr, nullptr, x, y, w, h); }

// the seven values GETINFOAT / GETALIASINFO append: alias, column, row, getWidth, getHeight,
// and the centre of the object at its cell
static void appendInfo(Object* arr, PatternObject& p, PatternObject::Entry& e) {
    auto* a = dynamic_cast<Array*>(arr);
    if (!a) {
        // CMC_Array::add is a virtual of whatever object the name gives (null: a crash)
        if (strictMode()) strictCrash("CMC_Pattern_Runner::getInfoAt 0x1007a820");
        return;
    }
    gfx::Rect bb = e.gfx->boundingBox();
    int w = bb.x1 - bb.x0, h = bb.y1 - bb.y0;
    a->items.push_back(Value::ofStr(e.alias));
    a->items.push_back(Value::ofInt(e.col));
    a->items.push_back(Value::ofInt(e.row));
    a->items.push_back(Value::ofInt(w));
    a->items.push_back(Value::ofInt(h));
    a->items.push_back(Value::ofInt(p.gridX * e.col + p.x + w / 2));
    a->items.push_back(Value::ofInt(p.gridY * e.row + p.y + h / 2));
}

// CMC_Pattern_Runner (run 0x10004fde)
// what a CMC_Pattern_Runner::run case (body N 0x1007b840, all 11 read) reads through +0x4c (the
// CPattern) when a ~CButton (0x100a3130) deleted it (freedgfx.h)
static const FreedCase kFreedPatternCases[] = {
    {"GETALIASATCELL", "CMC_Pattern_Runner::getAliasAtCell 0x1007a6a0 (the CPattern ~CButton 0x100a3130 deleted)", 2},
    {"GETALIASAT", "CMC_Pattern_Runner::getAliasAt 0x1007a520 (the CPattern ~CButton 0x100a3130 deleted)", 4},
    {"SETPOSITION", "CMC_Pattern_Runner::setPosition 0x1007a250 (the CPattern ~CButton 0x100a3130 deleted)", 2},
    {"MOVE", "CMC_Pattern_Runner::move 0x1007a1f0 (the CPattern ~CButton 0x100a3130 deleted)", 2},
    {"REMOVE", "CMC_Pattern_Runner::remove 0x10079fd0 (the CPattern ~CButton 0x100a3130 deleted)", 1},
    {"GETGRAPHICSAT", "CMC_Pattern_Runner::getGraphicsAt 0x1007a2b0 (the CPattern ~CButton 0x100a3130 deleted)", 4},
    {"GETALIASINFO", "CMC_Pattern_Runner::getAliasInfo 0x1007abe0 (the CPattern ~CButton 0x100a3130 deleted)", 2},
    {"ADD", "CMC_Pattern_Runner::add 0x10079e30 (the CPattern ~CButton 0x100a3130 deleted)", 5},
    {"GETCELLCORD", "CMC_Pattern_Runner::getCellCord 0x1007af30 (the CPattern ~CButton 0x100a3130 deleted)", 3},
    {"GETINFOAT", "CMC_Pattern_Runner::getInfoAt 0x1007a820 (the CPattern ~CButton 0x100a3130 deleted)", 4},
    {"SETGRID", "CMC_Pattern_Runner::setGrid 0x1007a190 (the CPattern ~CButton 0x100a3130 deleted)", 2},
};

Value PatternObject::call(script::Ctx& ctx, const std::string& m, script::Args& a) {
    auto argInt = [&](size_t i) { return i < a.size() ? a[i].toInt() : 0; };
    auto argBool = [&](size_t i) { return i < a.size() && a[i].toBool(); };
    auto argStr = [&](size_t i) { return i < a.size() ? a[i].toStr() : std::string(); };
    Container* cont = ctx.cont ? ctx.cont : container_;
    touchFreedCase(this, kFreedPatternCases, m, a.size());
    if (m == "ADD") {
        needArgs(a, 5);
        // add 0x10002ffe: alias, column, row, object, info [, layer]
        // read in order: getParameterString 0, getParameterInteger 1, 2, getParameterString 3, getParameterInteger 4
        // and with a sixth 5 (0x10079e6a..0x10079ef6)
        const std::string alias = argStr(0);
        const int col = argInt(1), row = argInt(2);
        std::string n = argStr(3);
        const int info = argInt(4);
        const int layer = a.size() > 5 ? argInt(5) : 0;
        add(alias, col, row, layer, gfxObject(cont, n), n, info, "");
        return {};
    }
    if (m == "SETGRID") {
        needArgs(a, 2);
        // setGrid 0x10007009 -> CPattern::setGrid 0x1000206d: the cell size only, the grid keeps
        // the column and row count it was made with
        gridX = argInt(0);
        gridY = argInt(1);
        return {};
    }
    if (m == "MOVE") {
        needArgs(a, 2);
        // move 0x100027fc -> CPattern::move 0x10005952, Move(int, int)
        x += argInt(0);
        y += argInt(1);
        return {};
    }
    if (m == "SETPOSITION") {
        needArgs(a, 2);
        // setPosition 0x100025c7, SetPosition(int, int)
        x = argInt(0);
        y = argInt(1);
        return {};
    }
    if (m == "GETGRAPHICSAT") {
        needArgs(a, 4);
        // getGraphicsAt 0x10002bb2: x, y, ignore visibility, ignore alpha [, layer [, alpha above]]
        // read in order 0..5 (0x1007a2ed..0x1007a363)
        const int px = argInt(0), py = argInt(1);
        const bool noVis = argBool(2), noAlpha = argBool(3);
        int layer = a.size() > 4 ? argInt(4) : -1;
        int minAlpha = a.size() > 5 ? argInt(5) : 0;
        Entry* e = graphicsAt(px, py, noVis, noAlpha, layer, minAlpha);
        return Value::ofStr(gfxObjectName(cont, e ? e->gfx : nullptr, true));
    }
    if (m == "REMOVE") {
        needArgs(a, 1);
        // remove 0x100028e2: an INTEGER first argument is column, row [, layer], anything else
        // an alias, removed from every layer
        // getParameter 0 (0x1007a03e): an INTEGER is the column (its value, no second read), then
        // getParameterInteger 1 and with a third getParameterInteger 2; anything else is read again with
        // getParameterString 0 (0x1007a0b0)
        const Value p0 = a.empty() ? Value{} : a[0].get();
        if (!a.empty() && p0.type == VType::Int) {
            needArgs(a, 2);
            const int col = p0.i;
            const int row = argInt(1);
            removeAt(col, row, a.size() > 2 ? argInt(2) : 0);
        }
        else removeAlias(argStr(0));
        return {};
    }
    if (m == "GETALIASAT") {
        needArgs(a, 4);
        // getAliasAt 0x10001f0a -> getGraphicsObjectAlias 0x10007473: x, y, ignore visibility,
        // ignore alpha (0x1007a55d..0x1007a597)
        const int px = argInt(0), py = argInt(1);
        const bool noVis = argBool(2), noAlpha = argBool(3);
        Entry* e = entryAt(px, py, noVis, noAlpha);
        return Value::ofStr(e ? e->alias : "NULL");
    }
    if (m == "GETINFOAT") {
        needArgs(a, 5);
        // getInfoAt 0x10006d7f: x, y, ignore visibility, ignore alpha, array; the fifth argument
        // is also read as a layer number, which getEntryAt 0x1000326f does not use
        // read in order: 0, 1, 2, 3, getParameterInteger 4, then getParameterString 4 (0x1007a855..0x1007a8cf)
        const int px = argInt(0), py = argInt(1);
        const bool noVis = argBool(2), noAlpha = argBool(3);
        (void)argInt(4);
        const std::string arrName = argStr(4);
        Entry* e = entryAt(px, py, noVis, noAlpha);
        Object* arr = cont ? cont->getObject(arrName) : nullptr;
        if (e) appendInfo(arr, *this, *e);
        return {};
    }
    if (m == "GETALIASINFO") {
        needArgs(a, 2);
        // getAliasInfo 0x10002bfd: alias, array
        // getParameterString 0, then 1 (0x1007ac23 / 0x1007ac3e)
        const std::string alias = argStr(0);
        Object* arr = cont ? cont->getObject(argStr(1)) : nullptr;
        if (Entry* e = aliasEntry(alias)) appendInfo(arr, *this, *e);
        return {};
    }
    if (m == "GETCELLCORD") {
        needArgs(a, 3);
        // getCellCord 0x10005cbd: x, y, array: the cell column and row appended either way,
        // TRUE when the point is inside the pattern (both edges included)
        // getParameterInteger 0, 1, getParameterString 2, and with a fifth getParameterInteger 4, dropped
        // (0x1007af65..0x1007afed)
        int px = argInt(0) - x, py = argInt(1) - y;
        auto* arr = dynamic_cast<Array*>(cont ? cont->getObject(argStr(2)) : nullptr);
        if (a.size() > 4) (void)argInt(4);
        bool in = px <= width && px >= 0 && py <= height && py >= 0;
        if (!arr || gridX == 0 || gridY == 0) {
            // a missing array is a null object, a zero cell size a division by zero
            if (strictMode()) strictCrash("CMC_Pattern_Runner::getCellCord 0x1007af30");
            return Value::ofBool(in);
        }
        arr->items.push_back(Value::ofInt(px / gridX));
        arr->items.push_back(Value::ofInt(py / gridY));
        return Value::ofBool(in);
    }
    if (m == "GETALIASATCELL") {
        needArgs(a, 2);
        // getAliasAtCell 0x10001e4c: column, row [, layer]
        int col = argInt(0), row = argInt(1), layer = a.size() > 2 ? argInt(2) : 0;
        if (!inGrid(col, row, layer)) {
            if (strictMode()) strictCrash("CMC_Pattern_Runner::getAliasAtCell 0x1007a6a0");
            return Value::ofStr("NULL");
        }
        Entry* e = cell(col, row, layer);
        return Value::ofStr(e ? e->alias : "NULL");
    }
    Value r = Object::call(ctx, m, a);
    if (m == "ADDBEHAVIOUR") verifyBehaviours();
    return r;
}

}
