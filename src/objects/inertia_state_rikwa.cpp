// rikwa's INERTIA object and its newton world in a save state (inertia_rikwa.cpp, newton_state_rikwa.cpp).
// a started scene has an empty world: every body, joint and contact came from script calls, so the load makes them
// from the state, in the stored order, and never through the script methods (slot order, ring order and the floats'
// precision are history).
//
// OBJS INERTIA, version 1: the clock's last reading (FUN_10014610's timer), the elapsed time, the step accumulator
// NEWT, version 1 (optional: only rikwa has one): u32 worlds, then per INERTIA object
//   str path
//   u32 length + the world (newton_state_rikwa.cpp, kWorldStateVersion)
//   u32 bodies, each in the list's order: id (the script's, -1 none), the linked object's path, the linked graphics'
//     id, link flags, the position's copy x y, its newton body's slot
//   u32 walls, each u32 floats + the floats (the debug overlay's)
// GAME inertia_rikwa, version 1: DAT_1002877c, the "this pass's tick stepped" byte, a global no scene resets
#include "objects/gfx_state.h"
#include "objects/inertia_rikwa.h"
#include "objects/newton_state_rikwa.h"
#include "objects/object_state.h"

#include <unordered_map>

namespace bloomoo::engine::state {

namespace {

using objects::InertiaBody;
using objects::InertiaParts;
namespace newton = objects::newton;

constexpr uint32_t kNewt = tagOf("NEWT");

void saveObject(SaveCtx&, Writer& w, const objects::Object& o) {
    InertiaParts p;
    objects::inertiaParts(const_cast<objects::Object*>(&o), p);
    w.u32(*p.last);
    w.f32(*p.elapsed);
    w.f32(*p.remainder);
}

void loadObject(LoadCtx&, Reader& r, objects::Object& o) {
    InertiaParts p;
    objects::inertiaParts(&o, p);
    *p.last = r.u32();
    *p.elapsed = r.f32();
    *p.remainder = r.f32();
}

void saveWorlds(SaveCtx& c, Writer& w) {
    Writer body;
    uint32_t count = 0;
    for (auto& [path, o] : c.index.list) {
        InertiaParts p;
        if (!objects::inertiaParts(o, p)) continue;
        count++;
        body.str(path);
        std::unordered_map<const void*, int32_t> index;
        for (size_t i = 0; i < p.bodies->size(); i++) index[(*p.bodies)[i].get()] = (int32_t)i;
        Writer world;
        std::string why = newton::saveWorld(world, *p.world, [&](const void* user) {
            auto it = index.find(user);
            return it == index.end() ? -1 : it->second;
        });
        if (!why.empty()) c.notSerialized(why + " (" + path + ")");
        body.bytes(world.b);
        // the id table is the bodies' ids and nothing else
        size_t listed = 0;
        for (const InertiaBody* b : *p.table) listed += b != nullptr;
        body.u32((uint32_t)p.bodies->size());
        for (auto& b : *p.bodies) {
            const std::string who = path + " body " + std::to_string(b->id);
            if (b->id >= 0) {
                listed--;
                if ((size_t)b->id >= p.table->size() || (*p.table)[(size_t)b->id] != b.get()) c.notSerialized("an INERTIA id table out of its bodies (" + who + ")");
            }
            if (!b->n || b->n->user != b.get()) c.notSerialized("an INERTIA body with no newton body (" + who + ")");
            body.i32(b->id);
            // a linked object that is gone would be called at the next transform: no state of that
            if (b->obj && !c.index.paths.count(b->obj)) {
                c.notSerialized("an INERTIA body linked to an object that is gone (" + who + ")");
                body.str("?");
                body.str("?");
            } else {
                body.str(c.pathOf(b->obj));
                putGfx(c, body, b->gfx, who);
            }
            body.i32(b->linkFlags);
            body.f32(b->posX);
            body.f32(b->posY);
            body.i32(b->n ? b->n->slot : -1);
        }
        if (listed != 0) c.notSerialized("an INERTIA id table out of its bodies (" + path + ")");
        body.u32((uint32_t)p.walls->size());
        for (auto& wall : *p.walls) {
            body.u32((uint32_t)wall.size());
            for (float f : wall) body.f32(f);
        }
    }
    w.u32(count);
    w.raw(body.b.data(), body.b.size());
}

void loadWorlds(LoadCtx& c, Reader& r) {
    size_t have = 0;
    for (auto& [path, o] : c.index.list) {
        InertiaParts p;
        have += objects::inertiaParts(o, p);
    }
    const uint32_t count = r.u32();
    for (uint32_t i = 0; i < count && !r.bad; i++) {
        const std::string path = r.str();
        const std::vector<uint8_t> bytes = r.bytes();
        if (r.bad) return;
        InertiaParts p;
        if (!objects::inertiaParts(c.object(path), p)) {
            if (!c.why) c.why.set(Refusal::GameChanged, "this state has " + path + " as INERTIA, which it no longer is");
            return;
        }
        struct Link {
            std::string obj;
            int32_t slot;
        };
        p.bodies->clear();
        p.table->assign(p.table->size(), nullptr);
        Reader world(bytes);
        const uint32_t bodies = r.u32();
        std::vector<Link> links;
        for (uint32_t k = 0; k < bodies && !r.bad; k++) {
            auto b = std::make_unique<InertiaBody>();
            b->id = r.i32();
            Link l;
            l.obj = r.str();
            b->gfx = getGfx(c, r);
            b->linkFlags = r.i32();
            b->posX = r.f32();
            b->posY = r.f32();
            l.slot = r.i32();
            if (r.bad || c.why) return;
            b->obj = c.object(l.obj);
            if (b->id >= (int)p.table->size() || (b->id >= 0 && (*p.table)[(size_t)b->id])) {
                c.why.set(Refusal::Corrupt, "the state is damaged: an INERTIA id twice (" + path + ")");
                return;
            }
            if (b->id >= 0) (*p.table)[(size_t)b->id] = b.get();
            links.push_back(std::move(l));
            p.bodies->push_back(std::move(b));
        }
        std::string why = newton::loadWorld(world, *p.world, [&](int32_t at) -> void* {
            return at >= 0 && (size_t)at < p.bodies->size() ? (*p.bodies)[(size_t)at].get() : nullptr;
        });
        if (why.empty() && !world.done()) why = "the state is cut short: the physics";
        if (!why.empty()) {
            if (why.rfind("the state is cut short", 0) == 0) c.why.set(Refusal::Corrupt, why + " (" + path + ")");
            else c.notSerialized(why + " (" + path + ")");
            return;
        }
        for (size_t k = 0; k < p.bodies->size(); k++) {
            InertiaBody& b = *(*p.bodies)[k];
            b.n = newton::bodyAtSlot(*p.world, links[k].slot);
            if (!b.n || b.n->user != &b) {
                c.why.set(Refusal::Corrupt, "the state is damaged: an INERTIA body with no newton body (" + path + ")");
                return;
            }
        }
        p.walls->clear();
        for (uint32_t k = 0, walls = r.u32(); k < walls && !r.bad; k++) {
            std::vector<float> wall;
            const uint32_t n = r.u32();
            if (!r.need((size_t)n * 4)) return;
            for (uint32_t f = 0; f < n; f++) wall.push_back(r.f32());
            p.walls->push_back(std::move(wall));
        }
    }
    if (!r.bad && count != have) c.why.set(Refusal::Corrupt, "the state is damaged: its NEWT part is not of the scene's INERTIA objects");
}

}

void registerInertiaStateRikwa(Registry& reg) {
    TypeIo t;
    t.name = "INERTIA";
    t.version = 1;
    t.section = kObjs;
    t.save = saveObject;
    t.load = loadObject;
    reg.addType(std::type_index(objects::inertiaClass()), std::move(t));

    SectionIo s;
    s.tag = kNewt;
    s.version = newton::kWorldStateVersion;
    s.optional = true;
    s.save = saveWorlds;
    s.load = loadWorlds;
    reg.section(std::move(s));

    GameIo g;
    g.name = "inertia_rikwa";
    g.game = "rikwa";
    g.version = 1;
    g.save = [](SaveCtx&, Writer& w) { w.flag(objects::inertiaStepped()); };
    g.load = [](LoadCtx& c, Reader& r) {
        objects::inertiaStepped() = r.flag();
        // NEWT is optional for the games that have no physics; rikwa's state has it
        if (!c.file || !c.file->find(kNewt)) c.why.set(Refusal::Corrupt, "the state is cut short: no NEWT part");
    };
    reg.game(std::move(g));

    // a save point of rikwa: no step under way, nothing waiting for a step's end
    reg.quiet("rikwa", [](Runtime& rt) {
        ObjectIndex ix;
        ix.build(rt);
        for (auto& [path, o] : ix.list) {
            InertiaParts p;
            if (!objects::inertiaParts(o, p)) continue;
            if (std::string why = newton::worldBusy(*p.world); !why.empty()) return why;
        }
        return std::string();
    });
}

}
