// riu's CMC_Behaviour::run and CMC_Behaviour_Runner (PIKLIB71.dll, read with rea ghidra). GameProfile::lineInterp
#include <cstdio>

#include "engine/game.h"
#include "objects/behaviour.h"
#include "objects/condition.h"
#include "objects/container.h"
#include "script/interp_riu_risp.h"
#include "script/interp_risp.h"

namespace bloomoo::objects {

using namespace script;

namespace {
int gDepthRiu = 0;

// the tail hop of riu's lines, for a browser's small stack (Behaviour::setHopFrom). PODKOPY's
// BEH_LEVEL_FIELDS_RESTART_LOOP ends with its own RUNC, once per cell of the board, 220 behaviours inside each other
// as in the dll (run 0x1003e4c0, runLine 0x1003e6d0, the runner's run 0x10061ac0 / 0x10040710, runC 0x10040380).
// a RUN / RUNC that is a behaviour's last line has nothing after it in any frame up to the run it came from: the
// line answers the scene's __RETURN__ found and dropped, the lines end, the behaviour's run answers false. from
// hopFrom() on it is kept here, those frames return, and the first run under them that is no landing runs it, at
// the depth it would have had: the same order, the same 400 guard, less stack
struct HopRiu {
    bool pending = false;
    Behaviour* beh = nullptr;
    bool hasParams = false;
    std::vector<std::string> params;
    bool condition = false;
    int depth = 0;
} gHopRiu;
bool gLandingRiu = false;

// CMC_Behaviour_Runner::getParams 0x10040090: each argument's CMC_String::getValue; the text stays as it is when it
// names an object of type 0..4 in the scene (a variable, or a plain CMC_Object), else it goes in quotes
std::vector<std::string> getParamsRiu(Container* scene, const script::Args& a) {
    std::vector<std::string> out;
    for (size_t i = 0; i < a.size(); i++) {
        // the slot as it is (getParameter 0x10061c40), its text
        std::string s = a[i].get().toStr();
        Object* o = sceneGetObjectRiu(scene, s);
        if (!o || o->type() < 0 || o->type() > 4) s = "\"" + s + "\"";
        out.push_back(s);
    }
    return out;
}

Value returnObject(Container* scene) {
    Object* r = sceneGetObjectRiu(scene, "__RETURN__");
    if (!r) return {};
    Value v = r->value();
    if (r->isVariable()) v.var = r;
    else v.obj = r;
    return v;
}
}

// CMC_Behaviour::run 0x1003e4c0: with a condition object (+0x50, resolveCondition) and the test asked for, its
// valid(true) (vt 0x60) must answer 1; then the lines. no enabled flag (riu's runner has no ENABLE / DISABLE)
bool Behaviour::runRiu(Object* source, const std::vector<std::string>* params, bool checkCondition) {
    // a run the hop lands leaves what its own last line keeps to the loop that landed it
    const bool landing = gLandingRiu;
    gLandingRiu = false;
    if (guardsOn() && gDepthRiu > 400) {
        std::fprintf(stderr, "behaviour recursion too deep at %s\n", name_.c_str());
        return false;
    }
    struct Depth {
        Depth() { gDepthRiu++; }
        ~Depth() { gDepthRiu--; }
    } depth;
    if (checkCondition && condResolved_)
        if (Object* c = container_ ? sceneGetObjectRiu(container_, condition) : nullptr) {
            if (auto* bc = dynamic_cast<BasicCondition*>(c)) {
                if (!bc->valid(true)) return false;
            } else if (strictMode()) {
                strictCrash("CMC_Behaviour::run 0x1003e4fc (vt 0x60 of a non condition)");
            }
        }
    if (auto* r = engine::game().lineInterpRisp) return r->behaviourRun(*this, source, params);
    const bool broke = runLinesRiu(*this, source, riuLines_, params);
    if (!landing) {
        const int here = gDepthRiu;
        while (gHopRiu.pending) {
            HopRiu h = std::move(gHopRiu);
            gHopRiu = HopRiu{};
            gDepthRiu = h.depth;
            gLandingRiu = true;
            h.beh->run(nullptr, h.hasParams ? &h.params : nullptr, h.condition);
            gLandingRiu = false;
            gDepthRiu = here;
        }
    }
    return broke;
}

// CMC_Behaviour_Runner::run(int) 0x10040710: RUN 1, RUNC 2, RUNLOOPED 3
Value Behaviour::callRiu(Ctx& ctx, const std::string& m, script::Args& a, bool& done) {
    Container* scene = ctx.cont;
    if (auto* r = engine::game().lineInterpRisp) {
        done = true;
        return r->behaviourCall(*this, m, a);
    }
    if (m == "RUN" || m == "RUNC") {
        // run 0x100402b0 / runC 0x10040380: getParams (null without an argument vector), run(null, params, RUNC),
        // then the scene's __RETURN__. what the run answers (a BREAK's true) goes nowhere
        done = true;
        const bool tail = ctx.tail;
        ctx.tail = false;
        std::vector<std::string> params = getParamsRiu(scene, a);
        if (tail && gDepthRiu >= hopFrom()) {
            gHopRiu.pending = true;
            gHopRiu.beh = this;
            gHopRiu.hasParams = !a.empty();
            gHopRiu.params = std::move(params);
            gHopRiu.condition = m == "RUNC";
            gHopRiu.depth = gDepthRiu;
            return {};
        }
        run(nullptr, a.empty() ? nullptr : &params, m == "RUNC");
        return returnObject(scene);
    }
    if (m == "RUNLOOPED") {
        // runLooped 0x10040450: from getParameterInteger(0), to from + getParameterInteger(1), step
        // getParameterInteger(2) when there are three or more (else 1). the params: the counter's text first,
        // then every argument from the third on as its CMC_String::getValue, unquoted. each round
        // run(null, params, true); a true ends the loop. answers the scene's __RETURN__
        done = true;
        if (a.size() < 2) {
            if (strictMode()) strictCrash("CMC_Behaviour_Runner::runLooped 0x10040482 (under two arguments)");
            return {};
        }
        int from = a[0].toInt(), to = from + a[1].toInt(), step = a.size() > 2 ? a[2].toInt() : 1;
        std::vector<std::string> params(1);
        for (size_t i = 2; i < a.size(); i++) params.push_back(a[i].toStr());
        int spin = 0;
        for (int i = from; i < to; i = addWrap(i, step)) {
            params[0] = std::to_string(i);
            if (run(nullptr, &params, true)) break;
            // no step test in the dll (riu 0x10040450; risp has no runLooped): a step of 0 or below runs until the body breaks. guarded: a million
            // rounds that do not count up end it
            if (step <= 0 && ++spin > 1000000 && guardsOn()) break;
        }
        return returnObject(scene);
    }
    return {};
}

}
