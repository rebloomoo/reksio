// riu's MATRIX object in a save state (engine/state/registry.h): the grid of Matrix.dll (matrix/field.h). the size,
// the base and the cell size are the cnv's (the ctor's), the module and the runner are the process's and hold nothing
// a script sees.
//
// MATRIX, version 1: flag a field (+0x38), i32 w, i32 h (the cnv's: another size refuses), bytes the codes (+0xc),
// bytes the marks (+0x10), i32 the scan cursor x, y (+0x14, +0x18: NEXT goes on from it), i32 the gate left, top,
// right, bottom (+0x24..+0x30), u32 cells + i32 x, y, state each (+0x54: MOVE writes a cell's state)
#include "matrix/field.h"
#include "matrix/matrix.h"
#include "objects/object_state.h"

#include <typeindex>

namespace bloomoo::objects {
const matrix::CMC_Matrix* matrixOf(const Object* o);
const std::type_info& matrixObjectType();
}

namespace bloomoo::engine::state {

template <>
struct StateIo<matrix::Field> {
    static void save(SaveCtx&, Writer& w, const matrix::Field& f) {
        w.i32(f.w_), w.i32(f.h_);
        w.bytes(f.codes_), w.bytes(f.marks_);
        w.i32(f.scanX_), w.i32(f.scanY_);
        w.i32(f.gl_), w.i32(f.gt_), w.i32(f.gr_), w.i32(f.gb_);
        w.u32((uint32_t)f.cells_.size());
        for (auto& c : f.cells_) w.i32(c.x), w.i32(c.y), w.i32(c.state);
    }
    static void load(LoadCtx& c, Reader& r, matrix::Field& f, const std::string& path) {
        int w = r.i32(), h = r.i32();
        std::vector<uint8_t> codes = r.bytes(), marks = r.bytes();
        int sx = r.i32(), sy = r.i32();
        int gl = r.i32(), gt = r.i32(), gr = r.i32(), gb = r.i32();
        uint32_t n = r.u32();
        if (w != f.w_ || h != f.h_ || codes.size() != f.codes_.size() || marks.size() != f.marks_.size() || n != f.cells_.size()) {
            c.why.set(Refusal::DataChanged, "the game data changed: the size of " + path);
            return;
        }
        f.codes_ = std::move(codes), f.marks_ = std::move(marks);
        f.scanX_ = sx, f.scanY_ = sy;
        f.gl_ = gl, f.gt_ = gt, f.gr_ = gr, f.gb_ = gb;
        for (uint32_t i = 0; i < n && !r.bad; i++) {
            auto& cell = f.cells_[i];
            cell.x = r.i32(), cell.y = r.i32(), cell.state = r.i32();
        }
    }
};

namespace {
void save(SaveCtx& c, Writer& w, const objects::Object& o) {
    const matrix::CMC_Matrix* m = objects::matrixOf(&o);
    const matrix::Field* f = m ? m->getField() : nullptr;
    w.flag(f != nullptr);
    if (f) StateIo<matrix::Field>::save(c, w, *f);
}
void load(LoadCtx& c, Reader& r, objects::Object& o) {
    const matrix::CMC_Matrix* m = objects::matrixOf(&o);
    matrix::Field* f = m ? m->getField() : nullptr;
    const std::string path = c.index.paths.count(&o) ? c.index.paths[&o] : o.name();
    if (r.flag() != (f != nullptr)) {
        c.why.set(Refusal::DataChanged, "the game data changed: the field of " + path);
        return;
    }
    if (f) StateIo<matrix::Field>::load(c, r, *f, path);
}
}

void registerMatrixStateRiu(Registry& reg) {
    TypeIo t;
    t.name = "MATRIX";
    t.version = 1;
    t.section = kObjs;
    t.save = save;
    t.load = load;
    reg.addType(std::type_index(objects::matrixObjectType()), std::move(t));
}

}
