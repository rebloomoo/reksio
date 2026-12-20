#include "platform/debugmenu.h"

#include "engine/engine.h"
#include "gfx/canvas.h"
#include "objects/animo.h"
#include "objects/container.h"
#include "objects/object.h"
#include "script/interp.h"

#include <cstdio>

namespace bloomoo::platform {

const char* const kDebugMenuNothing = "no actions here";

objects::Animo* debugAnimoAt(engine::Engine& rt, int x, int y, bool withHidden) {
    const gfx::Canvas& cv = rt.canvas();
    const gfx::Drawable* cursor = cv.cursorAt(rt.input().mouseX(), rt.input().mouseY());
    objects::Animo* best = nullptr;
    int bestPrio = 0;
    for (auto& it : cv.items()) {
        auto* a = dynamic_cast<objects::Animo*>(it.d);
        if (!a || it.d == cursor || a->name() == "CURSOR") continue;
        if (!it.d->isVisible() && !withHidden) continue;
        if (!it.d->boundingBox().contains(x, y)) continue;
        // (a frame still decoding in the background is decoded here for its pixel: one click, unlike the overlay's
        // every frame)
        if (it.d->hasAlpha() && it.d->alphaAt(x, y) == 0) continue;
        if (!best || bestPrio <= it.priority) best = a, bestPrio = it.priority;
    }
    // a player of its own making (CMC_Animo::load's freshPlayer) is drawn for the scene's ANIMO of its name
    if (best && best->container())
        if (auto* o = dynamic_cast<objects::Animo*>(best->container()->getObject(best->name())); o && o != best && o->player() == best)
            best = o;
    return best;
}

bool debugSetShown(engine::Engine& rt, objects::Animo* a, bool show) {
    bool there = false;
    for (auto& it : rt.canvas().items()) there = there || it.d == static_cast<gfx::Drawable*>(a);
    if (!a || !there) return false;
    script::Ctx ctx;
    ctx.cont = a->container();
    script::Args args;
    objects::runMethod(*a, ctx, show ? "SHOW" : "HIDE", args);
    std::fprintf(stderr, "debug menu: %s %s, visible %d\n", show ? "show" : "hide", a->name().c_str(), a->isVisible() ? 1 : 0);
    return true;
}

bool rightClickIsGame(engine::Engine& rt, const std::string& game, const std::string& scene, int x, int y) {
    if (game != "rikn" || scene != "MAPA") return false;
    const objects::Animo* a = debugAnimoAt(rt, x, y, false);
    return a && (a->name() == "ANNARROWA" || a->name() == "ANNARROWB" || a->name() == "ANNARROWC");
}

DebugMenu::DebugMenu(engine::Engine& rt) : rt_(rt) {
    // the first builder: hide or show on an ANIMO
    builders_.push_back([](engine::Engine& r, objects::Animo* a, std::vector<MenuEntry>& out) {
        if (!a) return;
        const bool shown = a->isVisible();
        out.push_back({shown ? "hide" : "show", true, [&r, a, shown] { debugSetShown(r, a, !shown); }});
    });
    menu.entriesAt = [this](int x, int y) {
        target_ = debugAnimoAt(rt_, x, y, withHidden);
        std::vector<MenuEntry> rows;
        for (auto& b : builders_) b(rt_, target_, rows);
        if (rows.empty()) rows.push_back({kDebugMenuNothing, false, nullptr});
        return rows;
    };
}

}
