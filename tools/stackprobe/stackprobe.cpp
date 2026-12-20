// the page's real measure: cutscenki's cycle of behaviours and a variable's signal, run until the
// browser's stack ends. linked against the game's own core in buildweb.sh --debug
#include "engine/engine.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <emscripten.h>

#include <memory>

using namespace bloomoo;
static objects::Container* scene;

extern "C" {
EMSCRIPTEN_KEEPALIVE int probeDeepest() { return objects::Behaviour::deepest(); }
EMSCRIPTEN_KEEPALIVE int probeFrames() { return objects::Behaviour::deepestFrames(); }
// the warm-up's depth doesn't count for what comes after it
EMSCRIPTEN_KEEPALIVE void probeHopFrom(int depth) {
    objects::Behaviour::setHopFrom(depth);
    objects::Behaviour::resetDeepest();
}
EMSCRIPTEN_KEEPALIVE void probeGo() {
    script::Ctx ctx;
    ctx.cont = scene;
    script::runText("BEHNEXT^RUN()", ctx);
}
}

int main() {
    auto* clk = new engine::ManualClock;
    auto* eng = new engine::Engine(clk);
    scene = new objects::Container(nullptr, "S", objects::TScene);
    auto f = std::make_shared<script::CnvFile>(script::parseCnvLines({
        "OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=0",
        "OBJECT=S", "S:TYPE=STRING",
        "OBJECT=ACT", "ACT:TYPE=STRING", "ACT:ONBRUTALCHANGED={BEHNEXT^RUN();}",
        "OBJECT=BEHNEXT", "BEHNEXT:TYPE=BEHAVIOUR", "BEHNEXT:CODE={I^INC();S^SET(\"X\");@IF(\"I\",\">\",\"-1\",\"B82\",\"\");}",
        "OBJECT=B82", "B82:TYPE=BEHAVIOUR", "B82:CODE={S^SET(\"Y\");S^UPPER();ACT^SET(S);}",
    }));
    eng->initObjects(eng->createObjects(scene, f));
    return 0;
}
