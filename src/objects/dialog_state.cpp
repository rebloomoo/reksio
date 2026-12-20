// DIALOG and CANVAS_OBSERVER in a save state (engine/state/registry.h).
//
// DIALOG, version 1: CXDialog +0x20 the background, +0x30 the graphics and +0x2c the buttons, object names in ADD
// order. what SETBACKGROUND and ADD did to the canvas priorities is the canvas's.
// CANVAS_OBSERVER, version 1: CRefreshScreen +0x188 (ENABLENOTIFY), the one flag its runner writes; it is the
// screen's, so every observer writes the same byte. the notifier list (+0x180) is the ctors' order
#include "engine/runtime.h"
#include "objects/canvasobserver.h"
#include "objects/dialog.h"
#include "objects/object_state.h"

namespace bloomoo::engine::state {

template <>
struct StateIo<objects::Dialog> {
    static void names(Writer& w, const std::vector<std::string>& v) {
        w.u32((uint32_t)v.size());
        for (auto& s : v) w.str(s);
    }
    static std::vector<std::string> names(Reader& r) {
        std::vector<std::string> v;
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) v.push_back(r.str());
        return v;
    }
    static void save(SaveCtx&, Writer& w, const objects::Dialog& o) {
        w.str(o.background);
        names(w, o.graphics);
        names(w, o.buttons);
    }
    static void load(LoadCtx&, Reader& r, objects::Dialog& o) {
        o.background = r.str();
        o.graphics = names(r);
        o.buttons = names(r);
    }
};

template <>
struct StateIo<objects::CanvasObserver> {
    static void save(SaveCtx& c, Writer& w, const objects::CanvasObserver&) { w.flag(c.rt.canvas().notify); }
    static void load(LoadCtx& c, Reader& r, objects::CanvasObserver&) { c.rt.canvas().notify = r.flag(); }
};

void registerDialogState(Registry& reg) {
    reg.type<objects::Dialog>("DIALOG", 1, kObjs);
    reg.type<objects::CanvasObserver>("CANVAS_OBSERVER", 1, kObjs);
}

}
