#include "engine/statehash.h"

#include "audio/mixer.h"
#include "engine/random.h"
#include "engine/runtime.h"
#include "engine/scene.h"
#include "engine/state/container.h"
#include "gfx/surface.h"
#include "objects/container.h"
#include "objects/sequence.h"

#include <set>
#include <string>

namespace bloomoo::engine {

namespace {
// the state as text, one token per value (hashed at the end; stateText shows it for a diff)
struct Fnv {
    std::string t;
    void u64(uint64_t v) { t += std::to_string(v) + ' '; }
    void i32(int v) { t += std::to_string(v) + ' '; }
    void str(const std::string& s) { t += std::to_string(s.size()) + ':' + s + ' '; }
    void line() { t += '\n'; }
};

// the one fnv of the save states (state/container.h)
uint64_t fnv(const void* p, size_t n) { return state::fnv64(p, n); }

void walk(Fnv& f, const objects::Container* c, std::set<const objects::Object*>& seen) {
    if (!seen.insert(c).second) return;
    f.str(c->name());
    f.u64(c->objects().size());
    for (const objects::Object* o : c->objects()) {
        if (!o) {
            f.i32(-1);
            continue;
        }
        f.str(o->name());
        f.i32(o->type());
        f.i32(o->cloneCount);
        if (o->isVariable()) {
            script::Value v = o->value();
            f.i32((int)v.type);
            f.str(v.toStr());
        }
        f.line();
        if (auto* sub = dynamic_cast<const objects::Container*>(o)) walk(f, sub, seen);
    }
}
}

std::string stateText(Runtime& rt, bool withMixer) {
    Fnv f;
    f.u64(rt.clock().now());
    f.u64(rt.passCount);
    f.i32(rt.held());
    SceneBase* ep = rt.currentEpisode();
    SceneBase* sc = rt.currentScene();
    f.str(ep ? ep->name() : "");
    f.str(sc ? sc->name() : "");
    std::set<const objects::Object*> seen;
    if (rt.app()) walk(f, rt.app(), seen);
    f.line();
    for (auto& it : rt.canvas().items()) {
        f.i32(it.priority);
        f.i32(it.d->isVisible());
        gfx::Rect r = it.d->boundingBox();
        f.i32(r.x0);
        f.i32(r.y0);
        f.i32(r.x1);
        f.i32(r.y1);
    }
    f.line();
    for (auto* e : rt.anims().entries()) {
        f.i32(e->due);
        f.u64(e->tick);
        f.i32(e->playable ? e->playable->isPlaying() : -1);
    }
    f.line();
    auto& in = rt.input();
    f.i32(in.mouseX());
    f.i32(in.mouseY());
    f.i32(in.cursorShape);
    f.i32(in.cursorVisible);
    f.u64(objects::crtSeed());
    f.u64(peekRandom());
    if (MusicStream* m = rt.musicStream()) {
        f.i32(m->isPlaying());
        f.u64(m->progress());
        f.u64(m->sourcePos());
        f.u64(m->writeOffset());
    }
    if (audio::Mixer* m = withMixer ? rt.mixer() : nullptr) {
        f.line();
        f.t += m->describe();
    }
    return f.t;
}

uint64_t stateHash(Runtime& rt, bool withMixer) {
    std::string t = stateText(rt, withMixer);
    return fnv(t.data(), t.size());
}

uint64_t screenHash(const gfx::Surface& s) {
    return fnv(s.px.data(), s.px.size() * sizeof(s.px[0])) ^ ((uint64_t)s.w << 32 | (uint32_t)s.h);
}

}
