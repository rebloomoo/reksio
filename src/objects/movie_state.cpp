// CMC_Movie and its CMovie in a save state (engine/state/registry.h). the port plays no movie: no stream opens,
// so what a state holds is what scripts set.
//
// MOVIE, version 1: i64 +0x208, +0x210 the loop, flag +0x220 a frame came, flag +0x221 it ended, i32 the position,
// flag visible, flag it was put on the canvas; i32 PRIORITY, told apart from the start's
// last CGraphicsObject's own part (objects/gfx_state.h putDrawable)
#include "objects/gfx_state.h"
#include "objects/movie.h"
#include "objects/object_state.h"

namespace bloomoo::engine::state {

using objects::Movie;

template <>
struct StateIo<Movie> {
    static void save(SaveCtx& c, Writer& w, const Movie& o) {
        // (open fails in the port, play starts no thread: neither is ever set)
        if (o.stream || o.thread) c.notSerialized("a MOVIE with an open stream or its thread (" + c.pathOf(&o) + ")");
        w.i64(o.loopStart), w.i64(o.loopEnd);
        w.flag(o.frameUpdated), w.flag(o.ended);
        w.i32(o.x), w.i32(o.y);
        w.flag(o.visible_), w.flag(o.put_);
        w.i32(o.priority);
        putDrawable(c, w, o, c.pathOf(&o));
    }
    static void load(LoadCtx& c, Reader& r, Movie& o) {
        o.loopStart = r.i64(), o.loopEnd = r.i64();
        o.frameUpdated = r.flag(), o.ended = r.flag();
        o.x = r.i32(), o.y = r.i32();
        o.visible_ = r.flag(), o.put_ = r.flag();
        int32_t priority = r.i32();
        if (!c.wasMade(&o)) c.sameAsStart("the PRIORITY of " + c.pathOf(&o), std::to_string(priority), std::to_string(o.priority));
        if (!r.bad) getDrawable(c, r, o);
    }
};

void registerMovieState(Registry& reg) { reg.type<Movie>("MOVIE", 1, kObjs); }

}
