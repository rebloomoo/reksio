// the grid of RiU's Matrix.dll (RiU-piklib71), see field.h. every function read with rea ghidra; where the decompile
// and the listing disagree the listing is followed (named below)
#include "matrix/field.h"

#include "matrix/matrix.h"

namespace bloomoo::matrix {

uint8_t Field::rd(const std::vector<uint8_t>& g, int64_t i) const {
    if (i < 0 || i >= (int64_t)g.size()) return 0;
    return g[(size_t)i];
}

void Field::wr(std::vector<uint8_t>& g, int64_t i, uint8_t v, const char* where) {
    if (i < 0 || i >= (int64_t)g.size()) {
        host_.fault(where);
        return;
    }
    g[(size_t)i] = v;
}

Cell* Field::cell(int64_t i, const char* where) {
    if (i < 0 || i >= (int64_t)cells_.size()) {
        if (where) host_.fault(where);
        return nullptr;
    }
    return &cells_[(size_t)i];
}

// 0x10002130: +4 window, +8 object, the scan cursor and the gate rect 0, size / base / cell size stored, then
// operator new(w*h) for the codes (+0xc) and the marks (+0x10), new(w*h*12 + 4) with the count first and the eh
// vector ctor iterator 0x1000847a (cell ctor 0x10003540) for the cells (+0x54). the cells get their screen positions
// column by column: x = base x + col * cell w, y = base y + row * cell h, cell index w*row + col. only the codes are
// zeroed (0x10001d50); the marks are fresh heap until the first TICK clears them, which the owner's rule reads as 0.
// w*h is a 32-bit product: a negative one is an allocation VC6's operator new fails (null grids, nothing written)
Field::Field(Host& host, Window* window, CMC_Matrix* object, Point size, Point base, int cellW, int cellH)
    : host_(host), window_(window), object_(object), w_(size.x), h_(size.y), baseX_(base.x), baseY_(base.y),
      cellW_(cellW), cellH_(cellH) {
    int32_t n = (int32_t)((uint32_t)size.x * (uint32_t)size.y);
    if (n > 0) {
        codes_.assign((size_t)n, 0);
        marks_.assign((size_t)n, 0);
        cells_.assign((size_t)n, Cell{});
    }
    int px = base.x;
    for (int col = 0; col < w_; col++) {
        int py = base.y;
        for (int row = 0; row < h_; row++) {
            if (Cell* c = cell((int64_t)w_ * row + col, "Matrix field ctor 0x10002130 (a cell past the block)")) {
                c->x = px;
                c->y = py;
            }
            py += cellH_;
        }
        px += cellW_;
    }
    clearCodes();
}

Field::~Field() = default;

// 0x10001d50: memset of w*h bytes (dwords, then bytes), nothing when w*h is not above 0
void Field::clearCodes() {
    for (auto& b : codes_) b = 0;
}
void Field::clearMarks() {
    for (auto& b : marks_) b = 0;
}

// 0x10001d80
int Field::offset(int x, int y) const { return (int)((uint32_t)w_ * (uint32_t)y + (uint32_t)x); }

// 0x10001da0: a non-zero mark in row y from column x, or in any row above it from column 0. y below 0: false
bool Field::anyMarkFrom(int x, int y) {
    for (int yy = y; yy >= 0; yy--) {
        int i = yy != y ? 0 : x;
        for (; i < w_; i++)
            if (rd(marks_, (int64_t)w_ * yy + i) != 0) return true;
    }
    return false;
}

// 0x10001e00 (signal by value, CXPoint by value, int; ret 0x18): the object's vt +0x58 getBehaviour(signal); with a
// pair, a CXArray(0x65, 0.75) gets three CXStrings set by operator=(int) (_itoa base 10): x, y and the mark, and the
// pair's behaviour runs with it (vt +0x60, the object, the array, true); then the array's deleting dtor
void Field::fire(const std::string& signal, Point p, int mark) {
    host_.runBehaviour(object_, signal, {std::to_string(p.x), std::to_string(p.y), std::to_string(mark)});
}

// 0x10002100: the cell after (x, y) in NEXT's order: x + 1, or column 0 of the row above at the row's end
Point Field::nextCell(int x, int y) const {
    if (w_ - 1 <= x) return {0, y - 1};
    return {x + 1, y};
}

// vt +0x00 0x10002320 (LOAD, unreachable in RiU): the codes zeroed, then for each row n the application config's
// (window +0x30, its +0x18) GetString(name, "row" + (n + 1)), split by CStringTokenizer on ", " and each token's
// toNumber stored as the row's next byte, with no count test (a row of more than w tokens runs into the next rows)
void Field::load(const std::string& name) {
    clearCodes();
    if (!window_) {
        host_.fault("Matrix LOAD 0x10002320 (no window: +4's +0x30)");
        return;
    }
    for (int n = 0; n < h_; n++) {
        std::string key = "row" + std::to_string(n + 1);
        std::string line = host_.configGetString(window_, name, key);
        int i = 0;
        for (const std::string& tok : host_.tokenize(line, ", ")) {
            wr(codes_, (int64_t)w_ * n + i, (uint8_t)host_.toNumber(tok), "Matrix LOAD 0x10002320 (a token past the grid)");
            i++;
        }
    }
}

// vt +0x04 0x10002630 (TICK), from the listing: the scan cursor to (0, h-2), the marks cleared, then per column,
// rows h-2 up to 0, each stone (2):
// - empty below: mark 1 (fall); an enemy (5) below: mark 4. either then skips up the stones stacked on it
// - a stone below: a stone that has another one on it stays (state 0); else it rolls left (state 2, mark 2) when the
//   cells left of it and left of the one below are empty and no mark is set one or two columns left in its row, or
//   right (state 3, mark 3) by the same test on the right; else state 0. the tests read the grids flat: column 0's
//   "left" is the previous row's last cell, the last column's "right" the next row's first
// - anything else below: state 0
// the marks read left of a cell are the ones this pass set, so the scan order is behaviour
void Field::tick() {
    scanX_ = 0;
    scanY_ = h_ - 2;
    clearMarks();
    for (int x = 0; x < w_; x++) {
        for (int y = h_ - 2; y >= 0; y--) {
            int64_t i = (int64_t)w_ * y + x;
            if (rd(codes_, i) != 2) continue;
            int64_t below = (int64_t)(y + 1) * w_ + x;
            uint8_t c = rd(codes_, below);
            if (c == 0 || c == 5) {
                wr(marks_, i, c == 0 ? 1 : 4, "Matrix TICK 0x10002630 (a mark past the grid)");
                // 0x100027a9: the stones on top of this one are passed over
                int64_t p = (int64_t)(y - 1) * w_ + x;
                if (rd(codes_, p) == 2) {
                    int yy = y;
                    while (yy >= 0) {
                        uint8_t b = rd(codes_, p - w_);
                        p -= w_;
                        yy--;
                        if (b != 2) break;
                    }
                    y = yy;
                }
                continue;
            }
            Cell* ci = cell(i, "Matrix TICK 0x10002630 (a cell past the block)");
            if (c != 2 || (y != 0 && rd(codes_, (int64_t)(y - 1) * w_ + x) == 2)) {
                if (ci) ci->setState(0);
                continue;
            }
            if ((x == 0 || rd(marks_, i - 1) == 0) && (x <= 1 || rd(marks_, i - 2) == 0) && rd(codes_, i - 1) == 0 &&
                rd(codes_, below - 1) == 0) {
                if (ci) ci->setState(2);
                wr(marks_, i, 2, "Matrix TICK 0x10002630 (a mark past the grid)");
            } else if ((x == w_ - 1 || rd(marks_, i + 1) == 0) && (x >= w_ - 2 || rd(marks_, i + 2) == 0) &&
                       rd(codes_, i + 1) == 0 && rd(codes_, below + 1) == 0) {
                if (ci) ci->setState(3);
                wr(marks_, i, 3, "Matrix TICK 0x10002630 (a mark past the grid)");
            } else if (ci) {
                ci->setState(0);
            }
        }
    }
}

// vt +0x08 0x10002800 (NEXT), from the listing: from the scan cursor (+0x14 in its row, then whole rows up to 0) the
// first marked cell: mark 1 moves (x, y) to (x, y+1) with state 1 (vt +0x10) and the result is 2 when the cell two
// rows below holds 99 (the mole); 2 moves to (x-1, y+1) with state 2, 3 to (x+1, y+1) with state 3; 4 is taken only
// when its cell's state is 1 (set back to 0), else the scan goes on; other marks take no move. then, when a mark is
// left after this cell (0x10001da0 from 0x10002100's next cell), the cursor goes to that next cell, ONNEXT(x, y,
// mark) fires and the result is 1 (or 2); else the cursor becomes (w, -1), ONLATEST(x, y, mark) fires and the result
// is 0 (or 2). nothing marked from the cursor on: 0, no signal. the marks are never cleared here
int Field::next() {
    int ret = 0;
    for (int y = scanY_; y >= 0; y--) {
        int x = y == scanY_ ? scanX_ : 0;
        for (; x < w_; x++) {
            int mark = rd(marks_, (int64_t)w_ * y + x);
            if (mark == 0) continue;
            bool take = true;
            switch (mark) {
            case 1:
                move(Point{x, y}, Point{x, y + 1}, 1);
                if (rd(codes_, (int64_t)(y + 2) * w_ + x) == 99) ret = 2;
                break;
            case 2: move(Point{x, y}, Point{x - 1, y + 1}, 2); break;
            case 3: move(Point{x, y}, Point{x + 1, y + 1}, 3); break;
            case 4: {
                Cell* c = cell((int64_t)w_ * y + x, nullptr);
                if (c && c->getState() == 1) c->setState(0);
                else take = false;
                break;
            }
            default: break;
            }
            if (!take) continue;
            Point n = nextCell(x, y);
            if (anyMarkFrom(n.x, n.y)) {
                n = nextCell(x, y);
                scanX_ = n.x;
                scanY_ = n.y;
                fire("ONNEXT", Point{x, y}, mark);
                return ret == 0 ? 1 : ret;
            }
            scanX_ = w_;
            scanY_ = -1;
            fire("ONLATEST", Point{x, y}, mark);
            return ret;
        }
    }
    return 0;
}

// vt +0x0c 0x10002ab0: unless the target holds 8 (an explosion) the source's code is copied there, and a stone (2)
// there takes the state; the source becomes 0 and its cell state 0 either way
void Field::move(int from, int to, int state) {
    if (rd(codes_, to) != 8) {
        wr(codes_, to, rd(codes_, from), "Matrix MOVE 0x10002ab0 (a target past the grid)");
        if (rd(codes_, to) == 2) {
            if (Cell* c = cell(to, "Matrix MOVE 0x10002ab0 (a target cell past the block)")) c->setState(state);
        }
    }
    wr(codes_, from, 0, "Matrix MOVE 0x10002ab0 (a source past the grid)");
    if (Cell* c = cell(from, "Matrix MOVE 0x10002ab0 (a source cell past the block)")) c->setState(0);
}

// vt +0x10 0x10002a80: vt +0x0c with the two offsets w*y + x
void Field::move(Point from, Point to, int state) { move(offset(from.x, from.y), offset(to.x, to.y), state); }

// vt +0x14 0x10002b60
void Field::set(int off, uint8_t code) { wr(codes_, off, code, "Matrix SET 0x10002b60 (an offset past the grid)"); }

// vt +0x18 0x10002b20
void Field::set(Point p, uint8_t code) {
    wr(codes_, (int64_t)w_ * p.y + p.x, code, "Matrix SET 0x10002b20 (a cell past the grid)");
}

// vt +0x1c 0x10002cb0 / vt +0x20 0x10002c90: the code byte
uint8_t Field::get(int off) { return rd(codes_, off); }
uint8_t Field::get(int x, int y) { return rd(codes_, (int64_t)w_ * y + x); }

// 0x10002cc0 (ISGATEEMPTY): false when a cell of the gate rect, both ends included, holds a stone (2); column by
// column, each from the top row down
bool Field::isGateEmpty() {
    for (int x = gl_; x <= gr_; x++)
        for (int y = gt_; y <= gb_; y++)
            if (rd(codes_, (int64_t)w_ * y + x) == 2) return false;
    return true;
}

// 0x10002d80 (SETGATE)
void Field::setGate(int l, int t, int r, int b) {
    gl_ = l;
    gt_ = t;
    gr_ = r;
    gb_ = b;
}

// 0x10002da0: CXRect::IsInRect(int, int) PIKLIB71 0x10089b10 -> IsInRect(CXPoint) 0x10089ae0: left <= x <= right and
// top <= y <= bottom. the gate is (0, 0, 0, 0) until SETGATE, so cell 0 is in it
bool Field::isInGate(int x, int y) const { return gl_ <= x && x <= gr_ && gt_ <= y && y <= gb_; }

// 0x10002e20: IsInRect(CXPoint(offset % w, offset / w)) (IDIV)
bool Field::isInGate(int off) {
    if (w_ == 0) {
        host_.fault("Matrix ISINGATE 0x10002e20 (IDIV by a width of 0)");
        return false;
    }
    if (w_ == -1 && off == INT32_MIN) {
        host_.fault("Matrix ISINGATE 0x10002e20 (IDIV overflow)");
        return false;
    }
    return isInGate(off % w_, off / w_);
}

// 0x10002e50 / 0x10002f00 / 0x10002f50 / 0x10002f60: a cell's x or y; past the block it reads foreign heap (0)
int Field::fieldPosX(int x, int y) {
    Cell* c = cell((int64_t)w_ * y + x, nullptr);
    return c ? c->x : 0;
}
int Field::fieldPosY(int x, int y) {
    Cell* c = cell((int64_t)w_ * y + x, nullptr);
    return c ? c->y : 0;
}
int Field::fieldPosX(int off) {
    Cell* c = cell(off, nullptr);
    return c ? c->x : 0;
}
int Field::fieldPosY(int off) {
    Cell* c = cell(off, nullptr);
    return c ? c->y : 0;
}

// 0x10002f80: w*h
int Field::cellsNo() const { return (int)((uint32_t)h_ * (uint32_t)w_); }

// 0x10002ff0: the cells whose code byte equals the char argument (both signed chars)
int Field::cellsNo(int8_t code) {
    int n = 0;
    for (uint8_t b : codes_)
        if ((int8_t)b == code) n++;
    return n;
}

// 0x10003110 -> 0x10003130
bool Field::canHeroGoTo(int x, int y) { return canHeroGoTo(offset(x, y)); }

// 0x10003130: a code among 0, 1, 3, 8, 9, 5 and the cell not in the gate rect
bool Field::canHeroGoTo(int off) {
    uint8_t c = rd(codes_, off);
    if (c != 0 && c != 1 && c != 3 && c != 8 && c != 9 && c != 5) return false;
    return !isInGate(off);
}

// 0x10003230: 99 (the mole) or 0, and not in the gate rect
bool Field::enemyCanEnter(int off) {
    uint8_t c = rd(codes_, off);
    if (c != 99 && c != 0) return false;
    return !isInGate(off);
}

// 0x10003260
bool Field::enemyCanStep(int off, int dir) { return enemyCanEnter(calcEnemyMoveDest(off, dir)); }

// the direction tables, from the listings (0 left, 1 up, 2 right, 3 down)
int Field::turnA(int dir) {  // 0x10003280
    if (dir == 0) return 3;
    if (dir == 1) return 0;
    if (dir == 3) return 2;
    return 1;
}
int Field::turnB(int dir) {  // 0x100032e0
    if (dir == 0) return 1;
    if (dir == 1) return 2;
    if (dir == 3) return 0;
    return 3;
}
int Field::reverse(int dir) {  // 0x10003340
    if (dir == 0) return 2;
    if (dir == 1) return 3;
    if (dir == 3) return 1;
    return 0;
}

// 0x100033a0 (CALCENEMYMOVEDIR): the first of turnA(dir), dir, turnB(dir), reverse(dir) the enemy can step to; 4 when
// none
int Field::calcEnemyMoveDir(int off, int dir) {
    int d = turnA(dir);
    if (enemyCanStep(off, d)) return d;
    if (enemyCanStep(off, dir)) return dir;
    d = turnB(dir);
    if (enemyCanStep(off, d)) return d;
    d = reverse(dir);
    if (!enemyCanStep(off, d)) d = 4;
    return d;
}

// 0x100034f0 (CALCENEMYMOVEDEST): 0 -1, 1 -w, 2 +1, 3 +w, any other the offset itself
int Field::calcEnemyMoveDest(int off, int dir) const {
    switch (dir) {
    case 0: return off - 1;
    case 1: return (int)((uint32_t)off - (uint32_t)w_);
    case 2: return off + 1;
    case 3: return (int)((uint32_t)off + (uint32_t)w_);
    default: return off;
    }
}

}  // namespace bloomoo::matrix
