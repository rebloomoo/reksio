// the runner of RiU's Matrix.dll (RiU-piklib71): the method table and the 19 handlers. see matrix.h. the handlers'
// argument order is the listing's (each getParameterInteger is the runner's vt +0x34 then CMC_Integer::getValue, the
// field is the object's vt +0x60); a result is allocInteger / allocBool then setValue, the rest return null
#include "matrix/matrix.h"

namespace bloomoo::matrix {

namespace {
Runner* g_runner = nullptr;  // DAT_1000f168
int g_prepares = 0;
}  // namespace

Runner* runnerSingleton() { return g_runner; }

int Runner::prepares() { return g_prepares; }

// 0x10004fc0 (vt +0x4c through the thunk 0x10005030): the singleton made once (new 0x10, 0x10005eb0), then its
// prepareMthHashSet (vt +0x20)
Runner* CMC_Matrix::getRunner() {
    if (!g_runner) {
        g_runner = new Runner(host_);
        g_runner->prepareMthHashSet();
    }
    return g_runner;
}

// 0x10005eb0: CMC_Runner::CMC_Runner (PIKLIB71 0x10061080), the vtable 0x100099d0
Runner::Runner(Host& host) : host_(host) {}

// 0x10005ed0: the runner's dtor (the import ~CMC_Behaviour_Runner, folded with ~CMC_Runner), delete with bit 0; the
// caller (~CMC_Matrix 0x10004c30) clears DAT_1000f168
void Runner::deletingDtor(Runner* self, uint8_t flags) {
    if (self == g_runner) g_runner = nullptr;
    if (flags & 1) delete self;
    else self->~Runner();
}

// 0x10006120: CMC_Runner::prepareMthHashSet (the base's names, the engine's), then CHashtable::put(CStringHashCode,
// CInteger) per name in this order
void Runner::prepareMthHashSet() {
    g_prepares++;
    static const std::pair<const char*, int> kNames[] = {
        {"TICK", 1},         {"NEXT", 2},          {"MOVE", 3},        {"SET", 4},           {"GET", 13},
        {"LOAD", 5},         {"GETOFFSET", 6},     {"ISGATEEMPTY", 7}, {"SETGATE", 8},       {"ISINGATE", 9},
        {"GETFIELDPOSX", 10}, {"GETFIELDPOSY", 11}, {"GETCELLSNO", 12}, {"SETROW", 14},       {"CANHEROGOTO", 15},
        {"GETWIDTH", 16},    {"GETHEIGHT", 17},    {"CALCENEMYMOVEDIR", 18}, {"CALCENEMYMOVEDEST", 19},
    };
    for (auto& [n, id] : kNames) ids_[n] = id;
}

int Runner::methodId(const std::string& name) const {
    auto it = ids_.find(name);
    return it == ids_.end() ? -1 : it->second;
}

// 0x10005ef0
Result Runner::run(int id, CMC_Matrix* o, Scene* s, Params& p) {
    switch (id) {
    case 1: return tick(o);
    case 2: return next(o);
    case 3: return move(o, p);
    case 4: return set(o, p);
    case 5: return load(o, p);
    case 6: return getOffset(o, p);
    case 7: return isGateEmpty(o);
    case 8: return setGate(o, p);
    case 9: return isInGate(o, p);
    case 10: return getFieldPosX(o, p);
    case 11: return getFieldPosY(o, p);
    case 12: return getCellsNo(o, p);
    case 13: return get(o, p);
    case 14: return setRow(o, p);
    case 15: return canHeroGoTo(o, p);
    case 16: return getWidth(o);
    case 17: return getHeight(o);
    case 18: return calcEnemyMoveDir(o, p);
    case 19: return calcEnemyMoveDest(o, p);
    default: return host_.runnerBaseRun(id, o, s, p);
    }
}

// the object's vt +0x60 (+0x38); the handlers call the field's methods on it unchecked
Field* Runner::field(CMC_Matrix* o, const char* where) {
    Field* f = o ? o->getField() : nullptr;
    if (!f) host_.fault(where);
    return f;
}

// 1 0x10005610: field vt +4
Result Runner::tick(CMC_Matrix* o) {
    if (Field* f = field(o, "Matrix TICK 0x10005610 (no field)")) f->tick();
    return std::nullopt;
}

// 2 0x10005630: INTEGER of field vt +8
Result Runner::next(CMC_Matrix* o) {
    Field* f = field(o, "Matrix NEXT 0x10005630 (no field)");
    return Variable::ofInt(f ? f->next() : 0);
}

// 3 0x10005660: 2 parameters vt +0xc(a0, a1, 0); any other count vt +0x10((a0, a1), (a2, a3), 0)
Result Runner::move(CMC_Matrix* o, Params& p) {
    if (p.count() == 2) {
        int a0 = pi(p, 0), a1 = pi(p, 1);
        if (Field* f = field(o, "Matrix MOVE 0x10005660 (no field)")) f->move(a0, a1, 0);
        return std::nullopt;
    }
    int a0 = pi(p, 0), a1 = pi(p, 1), a2 = pi(p, 2), a3 = pi(p, 3);
    if (Field* f = field(o, "Matrix MOVE 0x10005660 (no field)")) f->move(Point{a0, a1}, Point{a2, a3}, 0);
    return std::nullopt;
}

// 4 0x10005770: 2 parameters vt +0x14(a0, a1); any other count vt +0x18((a0, a1), a2)
Result Runner::set(CMC_Matrix* o, Params& p) {
    if (p.count() == 2) {
        int a0 = pi(p, 0), a1 = pi(p, 1);
        if (Field* f = field(o, "Matrix SET 0x10005770 (no field)")) f->set(a0, (uint8_t)a1);
        return std::nullopt;
    }
    int a0 = pi(p, 0), a1 = pi(p, 1), a2 = pi(p, 2);
    if (Field* f = field(o, "Matrix SET 0x10005770 (no field)")) f->set(Point{a0, a1}, (uint8_t)a2);
    return std::nullopt;
}

// 5 0x100055a0 (unreachable in RiU: no script calls LOAD): getParameterString(0) -> field vt 0
Result Runner::load(CMC_Matrix* o, Params& p) {
    std::string name = host_.getParameterString(p, 0);
    if (Field* f = field(o, "Matrix LOAD 0x100055a0 (no field)")) f->load(name);
    return std::nullopt;
}

// 6 0x10005850: INTEGER offset(a0, a1) (0x10001d80), no count test
Result Runner::getOffset(CMC_Matrix* o, Params& p) {
    int a0 = pi(p, 0), a1 = pi(p, 1);
    Field* f = field(o, "Matrix GETOFFSET 0x10005850 (no field)");
    return Variable::ofInt(f ? f->offset(a0, a1) : 0);
}

// 7 0x10005930: BOOL 0x10002cc0
Result Runner::isGateEmpty(CMC_Matrix* o) {
    Field* f = field(o, "Matrix ISGATEEMPTY 0x10005930 (no field)");
    return Variable::ofBool(f ? f->isGateEmpty() : false);
}

// 8 0x100058b0: 0x10002d80(a0, a1, a2, a3), no count test
Result Runner::setGate(CMC_Matrix* o, Params& p) {
    int a0 = pi(p, 0), a1 = pi(p, 1), a2 = pi(p, 2), a3 = pi(p, 3);
    if (Field* f = field(o, "Matrix SETGATE 0x100058b0 (no field)")) f->setGate(a0, a1, a2, a3);
    return std::nullopt;
}

// 9 0x10005960: BOOL; 1 parameter 0x10002e20(offset), any other count 0x10002da0(a0, a1)
Result Runner::isInGate(CMC_Matrix* o, Params& p) {
    if (p.count() == 1) {
        int a0 = pi(p, 0);
        Field* f = field(o, "Matrix ISINGATE 0x10005960 (no field)");
        return Variable::ofBool(f ? f->isInGate(a0) : false);
    }
    int a0 = pi(p, 0), a1 = pi(p, 1);
    Field* f = field(o, "Matrix ISINGATE 0x10005960 (no field)");
    return Variable::ofBool(f ? f->isInGate(a0, a1) : false);
}

// 10 0x10005a00: INTEGER; 1 parameter 0x10002f50(offset), any other count 0x10002e50(a0, a1)
Result Runner::getFieldPosX(CMC_Matrix* o, Params& p) {
    if (p.count() == 1) {
        int a0 = pi(p, 0);
        Field* f = field(o, "Matrix GETFIELDPOSX 0x10005a00 (no field)");
        return Variable::ofInt(f ? f->fieldPosX(a0) : 0);
    }
    int a0 = pi(p, 0), a1 = pi(p, 1);
    Field* f = field(o, "Matrix GETFIELDPOSX 0x10005a00 (no field)");
    return Variable::ofInt(f ? f->fieldPosX(a0, a1) : 0);
}

// 11 0x10005aa0: INTEGER; 1 parameter 0x10002f60(offset), any other count 0x10002f00(a0, a1)
Result Runner::getFieldPosY(CMC_Matrix* o, Params& p) {
    if (p.count() == 1) {
        int a0 = pi(p, 0);
        Field* f = field(o, "Matrix GETFIELDPOSY 0x10005aa0 (no field)");
        return Variable::ofInt(f ? f->fieldPosY(a0) : 0);
    }
    int a0 = pi(p, 0), a1 = pi(p, 1);
    Field* f = field(o, "Matrix GETFIELDPOSY 0x10005aa0 (no field)");
    return Variable::ofInt(f ? f->fieldPosY(a0, a1) : 0);
}

// 12 0x10005b40: INTEGER; no parameters 0x10002f80 (w*h), any other count 0x10002ff0(a0 as a char)
Result Runner::getCellsNo(CMC_Matrix* o, Params& p) {
    if (p.count() == 0) {
        Field* f = field(o, "Matrix GETCELLSNO 0x10005b40 (no field)");
        return Variable::ofInt(f ? f->cellsNo() : 0);
    }
    int a0 = pi(p, 0);
    Field* f = field(o, "Matrix GETCELLSNO 0x10005b40 (no field)");
    return Variable::ofInt(f ? f->cellsNo((int8_t)a0) : 0);
}

// 13 0x10005bb0: INTEGER of the code byte (AND 0xff); 1 parameter vt +0x1c(offset), any other count vt +0x20(a0, a1)
Result Runner::get(CMC_Matrix* o, Params& p) {
    if (p.count() == 1) {
        int a0 = pi(p, 0);
        Field* f = field(o, "Matrix GET 0x10005bb0 (no field)");
        return Variable::ofInt(f ? f->get(a0) : 0);
    }
    int a0 = pi(p, 0), a1 = pi(p, 1);
    Field* f = field(o, "Matrix GET 0x10005bb0 (no field)");
    return Variable::ofInt(f ? f->get(a0, a1) : 0);
}

// 14 0x10005c50: the row (parameter 0, read first), then for i = 1 while i < count: vt +0x18((i - 1, row), a_i)
Result Runner::setRow(CMC_Matrix* o, Params& p) {
    int row = pi(p, 0);
    for (int i = 1; i < p.count(); i++) {
        int v = pi(p, i);
        if (Field* f = field(o, "Matrix SETROW 0x10005c50 (no field)")) f->set(Point{i - 1, row}, (uint8_t)v);
    }
    return std::nullopt;
}

// 15 0x10005cf0: BOOL; 1 parameter 0x10003130(offset), any other count 0x10003110(a0, a1)
Result Runner::canHeroGoTo(CMC_Matrix* o, Params& p) {
    if (p.count() == 1) {
        int a0 = pi(p, 0);
        Field* f = field(o, "Matrix CANHEROGOTO 0x10005cf0 (no field)");
        return Variable::ofBool(f ? f->canHeroGoTo(a0) : false);
    }
    int a0 = pi(p, 0), a1 = pi(p, 1);
    Field* f = field(o, "Matrix CANHEROGOTO 0x10005cf0 (no field)");
    return Variable::ofBool(f ? f->canHeroGoTo(a0, a1) : false);
}

// 16 0x10005d90 / 17 0x10005dc0 (unreachable in RiU: no script calls them): INTEGER +0x34 / +0x38
Result Runner::getWidth(CMC_Matrix* o) {
    Field* f = field(o, "Matrix GETWIDTH 0x10005d90 (no field)");
    return Variable::ofInt(f ? f->width() : 0);
}
Result Runner::getHeight(CMC_Matrix* o) {
    Field* f = field(o, "Matrix GETHEIGHT 0x10005dc0 (no field)");
    return Variable::ofInt(f ? f->height() : 0);
}

// 18 0x10005df0: INTEGER 0x100033a0(a0, a1)
Result Runner::calcEnemyMoveDir(CMC_Matrix* o, Params& p) {
    int a0 = pi(p, 0), a1 = pi(p, 1);
    Field* f = field(o, "Matrix CALCENEMYMOVEDIR 0x10005df0 (no field)");
    return Variable::ofInt(f ? f->calcEnemyMoveDir(a0, a1) : 0);
}

// 19 0x10005e50: INTEGER 0x100034f0(a0, a1)
Result Runner::calcEnemyMoveDest(CMC_Matrix* o, Params& p) {
    int a0 = pi(p, 0), a1 = pi(p, 1);
    Field* f = field(o, "Matrix CALCENEMYMOVEDEST 0x10005e50 (no field)");
    return Variable::ofInt(f ? f->calcEnemyMoveDest(a0, a1) : 0);
}

}  // namespace bloomoo::matrix
