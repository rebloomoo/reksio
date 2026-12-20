// the WORLD objects of riwc and ric in a save state: World.dll's part of each
// (camera, LINK records) here, Sekai's and ode's through sekai/sekai_state.h and ode/ode_state.h.
//
// SEKA, version 1: u32 n, per WORLD object of the tree: its path, Sekai's part of its world (sekai_state.cpp)
//   as a block, the camera (minX, maxX, minY, maxY, widthX, widthY, refX, refY, offX, offY, bkgX, bkgY, flags,
//   refId), the LINK records in order (id, flags, lastSpeed, paused, the graphics object's name, the target: 0
//   none, 1 its path, 2 gone); then Sekai's simulation (sekai_state.cpp)
// ODEW, version 1: u8 there is a simulation, then the ode world (ode/ode_state.cpp)
// the WORLD object's own record (OBJS) is empty. a start loads the WORLD's FILENAME with no script run; SEKA loads
// the saved .sek where a script's LOAD came later, makes the saved entities with no ode object, ODEW makes the ode
// world and hands every entity its bodies, geoms and joints
#include "engine/engine.h"
#include "engine/game.h"
#include "engine/state/registry.h"
#include "objects/gfx_state.h"
#include "objects/object.h"
#include "objects/world_riwc.h"
#include "sekai/sekai_state.h"
#include "world/sekai_link.h"
#include "world/world.h"
#include "sekai/num.h"

#include <cstdlib>

namespace bloomoo::engine::state {
BLOOMOO_NUM_BEGIN

namespace w = riwc::world;
namespace sk = riwc::sekai;

#ifndef BLOOMOO_X87NAN
// a world made in strict mode is the x87 nan build's (sekai/num.h): its sections are that build's code
namespace x87nan {
void saveSekaX(SaveCtx& c, Writer& wr);
void loadSekaX(LoadCtx& c, Reader& r);
void saveOdewX(SaveCtx& c, Writer& wr);
void loadOdewX(LoadCtx& c, Reader& r);
std::string busyX(Runtime& rt);
}  // namespace x87nan
#define BLOOMOO_X87_GO(f, ...) \
    if (riwc::sekaiX87()) return x87nan::f(__VA_ARGS__)
// its nans are the host's: written as the x87's (engine/x87nan.h)
constexpr bool kHostNans = true;
#else
#define BLOOMOO_X87_GO(f, ...)
// its nans are the x87's already
constexpr bool kHostNans = false;
#endif

namespace {

const char* const kScratch = "w3 ode";

// a refusal of the parts below as the context's
bool pass(Ctx& c, const Refusal& why) {
    if (!why) return true;
    if (why.kind == Refusal::NotSerialized) c.notSerialized(why.text);
    else c.why.set(why.kind, why.text);
    return false;
}

sk::World* sekaiOf(const w::CMC_World* cw) {
    const sk::ISekai* s = w::linkedSekaiOf(cw->sekai());
    return s ? s->world : nullptr;
}

void saveSeka(SaveCtx& c, Writer& wr) {
    BLOOMOO_X87_GO(saveSekaX, c, wr);
    // sekai and world compute on the host's floats: their nans written as the x87's (engine/x87nan.h)
    const bool was = wr.x87nan;
    wr.x87nan = kHostNans;
    struct Back { Writer& w; bool v; ~Back() { w.x87nan = v; } } back{wr, was};
    std::vector<std::pair<std::string, const w::CMC_World*>> worlds;
    for (auto& [path, o] : c.index.list)
        if (const w::CMC_World* cw = objects::worldOf(o)) worlds.push_back({path, cw});
    wr.u32((uint32_t)worlds.size());
    for (auto& [path, cw] : worlds) {
        wr.str(path);
        sk::World* sw = sekaiOf(cw);
        if (!sw) return c.notSerialized("a WORLD that is not on Sekai (" + path + ")");
        Writer part;
        part.x87nan = kHostNans;
        Refusal why;
        if (!sk::state::saveWorldPart(part, *sw, why) && !pass(c, why)) return;
        wr.bytes(part.b);
        const w::Camera& cam = cw->camera();
        for (float f : {cam.minX, cam.maxX, cam.minY, cam.maxY, cam.widthX, cam.widthY, cam.refX, cam.refY, cam.offX,
                        cam.offY, cam.bkgX, cam.bkgY})
            wr.f32(f);
        wr.u32(cam.flags);
        wr.u32(cam.refId);
        wr.u32((uint32_t)cw->linkCount());
        for (int i = 0; i < cw->linkCount(); i++) {
            const w::LinkRecord* rec = cw->linkAt(i);
            wr.u32((uint32_t)rec->id);
            wr.u32(rec->flags);
            wr.f32(rec->lastSpeed);
            wr.u8(rec->paused);
            gfx::Drawable* d = objects::linkedDrawable(rec->gfx);
            if (rec->gfx && !d) return c.notSerialized("a LINK record's graphics object nobody holds (" + path + ")");
            putGfx(c, wr, d, "the LINK of " + path);
            bool gone = false;
            objects::Object* o = objects::linkedObject(rec->obj, &gone);
            wr.u8(gone ? 2 : o ? 1 : 0);
            wr.str(o ? c.pathOf(o) : std::string());
        }
    }
    Refusal why;
    if (!sk::state::saveSim(wr, why)) pass(c, why);
}

void loadSeka(LoadCtx& c, Reader& r) {
    BLOOMOO_X87_GO(loadSekaX, c, r);
    struct Rec {
        std::string path;
        std::vector<uint8_t> part;
        float cam[12];
        uint32_t flags, refId;
        struct Link {
            uint32_t id, flags;
            float lastSpeed;
            uint8_t paused;
            gfx::Drawable* d;
            uint8_t target;
            std::string obj;
        };
        std::vector<Link> links;
    };
    std::vector<Rec> recs;
    const uint32_t n = r.u32();
    for (uint32_t i = 0; i < n && !r.bad && c.ok(); i++) {
        Rec rec;
        rec.path = r.str();
        rec.part = r.bytes();
        for (float& f : rec.cam) f = r.f32();
        rec.flags = r.u32();
        rec.refId = r.u32();
        const uint32_t links = r.u32();
        for (uint32_t k = 0; k < links && !r.bad && c.ok(); k++) {
            Rec::Link l;
            l.id = r.u32();
            l.flags = r.u32();
            l.lastSpeed = r.f32();
            l.paused = r.u8();
            l.d = getGfx(c, r);
            l.target = r.u8();
            l.obj = r.str();
            rec.links.push_back(std::move(l));
        }
        recs.push_back(std::move(rec));
    }
    if (r.bad || !c.ok()) return;
    // every WORLD of the started scene is one of the state's
    size_t started = 0;
    for (auto& [path, o] : c.index.list)
        if (objects::worldOf(o)) started++;
    if (started != recs.size()) {
        c.why.set(Refusal::GameChanged, "the WORLD objects of this state are not the scene's");
        return;
    }
    // the world whose .sek the simulation is of loads last: a Load makes the simulation anew
    for (int owner = 0; owner < 2 && c.ok(); owner++) {
        for (Rec& rec : recs) {
            if ((sk::state::worldPartOwnsSim(Reader(rec.part)) ? 1 : 0) != owner) continue;
            auto* cw = const_cast<w::CMC_World*>(objects::worldOf(c.object(rec.path)));
            sk::World* sw = cw ? sekaiOf(cw) : nullptr;
            if (!sw) {
                c.why.set(Refusal::GameChanged, "this state names the WORLD " + rec.path + ", which the game no longer has");
                return;
            }
            Reader part(rec.part);
            Refusal why;
            if (!sk::state::loadWorldPart(part, *sw, why) && !pass(c, why)) return;
            if (!part.done()) {
                c.why.set(Refusal::Corrupt, "the state is cut short");
                return;
            }
            auto& cam = const_cast<w::Camera&>(cw->camera());
            float* const fields[12] = {&cam.minX, &cam.maxX, &cam.minY, &cam.maxY, &cam.widthX, &cam.widthY,
                                       &cam.refX, &cam.refY, &cam.offX, &cam.offY, &cam.bkgX, &cam.bkgY};
            for (int k = 0; k < 12; k++) *fields[k] = rec.cam[k];
            cam.flags = rec.flags;
            cam.refId = rec.refId;
            // LINK comes from scripts: the start made none
            if (cw->linkCount() != 0) {
                c.notSerialized("LINK records the start makes (" + rec.path + ")");
                return;
            }
            for (const Rec::Link& l : rec.links) {
                objects::Object* o = l.target == 1 ? c.object(l.obj) : nullptr;
                if (!c.ok()) return;
                cw->link(l.id, objects::linkGraphics(l.d), l.target ? objects::linkTarget(o) : nullptr, l.flags);
                w::LinkRecord* made = cw->linkAt(cw->linkCount() - 1);
                made->lastSpeed = l.lastSpeed;
                made->paused = l.paused;
            }
        }
    }
    auto pending = std::make_shared<sk::state::Pending>();
    Refusal why;
    if (!sk::state::loadSim(r, *pending, why) && !pass(c, why)) return;
    c.scratch[kScratch] = pending;
}

void saveOdew(SaveCtx& c, Writer& wr) {
    BLOOMOO_X87_GO(saveOdewX, c, wr);
    // ode computes on the host's floats: its nans written as the x87's (engine/x87nan.h)
    const bool was = wr.x87nan;
    wr.x87nan = kHostNans;
    struct Back { Writer& w; bool v; ~Back() { w.x87nan = v; } } back{wr, was};
    const bool sim = sk::g().objects && sk::g().simInit;
    wr.flag(sim);
    if (!sim) return;
    std::string why;
    if (!riwc::ode::state::saveWorld(wr, sk::state::odeWorld(), sk::state::odeSpace(), sk::state::odeSaveHooks(), why))
        c.notSerialized(why);
}

void loadOdew(LoadCtx& c, Reader& r) {
    BLOOMOO_X87_GO(loadOdewX, c, r);
    const bool sim = r.flag();
    auto it = c.scratch.find(kScratch);
    auto* pending = it == c.scratch.end() ? nullptr : static_cast<sk::state::Pending*>(it->second.get());
    if (!pending || pending->sim != sim) {
        c.why.set(Refusal::Corrupt, "this state's ode world and its Sekai do not go together");
        return;
    }
    if (!sim) return;
    riwc::ode::state::LoadHooks hooks = sk::state::odeLoadHooks();
    // the measurement of a cold cache against the saved warm one
    hooks.coldCaches = std::getenv("BLOOMOO_STATE_COLDCACHE") != nullptr;
    riwc::ode::state::Tables t;
    std::string text;
    if (!riwc::ode::state::loadWorld(r, sk::state::odeWorld(), sk::state::odeSpace(), hooks, t, text)) {
        c.why.set(Refusal::Corrupt, text);
        return;
    }
    Refusal why;
    if (!sk::state::linkSim(*pending, t, why)) pass(c, why);
}

std::string busy(Runtime& rt) {
    BLOOMOO_X87_GO(busyX, rt);
    if (objects::worldBeingMade()) return "a WORLD is being made";
    return sk::state::busy();
}

}  // namespace

#ifdef BLOOMOO_X87NAN
void saveSekaX(SaveCtx& c, Writer& wr) { saveSeka(c, wr); }
void loadSekaX(LoadCtx& c, Reader& r) { loadSeka(c, r); }
void saveOdewX(SaveCtx& c, Writer& wr) { saveOdew(c, wr); }
void loadOdewX(LoadCtx& c, Reader& r) { loadOdew(c, r); }
std::string busyX(Runtime& rt) { return busy(rt); }
#endif

void registerWorldState(Registry& reg) {
    SectionIo s;
    s.tag = tagOf("SEKA");
    s.version = sk::state::kVersion;
    s.save = saveSeka;
    s.load = loadSeka;
    reg.section(std::move(s));
    SectionIo o;
    o.tag = tagOf("ODEW");
    o.version = riwc::ode::state::kWorldVersion;
    o.save = saveOdew;
    o.load = loadOdew;
    reg.section(std::move(o));
    reg.quiet("riwc", busy);
    reg.quiet("ric", busy);
}

BLOOMOO_NUM_END
}  // namespace bloomoo::engine::state

namespace bloomoo::objects {
BLOOMOO_NUM_BEGIN

#ifndef BLOOMOO_X87NAN
namespace x87nan {
void tracePhysWorld();
}
#endif

void tracePhysWorld() {
    BLOOMOO_X87_GO(tracePhysWorld);
    static const bool full = [] {
        const char* v = std::getenv("BLOOMOO_TRACEPHYS");
        return v && (v[0] == '2' || v[0] == '3');
    }();
    dllTrace("phys", riwc::sekai::state::traceLine(full));
}

BLOOMOO_NUM_END
}  // namespace bloomoo::objects
