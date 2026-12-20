// CMC_Database in a save state (engine/state/registry.h). its NAME_CURSOR structure is an object of the tree with
// a record of its own (structure_state.cpp); the fields it shares with a row are linked there
#include "objects/database.h"
#include "objects/structure_state.h"

namespace bloomoo::engine::state {

using objects::Database;
using objects::Structure;

template <>
struct StateIo<Database> {
    // version 1: +0x48 MODEL (told from the start's), +0x58 the model and +0x60 the cursor structure as paths, +0x5c
    // the cursor, +0x64 the rows: per row its name, +0x4c, +0x4d, CMC_Object's part as a text, then its fields, each
    // a name and the field
    static void save(SaveCtx& c, Writer& w, const Database& o) {
        w.str(o.modelName);
        w.str(c.pathOf(o.model));
        w.str(c.pathOf(o.cursorStruct));
        w.i32(o.cursor);
        w.u32((uint32_t)o.rows.size());
        for (auto& row : o.rows) {
            w.str(row->name());
            w.flag(row->toIni);
            w.flag(row->netNotify);
            w.str(StateIo<objects::Object>::text(c, *row));
            w.u32((uint32_t)row->fields.size());
            for (auto& f : row->fields) {
                w.str(f.name);
                saveField(c, w, *f.var);
            }
            // a row is a clone with fields of its own: nothing maps one
            if (row->mapped || row->dangling) c.notSerialized("a database row that shares its fields (" + c.pathOf(&o) + ")");
        }
    }

    static void load(LoadCtx& c, Reader& r, Database& o) {
        std::string modelName = r.str(), model = r.str(), cursorStruct = r.str();
        int32_t cursor = r.i32();
        std::vector<std::unique_ptr<Structure>> rows;
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            // a row as load, ADD and INSERTAT make it: a structure of the database's container, in no table
            auto row = std::make_unique<Structure>(o.container(), r.str());
            row->toIni = r.flag();
            row->netNotify = r.flag();
            c.sameAsStart("a row of " + c.pathOf(&o) + " as scripts changed the object itself", r.str(), StateIo<objects::Object>::text(c, *row));
            for (uint32_t k = 0, fields = r.u32(); k < fields && !r.bad; k++) {
                std::string name = r.str();
                row->fields.push_back({name, loadField(c, r, o.container(), name, nullptr)});
            }
            rows.push_back(std::move(row));
        }
        if (r.bad) return;
        if (modelName != o.modelName) {
            c.why.set(Refusal::GameChanged, "this state has " + c.pathOf(&o) + " with another model than the game");
            return;
        }
        o.model = dynamic_cast<Structure*>(c.object(model));
        o.cursorStruct = dynamic_cast<Structure*>(c.object(cursorStruct));
        o.cursor = cursor;
        o.rows = std::move(rows);
    }
};

void registerDatabaseState(Registry& reg) { reg.type<Database>("DATABASE", 1, kVars); }

}
