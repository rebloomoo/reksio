#pragma once
// the grid of RiU's Matrix.dll (RiU-piklib71): 0x58 bytes, vtable 0x100094a4 (9 slots), made by the MATRIX object's
// ctor 0x100048e0 and kept at its +0x38. addresses are Matrix.dll's; every body read with rea ghidra (decompile and
// listing).
//
// cell codes the Podkop script uses: 0 empty, 1 ground, 2 stone, 3 dynamite, 4 weak wall, 5 enemy, 6 strong wall,
// 7 dynamite fired, 8 explosion, 9 exit, 99 the mole. marks (TICK's move grid): 1 fall, 2 roll left, 3 roll right,
// 4 a stone over an enemy.
#include <cstdint>
#include <string>
#include <vector>

#include "engine/state/io.h"
#include "matrix/host.h"

namespace bloomoo::matrix {

// the 12-byte cell (ctor 0x10003540: all three 0; its element dtor 0x10003550 is a lone RET)
struct Cell {
    int32_t x = 0;      // +0
    int32_t y = 0;      // +4
    int32_t state = 0;  // +8

    void setState(int32_t v) { state = v; }  // 0x100035c0
    int32_t getState() const { return state; }  // 0x100035d0
};

class Field {
public:
    // 0x10002130 (window, object, size, base, cell w, cell h)
    Field(Host& host, Window* window, CMC_Matrix* object, Point size, Point base, int cellW, int cellH);
    // 0x10002290: the cells (eh vector dtor iterator 0x10008380 with 0x10003550), both grids
    ~Field();

    // the vtable 0x100094a4
    void load(const std::string& name);             // +0x00 0x10002320 (LOAD)
    void tick();                                    // +0x04 0x10002630 (TICK)
    int next();                                     // +0x08 0x10002800 (NEXT)
    void move(int from, int to, int state);         // +0x0c 0x10002ab0 (MOVE, 2 args)
    void move(Point from, Point to, int state);     // +0x10 0x10002a80 (MOVE, 4 args)
    void set(int offset, uint8_t code);             // +0x14 0x10002b60 (SET, 2 args)
    void set(Point p, uint8_t code);                // +0x18 0x10002b20 (SET, 3 args; SETROW)
    uint8_t get(int offset);                        // +0x1c 0x10002cb0 (GET, 1 arg)
    uint8_t get(int x, int y);                      // +0x20 0x10002c90 (GET, 2 args)

    void clearCodes();                              // 0x10001d50 on +0xc
    void clearMarks();                              // 0x10001d50 on +0x10
    int offset(int x, int y) const;                 // 0x10001d80
    bool anyMarkFrom(int x, int y);                 // 0x10001da0
    void fire(const std::string& signal, Point p, int mark);  // 0x10001e00
    Point nextCell(int x, int y) const;             // 0x10002100
    bool isGateEmpty();                             // 0x10002cc0
    void setGate(int l, int t, int r, int b);       // 0x10002d80
    bool isInGate(int x, int y) const;              // 0x10002da0
    bool isInGate(int offset);                      // 0x10002e20
    int fieldPosX(int x, int y);                    // 0x10002e50
    int fieldPosY(int x, int y);                    // 0x10002f00
    int fieldPosX(int offset);                      // 0x10002f50
    int fieldPosY(int offset);                      // 0x10002f60
    int cellsNo() const;                            // 0x10002f80
    int cellsNo(int8_t code);                       // 0x10002ff0
    bool canHeroGoTo(int x, int y);                 // 0x10003110
    bool canHeroGoTo(int offset);                   // 0x10003130
    int width() const { return w_; }                // 0x100031b0
    int height() const { return h_; }               // 0x100031c0
    bool enemyCanEnter(int offset);                 // 0x10003230
    bool enemyCanStep(int offset, int dir);         // 0x10003260
    static int turnA(int dir);                      // 0x10003280
    static int turnB(int dir);                      // 0x100032e0
    static int reverse(int dir);                    // 0x10003340
    int calcEnemyMoveDir(int offset, int dir);      // 0x100033a0
    int calcEnemyMoveDest(int offset, int dir) const;  // 0x100034f0

    // for the tests: the byte grids and cells as the dll holds them
    const std::vector<uint8_t>& codes() const { return codes_; }
    const std::vector<uint8_t>& marks() const { return marks_; }
    std::vector<Cell>& cells() { return cells_; }
    int scanX() const { return scanX_; }
    int scanY() const { return scanY_; }
    int gateL() const { return gl_; }
    int gateT() const { return gt_; }
    int gateR() const { return gr_; }
    int gateB() const { return gb_; }
    int baseX() const { return baseX_; }
    int baseY() const { return baseY_; }
    int cellW() const { return cellW_; }
    int cellH() const { return cellH_; }

private:
    template <class T>
    friend struct engine::state::StateIo;
    // a byte of a w*h grid by index. an index outside the block reads heap the dll does not own: the bytes around a
    // block depend on the run's allocations, the owner's rule for those reads them as 0
    // (xright). no stop: the dll reads on
    uint8_t rd(const std::vector<uint8_t>& g, int64_t i) const;
    // a write outside the block corrupts the heap: a stop under BLOOMOO_STRICT=1, else dropped
    void wr(std::vector<uint8_t>& g, int64_t i, uint8_t v, const char* where);
    Cell* cell(int64_t i, const char* where);

    Host& host_;
    Window* window_;            // +0x04
    CMC_Matrix* object_;        // +0x08
    std::vector<uint8_t> codes_;  // +0x0c, w*h
    std::vector<uint8_t> marks_;  // +0x10, w*h
    int scanX_ = 0;             // +0x14
    int scanY_ = 0;             // +0x18
    // +0x20 the CXRect (vtable, then +0x24 left, +0x28 top, +0x2c right, +0x30 bottom), all 0 from the ctor
    int gl_ = 0, gt_ = 0, gr_ = 0, gb_ = 0;
    int w_ = 0;                 // +0x34
    int h_ = 0;                 // +0x38
    // +0x3c, +0x40 zeroed by the ctor, never read
    int baseX_ = 0;             // +0x44
    int baseY_ = 0;             // +0x48
    int cellW_ = 0;             // +0x4c
    int cellH_ = 0;             // +0x50
    std::vector<Cell> cells_;   // +0x54, w*h
};

}  // namespace bloomoo::matrix
