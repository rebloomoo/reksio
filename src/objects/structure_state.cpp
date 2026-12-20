// CMC_Structure in a save state (engine/state/registry.h), and what links the loaded records to each other: the
// fields a structure shares with a database row (CMC_Structure::map) and the values read from a field
#include "objects/structure_state.h"

#include "objects/queue.h"

#include "objects/collections.h"

#include "objects/database.h"
#include <cstdlib>

namespace bloomoo::engine::state {

using objects::Database;
using objects::Structure;
using objects::Variable;

namespace {
// every field variable of the tree with its place: the rows first, then the structures with fields of their own,
// then the mapped ones (a cursor whose row is gone keeps the row's variables)
std::unordered_map<const objects::Object*, std::string> fieldPlaces(Ctx& c) {
    std::unordered_map<const objects::Object*, std::string> at;
    for (auto& [path, o] : c.index.list)
        if (auto* db = dynamic_cast<const Database*>(o))
            for (size_t row = 0; row < db->rows.size(); row++)
                for (size_t i = 0; i < db->rows[row]->fields.size(); i++)
                    at.insert({db->rows[row]->fields[i].var.get(), path + "|" + std::to_string(row) + "|" + std::to_string(i)});
    for (bool mapped : {false, true})
        for (auto& [path, o] : c.index.list)
            if (auto* st = dynamic_cast<const Structure*>(o); st && st->mapped == mapped)
                for (size_t i = 0; i < st->fields.size(); i++) at.insert({st->fields[i].var.get(), path + "|" + std::to_string(i)});
    return at;
}

// the number after the last '|' of ref, which loses it; -1 for none
long lastIndex(std::string& ref) {
    size_t bar = ref.rfind('|');
    if (bar == std::string::npos || bar + 1 == ref.size() || ref.find_first_not_of("0123456789", bar + 1) != std::string::npos) return -1;
    long n = std::strtol(ref.c_str() + bar + 1, nullptr, 10);
    ref.resize(bar);
    return n;
}
}

std::string fieldRef(Ctx& c, const objects::Object* v) {
    auto at = fieldPlaces(c);
    auto it = at.find(v);
    return it == at.end() ? std::string() : it->second;
}

std::shared_ptr<Variable> fieldAt(Ctx& c, const std::string& ref) {
    std::string path = ref;
    long field = lastIndex(path);
    if (field < 0) return nullptr;
    const Structure* st = nullptr;
    if (auto it = c.index.byPath.find(path); it != c.index.byPath.end()) {
        st = dynamic_cast<const Structure*>(it->second);
    } else {
        long row = lastIndex(path);
        auto db = c.index.byPath.find(path);
        if (auto* d = row < 0 || db == c.index.byPath.end() ? nullptr : dynamic_cast<const Database*>(db->second); d && row < (long)d->rows.size())
            st = d->rows[(size_t)row].get();
    }
    return st && field < (long)st->fields.size() ? st->fields[(size_t)field].var : nullptr;
}

void saveField(SaveCtx& c, Writer& w, const Variable& v) {
    w.i32((int32_t)v.vtype());
    w.str(StateIo<objects::Object>::text(c, v));
    StateIo<Variable>::save(c, w, v);
}

std::shared_ptr<Variable> loadField(LoadCtx& c, Reader& r, objects::Container* cont, const std::string& name, std::shared_ptr<Variable> have) {
    script::VType t = (script::VType)r.i32();
    std::string base = r.str();
    if (r.bad || t < script::VType::Int || t > script::VType::Dbl) {
        r.bad = true;
        return have;
    }
    if (!have || have->vtype() != t || have->name() != name) have = std::make_shared<Variable>(cont, name, t);
    c.sameAsStart("the structure field " + name + " as scripts changed the object itself", base, StateIo<objects::Object>::text(c, *have));
    StateIo<Variable>::load(c, r, *have);
    return have;
}

template <>
struct StateIo<Structure> {
    // version 1: +0x54 mapped, whether the mapped rows were deleted, +0x4c, +0x4d, then the fields (+0x50) in order:
    // the name and either the field itself (0) or the place of the variable it shares (1)
    static void save(SaveCtx& c, Writer& w, const Structure& o) {
        w.flag(o.mapped);
        w.flag(o.dangling);
        w.flag(o.toIni);
        w.flag(o.netNotify);
        w.u32((uint32_t)o.fields.size());
        std::string self = c.pathOf(&o) + "|";
        auto at = fieldPlaces(c);
        for (size_t i = 0; i < o.fields.size(); i++) {
            const std::string& place = at[o.fields[i].var.get()];
            w.str(o.fields[i].name);
            if (place == self + std::to_string(i)) {
                w.u8(0);
                saveField(c, w, *o.fields[i].var);
            } else {
                w.u8(1);
                w.str(place);
            }
        }
    }

    static void load(LoadCtx& c, Reader& r, Structure& o) {
        bool mapped = r.flag(), dangling = r.flag(), toIni = r.flag(), netNotify = r.flag();
        std::vector<Structure::Field> fields;
        std::vector<std::pair<size_t, std::string>> shared;
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            std::string name = r.str();
            if (r.u8() == 0) {
                // the start's own variable when it declared this field
                auto have = i < o.fields.size() && !o.mapped ? o.fields[i].var : nullptr;
                fields.push_back({name, loadField(c, r, o.container(), name, std::move(have))});
            } else {
                shared.push_back({i, r.str()});
                fields.push_back({name, nullptr});
            }
        }
        if (r.bad) return;
        o.mapped = mapped;
        o.dangling = dangling;
        o.toIni = toIni;
        o.netNotify = netNotify;
        o.fields = std::move(fields);
        if (shared.empty()) return;
        // the rows are there when every record is loaded
        c.links.push_back([&o, shared](LoadCtx& c) {
            for (auto& [i, ref] : shared)
                if (!(o.fields[i].var = fieldAt(c, ref)))
                    c.why.set(Refusal::Corrupt, "the state is damaged: " + c.pathOf(&o) + " shares a field with " + ref + ", which it does not have");
        });
    }
};

namespace {
// LINK, version 1: no bytes. what the records left for the end, in their order; then every stand-in a value
// got for a field's variable is that variable
void loadLinks(LoadCtx& c, Reader&) {
    for (size_t i = 0; i < c.links.size() && c.ok(); i++) c.links[i](c);
    c.links.clear();
    if (!c.ok() || c.standIns.empty()) return;
    std::unordered_map<const objects::Object*, Variable*> real;
    for (auto& s : c.standIns) {
        auto v = fieldAt(c, s.second);
        if (!v) {
            c.why.set(Refusal::Corrupt, "the state is damaged: a value names " + s.second + ", which it does not have");
            return;
        }
        real[reinterpret_cast<const objects::Object*>(&s.first)] = v.get();
    }
    size_t found = 0;
    auto one = [&](script::Value& x) {
        if (auto it = real.find(x.var); it != real.end()) x.var = it->second, found++;
    };
    auto put = [&](Variable& v) {
        auto [value, def] = StateIo<Variable>::values(v);
        one(*value), one(*def);
    };
    auto at = fieldPlaces(c);
    for (auto& [path, o] : c.index.list) {
        if (auto* v = dynamic_cast<Variable*>(o)) put(*v);
        // (an element ADDTOARRAY put in is the object itself: a field's too)
        else if (auto* arr = dynamic_cast<objects::Array*>(o)) {
            for (auto& x : arr->items) one(x);
        } else if (auto* ma = dynamic_cast<objects::MultiArray*>(o)) {
            for (auto& [k, x] : ma->cells) one(x);
        } else if (auto* q = dynamic_cast<objects::Queue*>(o)) {
            // (w1 types: a FIFO's or LIFO's element that is a field)
            for (auto& x : q->items) one(x);
        } else if (auto* db = dynamic_cast<Database*>(o)) {
            for (auto& row : db->rows)
                for (auto& f : row->fields) put(*f.var);
        } else if (auto* st = dynamic_cast<Structure*>(o)) {
            // a shared one is put through its row
            for (size_t i = 0; i < st->fields.size(); i++)
                if (at[st->fields[i].var.get()] == path + "|" + std::to_string(i)) put(*st->fields[i].var);
        }
    }
    // a value kept by something else would still hold the stand-in
    if (found != c.standIns.size()) c.notSerialized("a value that names a structure field, kept outside a variable, an array or a queue");
    c.standIns.clear();
}
}

void registerStructureState(Registry& reg) { reg.type<Structure>("STRUCTURE", 1, kVars); }

void registerLinkState(Registry& reg) {
    SectionIo s;
    s.tag = tagOf("LINK");
    s.save = [](SaveCtx&, Writer&) {};
    s.load = loadLinks;
    reg.section(std::move(s));
}

}
