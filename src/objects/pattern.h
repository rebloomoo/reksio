#pragma once
// PATTERN: CMC_Pattern around a CPattern, a grid of cells in layers, each cell showing a graphics
// object moved to the cell's corner while the pattern draws
#include "objects/gfxref.h"

#include <memory>

namespace bloomoo::objects {

class PatternObject : public GfxButton, public gfx::Drawable {
public:
    PatternObject(Container* c, const script::CnvElement* e);
    ~PatternObject() override;

    std::vector<std::string> signalNames() const override;
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;
    void init() override;
    bool doneFirst() const override { return true; }  // 0x1000469c
    void done() override;                             // 0x10007531: removeAll, then ONDONE

    // CPatternEntry
    struct Entry {
        int col = 0, row = 0;           // +0x10 / +0x14
        std::string alias;              // +0x18
        gfx::Drawable* gfx = nullptr;   // +0x28
        std::string gfxName;
        int info = 0;                   // +0x2c
        std::string infoStr;            // +0x30
        bool locked = false;            // +0x40
    };
    // CPattern::add 0x1000250e / remove(int,int,int) 0x10001767 / remove(CXString) 0x10001163 /
    // removeAll 0x100030fd
    void add(const std::string& alias, int col, int row, int layer, gfx::Drawable* d, const std::string& name,
             int info, const std::string& infoStr);
    void removeAt(int col, int row, int layer);
    void removeAlias(const std::string& alias);
    void removeAll();
    // CPattern::getGraphicsObject 0x10003f8f, getGraphicsObjectAlias 0x10007473, getEntryAt
    // 0x1000326f: the first hit, layer by layer, each in ADD order
    Entry* graphicsAt(int px, int py, bool ignoreVisible, bool ignoreAlpha, int layer, int minAlpha);
    Entry* entryAt(int px, int py, bool ignoreVisible, bool ignoreAlpha);
    Entry* aliasEntry(const std::string& alias);  // 0x100018ca
    Entry* cell(int col, int row, int layer);

    // Drawable: CPattern::Redraw 0x100063bb draws every shown cell object at its cell
    bool isVisible() const override { return visible; }
    void setVisible(bool v) override { visible = v; }
    gfx::Rect boundingBox() const override { return {x, y, x + width, y + height}; }
    void draw(gfx::Surface& dst) override;
    void drawAt(gfx::Surface& dst, int px, int py) override;
    // a hidden pass: the cell objects moved, their redraw state, moved back
    void redrawState(int w, int h) override;
    // CMC_Pattern::serialize N 0x1007b9e0 / W 0x1007be70 (vt 0x98, the same listing):
    // CMC_Object::serialize; storing: the CRefreshScreen priority, the CPattern's +0x154 (visible),
    // that priority, +0x54, +0x58, +0x5c, +0x60, the CPattern's +0x168 (layers). loading reads them
    // back: a new CPattern(window, (+0x54, +0x58), (+0x5c, +0x60), layers) at +0x4c (the old one
    // leaked; its ctor divides the size by the grid), Visible (vt 0x7c), put at the priority when
    // it is not below 0. unreachable in RiKN/RiKwA: vt 0x98 runs only from CMC_Scene::serialize
    // under STOREBINARY (no ^STOREBINARY( in either game)
    void archive(XArchive& ar) override;
    // CMC_Pattern::setAsButton(bool, bool) N 0x100796f0 / W 0x10079b80: +0x52 = the first byte,
    // +0x53 = the second (no listener registered); getPattern N 0x10021310 / W 0x10021660: +0x4c,
    // the CPattern (this object here). unreachable in RiKN/RiKwA: each body's only reference is its
    // stub, whose only one is the export table
    void setAsButton(bool on, bool cursorOn) {
        asButton = on;
        cursor = cursorOn;
    }
    gfx::Drawable* getPattern() { return this; }

    // CPattern's dead exports (port wave 9c, pattern_cells.cpp). N and W the same code (W masked).
    // unreachable in RiKN/RiKwA: each body's only reference is its stub, whose only one is the
    // export table. getGrid N 0x1001af50 / W 0x1001b2a0: +0x158 / +0x15c into the CXSize;
    // getLayers N 0x1001af70 / W 0x1001b2c0: +0x168
    void getGrid(int& gx, int& gy) const {
        gx = gridX;
        gy = gridY;
    }
    int getLayers() const { return layers; }
    // get(a, b, c) N 0x1001af80 / W 0x1001b2d0: grid[c][a][b], the cell (a, b) of layer c;
    // getEntryAtCell(a, b, c) N 0x1001afb0 / W 0x1001b300: grid[a][b][c], the cell (b, c) of
    // layer a. no bounds test: outside the grid a read past its arrays (strictCrash, the guard
    // null)
    Entry* get(int col, int row, int layer);
    Entry* getEntryAtCell(int layer, int col, int row);
    // _switch(c1, r1, c2, r2) N 0x100c7bb0 / W 0x100c7c30: layer 0's cells (c1, r1) and (c2, r2)
    // exchanged in the grid, then the entry now at (c1, r1) gets +0x10 / +0x14 = c1, r1 and the
    // one at (c2, r2) c2, r2 (the layer list +0x164 keeps its order). no bounds test, no null
    // test: an empty cell is a write through null (strictCrash; the guard stops there, after the
    // first entry when only the second is empty)
    void switchCells(int c1, int r1, int c2, int r2);

    int width = 0, height = 0;  // CMC_Pattern+0x54 / +0x58, the CGraphicsObject size
    int gridX = 1, gridY = 1;   // +0x5c / +0x60, CPattern+0x158 / +0x15c
    int layers = 0;             // CPattern+0x168
    int cols = 0, rows = 0;     // the grid arrays' size, fixed at creation
    int x = 0, y = 0;           // +0x7c / +0x80
    uint8_t opacity = 0xff;     // +0xf8, SetOpacity's (the cells are drawn without it)
    // +0x44 / +0xb0: null from CPattern::CPattern 0x100c63f0 (CGraphicsObject 0x100bd0c0 with data 0);
    // only a filter sets one (gobjstate.h), CPattern::Redraw never draws it
    std::shared_ptr<formats::Bitmap> gobjData;
    bool visible = true;
    bool toCanvas = false;
    int priority = 0;
    // +0x160 grid[layer][col][row], +0x164 the layer lists in ADD order
    std::vector<std::vector<std::unique_ptr<Entry>>> lists;

protected:
    gfx::Drawable* buttonGfx() override { return this; }

private:
    bool live(Entry& e);
    void erase(int layer, Entry* e);
    bool inGrid(int col, int row, int layer) const;
    // one entry of the hit tests: moved to its cell, tested, moved back unless the alpha test
    // is skipped (the dll returns before restoring the position there)
    bool hitEntry(Entry& e, int lx, int ly, bool ignoreVisible, bool ignoreAlpha, int minAlpha, bool& early);

public:
    // CPattern::Redraw with dst or a bitmap as destiny, the pattern at px, py
    // dst, into or neither (state only, a w x h destination)
    void drawEntries(gfx::Surface* dst, formats::Bitmap* into, int px, int py, int w = 0, int h = 0);
    // for a save state: how deep a redraw of patterns inside each other is, 0 outside one
    static int redrawDepth();
};

}
