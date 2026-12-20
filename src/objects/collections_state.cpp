// CMC_Array, CMC_MultiArray and CMC_Groupped in a save state (engine/state/registry.h)
#include "objects/collections.h"
#include "objects/container.h"
#include "objects/object_state.h"

namespace bloomoo::engine::state {

using objects::Array;
using objects::Group;
using objects::MultiArray;

template <>
struct StateIo<Array> {
    // version 1: +0x4c the marker, +0x50 SENDONCHANGE, +0x48 the elements as Values, each of its own type
    static void save(SaveCtx& c, Writer& w, const Array& o) {
        w.i32(o.marker);
        w.flag(o.sendOnChange);
        w.u32((uint32_t)o.items.size());
        for (auto& v : o.items) putValue(c, w, v);
    }
    static void load(LoadCtx& c, Reader& r, Array& o) {
        int32_t marker = r.i32();
        bool sendOnChange = r.flag();
        std::vector<script::Value> items;
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) items.push_back(getValue(c, r));
        if (r.bad) return;
        o.marker = marker;
        o.sendOnChange = sendOnChange;
        o.items = std::move(items);
        // the list block (collections_block.cpp) is not in the state: a fresh one for the restored elements
        o.blk.count = (size_t)-1;
    }
};

template <>
struct StateIo<MultiArray> {
    // version 1: +0x4c DIMENSIONS (told from the start's), whether +0x54 is there and its sizes, +0x48 the cell
    // count, whether +0x50 is there and its set cells: the index and the Value
    static void save(SaveCtx& c, Writer& w, const MultiArray& o) {
        w.i32(o.dimensions);
        w.flag(o.hasSizes);
        w.u32((uint32_t)o.sizes.size());
        for (int s : o.sizes) w.i32(s);
        w.i32(o.totalCells);
        w.flag(o.hasTable);
        w.u32((uint32_t)o.cells.size());
        for (auto& [at, v] : o.cells) {
            w.i64(at);
            putValue(c, w, v);
        }
    }
    static void load(LoadCtx& c, Reader& r, MultiArray& o) {
        int32_t dimensions = r.i32();
        bool hasSizes = r.flag();
        std::vector<int> sizes;
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) sizes.push_back(r.i32());
        int32_t totalCells = r.i32();
        bool hasTable = r.flag();
        std::map<long long, script::Value> cells;
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            long long at = r.i64();
            cells[at] = getValue(c, r);
        }
        if (r.bad) return;
        if (dimensions != o.dimensions) {
            c.why.set(Refusal::GameChanged, "this state has " + c.pathOf(&o) + " with other dimensions than the game");
            return;
        }
        o.hasSizes = hasSizes;
        o.sizes = std::move(sizes);
        o.totalCells = totalCells;
        o.hasTable = hasTable;
        o.cells = std::move(cells);
    }
};

template <>
struct StateIo<Group> {
    // version 1: +0x4c the marker, +0x48 the members in add order: the name, the container it was found in as a
    // path, and whether it is still that container's object of the name (one deleted since stays as a name)
    static void save(SaveCtx& c, Writer& w, const Group& o) {
        w.i32(o.marker);
        w.u32((uint32_t)o.members.size());
        for (auto& m : o.members) {
            // a container that is no longer in the tree was deleted: the member is as gone as it. no container: a
            // behaviour freed before the group took its pointer (Group::addGone)
            bool lost = !m.where || !c.index.paths.count(m.where);
            w.str(m.name);
            w.str(lost ? std::string("?") : c.pathOf(m.where));
            w.flag(!lost && o.live(m));
        }
    }
    static void load(LoadCtx& c, Reader& r, Group& o) {
        int32_t marker = r.i32();
        std::vector<Group::Member> members;
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            Group::Member m;
            m.name = r.str();
            std::string where = r.str();
            bool live = r.flag();
            m.where = where == "?" ? nullptr : dynamic_cast<objects::Container*>(c.object(where));
            // a member that is gone is no object's address: live() answers null for it as before
            m.obj = live && m.where ? m.where->getObject(m.name) : nullptr;
            if (live && !m.obj) c.why.set(Refusal::GameChanged, "this state names " + where + "/" + m.name + ", which the game no longer has");
            members.push_back(std::move(m));
        }
        if (r.bad) return;
        o.marker = marker;
        o.members = std::move(members);
        o.staleCount = (size_t)-1;
    }
};

void registerCollectionsState(Registry& reg) {
    reg.type<Array>("ARRAY", 1, kVars);
    reg.type<MultiArray>("MULTIARRAY", 1, kVars);
    reg.type<Group>("GROUP", 1, kVars);
}

}
