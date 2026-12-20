// CMC_Integer / CMC_String / CMC_Bool / CMC_Double in a save state (engine/state/registry.h): the pattern every
// object type follows. the block holds what a script can have changed since the start
#include "objects/variable_state.h"

#include "objects/container.h"

namespace bloomoo::engine::state {

using objects::Variable;

// version 1: the value (+0x50) and the default (INTEGER +0x54, STRING +0x60, ...) as Values, the TOINI and
// NETNOTIFY bytes (+0x4c, +0x4d), then what CMC_Integer::setValue and CMC_Double::setValue leave on a BOOL: the
// bytes +0x52, +0x53 and the four past the object
void StateIo<Variable>::save(SaveCtx& c, Writer& w, const Variable& o) {
    putValue(c, w, o.v_);
    putValue(c, w, o.def_);
    w.flag(o.toIni);
    w.flag(o.netNotify);
    w.u16(o.boolPad_);
    w.u32(o.boolPast_);
}

void StateIo<Variable>::load(LoadCtx& c, Reader& r, Variable& o) {
    script::Value v = getValue(c, r), def = getValue(c, r);
    bool toIni = r.flag(), netNotify = r.flag();
    uint16_t pad = r.u16();
    uint32_t past = r.u32();
    if (r.bad) return;
    // the type is the class the cnv made: INTEGER stays INTEGER
    if (v.type != o.v_.type) {
        // changed scripts made it another kind: it stays as they made it
        if (c.dataChanged) {
            r.at = r.size;
            return;
        }
        c.why.set(Refusal::GameChanged, "this state has " + c.pathOf(&o) + " as another kind of variable than the game");
        return;
    }
    // no signal: ONCHANGED and ONBRUTALCHANGED ran when the script set it
    o.v_ = std::move(v);
    o.def_ = std::move(def);
    o.toIni = toIni;
    o.netNotify = netNotify;
    o.boolPad_ = pad;
    o.boolPast_ = past;
}

void registerVariableState(Registry& reg) { reg.type<Variable>("VARIABLE", 1, kVars); }

// INIV, version 1, optional: the ini as Variable::init reads it, a line per TOINI variable: its path, the section
// (its container's name), the key (its own) and the file's text for it at the save. a record only: the ini is in
// the save folder, which no state rolls back, so a load reads nothing from this and the value is the state's
void registerIniViewState(Registry& reg) {
    SectionIo s;
    s.tag = tagOf("INIV");
    s.optional = true;
    s.save = [](SaveCtx& c, Writer& w) {
        Writer body;
        uint32_t count = 0;
        for (auto& [path, o] : c.index.list) {
            auto* v = dynamic_cast<const Variable*>(o);
            if (!v || !v->toIni) continue;
            std::string section = v->container() ? v->container()->name() : std::string();
            body.str(path);
            body.str(section);
            body.str(v->name());
            body.str(objects::iniGet(section, v->name()));
            count++;
        }
        w.u32(count);
        w.raw(body.b.data(), body.b.size());
    };
    s.load = [](LoadCtx&, Reader& r) {
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++)
            for (int k = 0; k < 4; k++) r.str();
    };
    reg.section(std::move(s));
}

}
