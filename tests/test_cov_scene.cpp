// SCENE / EPISODE / APPLICATION runners, the CMC_Runner base methods and the scene lifecycle
// against the dll
#include "platform/locale.h"
#include <doctest.h>

#include "engine/engine.h"
#include "engine/music.h"
#include "engine/scene.h"
#include "objects/animo.h"
#include "objects/behaviour.h"
#include "objects/button.h"
#include "objects/collections.h"
#include "objects/image.h"
#include "objects/container.h"
#include "objects/timer.h"
#include "objects/variable.h"
#include "objects/vgo.h"
#include "objects/sequence.h"
#include "platform/vfs.h"
#include <filesystem>
#include "audio/pcm.h"

#include <sys/wait.h>
#include <unistd.h>

#include <csignal>
#include <cstdlib>
#include <functional>
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;
using objects::Container;

namespace {

// the system language query goes through corefoundation on mac, which a forked child must not
// call: ask it here, before main and so before any test forks (the answer is cached)
[[maybe_unused]] const bool languagePrimed = (platform::systemLanguageId(), true);

// runs fn in a child with strict mode on; true when it aborted (strictCrash)
bool sceneAbortsInStrictMode(const std::function<void()>& fn) {
    std::fflush(stdout);
    std::fflush(stderr);
    pid_t pid = fork();
    if (pid == 0) {
        std::signal(SIGABRT, SIG_DFL);
        std::freopen("/dev/null", "w", stderr);  // keep the FILE alive: strictCrash still prints to it
        objects::strictMode() = true;
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFSIGNALED(st) && WTERMSIG(st) == SIGABRT;
}

std::shared_ptr<script::CnvFile> cnv(const std::vector<std::string>& lines) {
    return std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
}

// APP > EP1 (A, B, C), EP2 (D); scene files can be given before initialize
struct AppEnv {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    std::unique_ptr<engine::Application> app;
    engine::SceneBase *ep = nullptr, *ep2 = nullptr, *a = nullptr, *b = nullptr, *c = nullptr, *d = nullptr;
    script::Ctx ctx;
    explicit AppEnv(const std::map<std::string, std::vector<std::string>>& files = {}, bool init = true) {
        auto def = script::parseCnvLines({
            "OBJECT=APP", "APP:TYPE=APPLICATION", "APP:EPISODES=EP,EP2", "APP:STARTWITH=EP",
            "OBJECT=EP", "EP:TYPE=EPISODE", "EP:SCENES=A,B,C", "EP:STARTWITH=B",
            "OBJECT=EP2", "EP2:TYPE=EPISODE", "EP2:SCENES=D", "EP2:STARTWITH=D",
            "OBJECT=A", "A:TYPE=SCENE", "OBJECT=B", "B:TYPE=SCENE", "OBJECT=C", "C:TYPE=SCENE",
            "OBJECT=D", "D:TYPE=SCENE",
        });
        app = engine::loadApplication(eng, def);
        ep = app->subs[0];
        ep2 = app->subs[1];
        a = ep->subs[0];
        b = ep->subs[1];
        c = ep->subs[2];
        d = ep2->subs[0];
        for (auto& [name, lines] : files) put(name, lines);
        if (init) app->initialize(nullptr);
    }
    engine::SceneBase* scene(const std::string& n) {
        for (auto* s : {(engine::SceneBase*)app.get(), ep, ep2, a, b, c, d})
            if (s->name() == n) return s;
        return nullptr;
    }
    // the scene's cnv, taken by its next loadCnv
    void put(const std::string& name, const std::vector<std::string>& lines) {
        eng.putPreparsed(scene(name)->cnvPath(), cnv(lines));
    }
    void objects(Container* in, const std::vector<std::string>& lines) { eng.initObjects(eng.createObjects(in, cnv(lines))); }
    script::Value run(Container* in, const std::string& s) {
        ctx.cont = in;
        return script::runText(s, ctx);
    }
    std::string str(Container* in, const std::string& n) { return in->getObject(n)->value().toStr(); }
    int num(Container* in, const std::string& n) { return in->getObject(n)->value().toInt(); }
    objects::Group* group(Container* in, const std::string& n) { return dynamic_cast<objects::Group*>(in->getObject(n)); }
};

// a LOG string and a behaviour appending its $1 to it
const std::vector<std::string> kLog = {"OBJECT=LOG", "LOG:TYPE=STRING",
                                       "OBJECT=BL", "BL:TYPE=BEHAVIOUR", "BL:CODE={LOG^SET([LOG+$1]);}"};

std::vector<std::string> with(std::vector<std::string> a, const std::vector<std::string>& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

}

// ---- CMC_Runner (every object) ----------------------------------------------------

TEST_CASE("SEND: ONSIGNAL^name, an @name as it is (send 0x10004dcc, vcall +0x94)") {
    AppEnv e;
    e.objects(e.b, with(kLog, {"OBJECT=I", "I:TYPE=INTEGER", "I:ONSIGNAL^GO={LOG^SET([LOG+\"g\"]);}",
                               "I:ONSIGNAL={LOG^SET([LOG+\"s\"]);}"}));
    CHECK(e.run(e.b, "I^SEND(\"GO\")").isNull());
    CHECK(e.str(e.b, "LOG") == "g");
    e.run(e.b, "I^ADDBEHAVIOUR(\"@X\",\"BL\")");
    e.run(e.b, "I^SEND(\"@X\")");  // straight to onSignal("@X"), $1 unset
    CHECK(e.str(e.b, "LOG") == "g$1");
    e.run(e.b, "I^SEND(\"NONE\")");  // ONSIGNAL^NONE has no handler; plain ONSIGNAL is not tried
    CHECK(e.str(e.b, "LOG") == "g$1");
}

TEST_CASE("ADDTOGROUP: addToArray 0x10006280, vcall +0xa4 = CMC_Array::add of a copy") {
    AppEnv e;
    e.objects(e.b, {"OBJECT=AR", "AR:TYPE=ARRAY", "OBJECT=G", "G:TYPE=GROUP", "OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=7"});
    CHECK(e.run(e.b, "I^ADDTOGROUP(\"AR\")").isNull());
    e.run(e.b, "I^ADDTOGROUP(\"AR\")");  // a copy each time
    auto* ar = dynamic_cast<objects::Array*>(e.b->getObject("AR"));
    REQUIRE(ar->items.size() == 2);
    CHECK(ar->items[0].toInt() == 7);
    e.run(e.b, "I^SET(9)");
    CHECK(ar->items[0].toInt() == 7);
    // on a GROUP +0xa4 is next(int): not added
    e.run(e.b, "I^ADDTOGROUP(\"G\")");
    CHECK(e.group(e.b, "G")->members.empty());
    e.run(e.b, "I^ADDTOGROUP(\"NOPE\")");
}

TEST_CASE("ADDTOARRAY: addToGroup 0x10004480, CMC_Groupped::add of the object, once") {
    AppEnv e;
    e.objects(e.b, {"OBJECT=AR", "AR:TYPE=ARRAY", "OBJECT=G", "G:TYPE=GROUP", "OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=7"});
    CHECK(e.run(e.b, "I^ADDTOARRAY(\"G\")").isNull());
    e.run(e.b, "I^ADDTOARRAY(\"G\")");
    REQUIRE(e.group(e.b, "G")->members.size() == 1);
    CHECK(e.group(e.b, "G")->members[0].name == "I");
    // an ARRAY's +0x48 is its element list: the object goes in once
    e.run(e.b, "I^ADDTOARRAY(\"AR\")");
    e.run(e.b, "I^ADDTOARRAY(\"AR\")");
    auto* ar = dynamic_cast<objects::Array*>(e.b->getObject("AR"));
    REQUIRE(ar->items.size() == 1);
    CHECK(ar->items[0].toInt() == 7);
}

TEST_CASE("GETNAME: the name (getName 0x10001203)") {
    AppEnv e;
    e.objects(e.b, {"OBJECT=I", "I:TYPE=INTEGER"});
    CHECK(e.run(e.b, "I^GETNAME()").s == "I");
    CHECK(e.run(e.b, "B^GETNAME()").s == "B");
    CHECK(e.run(e.b, "EP^GETNAME()").s == "EP");
}

TEST_CASE("CLONE: 1 without an argument, NAME_n names, handlers but ONINIT copied (0x10004b79)") {
    AppEnv e;
    e.objects(e.b, with(kLog, {"OBJECT=I", "I:TYPE=ANIMO", "I:ONINIT={LOG^SET([LOG+\"i\"]);}",
                               "I:ONSIGNAL^X={LOG^SET([LOG+\"x\"]);}"}));
    CHECK(e.str(e.b, "LOG") == "i");
    CHECK(e.run(e.b, "I^CLONE()").isNull());
    CHECK(e.b->getLocal("I_1"));
    e.run(e.b, "I^CLONE(2)");
    CHECK(e.b->getLocal("I_3"));
    CHECK(!e.b->getLocal("I_4"));
    CHECK(e.run(e.b, "I^GETCLONESNO()").i == 3);
    e.run(e.b, "I_2^SEND(\"X\")");
    CHECK(e.str(e.b, "LOG") == "ix");
    CHECK(!e.b->getLocal("I_1")->hasHandler("ONINIT"));
    e.run(e.b, "I^CLONE(0)");
    CHECK(e.run(e.b, "I^GETCLONESNO()").i == 3);
}

TEST_CASE("ADDBEHAVIOUR: '$' to '^', replaces, the behaviour from the runner's container (0x10004acf)") {
    AppEnv e;
    e.objects(e.b, with(kLog, {"OBJECT=I", "I:TYPE=INTEGER", "OBJECT=B2", "B2:TYPE=BEHAVIOUR",
                               "B2:CODE={LOG^SET([LOG+\"2\"]);}"}));
    CHECK(e.run(e.b, "I^ADDBEHAVIOUR(\"ONSIGNAL$X\",\"BL\")").isNull());
    e.run(e.b, "I^SEND(\"X\")");
    CHECK(e.str(e.b, "LOG") == "$1");
    e.run(e.b, "I^ADDBEHAVIOUR(\"ONSIGNAL^X\",\"B2\")");  // the old one goes (+0x26)
    e.run(e.b, "I^SEND(\"X\")");
    CHECK(e.str(e.b, "LOG") == "$12");
    // a name that finds nothing still makes an entry: the signal counts as handled
    e.run(e.b, "I^ADDBEHAVIOUR(\"ONSIGNAL^X\",\"NOPE\")");
    CHECK(e.b->getObject("I")->hasHandler("ONSIGNAL^X"));
    CHECK(e.b->getObject("I")->onSignal("ONSIGNAL^X"));
    CHECK(e.str(e.b, "LOG") == "$12");
    e.run(e.b, "I^ADDBEHAVIOUR(\"ONSIGNAL^Y\")");  // fewer than two: nothing
    CHECK(!e.b->getObject("I")->hasHandler("ONSIGNAL^Y"));
    // a scene's runner hands the scene itself over as container: B's own behaviour is found
    // from code in episode EP
    e.objects(e.ep, {"OBJECT=BL", "BL:TYPE=BEHAVIOUR", "BL:CODE={}"});
    e.run(e.ep, "B^ADDBEHAVIOUR(\"ONSIGNAL^Z\",\"B2\")");
    e.run(e.ep, "B^SEND(\"Z\")");
    CHECK(e.str(e.b, "LOG") == "$122");
}

TEST_CASE("GETCLONEINDEX: number after the last '_' (getCloneIdx 0x10005e75)") {
    AppEnv e;
    e.objects(e.b, {"OBJECT=I", "I:TYPE=INTEGER", "OBJECT=A_B_12", "A_B_12:TYPE=INTEGER",
                    "OBJECT=_5", "_5:TYPE=INTEGER", "OBJECT=X_", "X_:TYPE=INTEGER"});
    CHECK(e.run(e.b, "A_B_12^GETCLONEINDEX()").i == 12);
    CHECK(e.run(e.b, "I^GETCLONEINDEX()").i == 0);
    CHECK(e.run(e.b, "_5^GETCLONEINDEX()").i == 0);  // '_' at 0
    CHECK(e.run(e.b, "X_^GETCLONEINDEX()").i == 0);  // nothing after it
}

TEST_CASE("MSGBOX: case 0x67, null and nothing else") {
    AppEnv e;
    e.objects(e.b, {"OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=3"});
    CHECK(e.run(e.b, "I^MSGBOX(\"hello\")").isNull());
    CHECK(e.num(e.b, "I") == 3);
}

TEST_CASE("RESETCLONES: count back to 0, the next CLONE reuses _1 (resetClones 0x1000461a)") {
    AppEnv e;
    e.objects(e.b, {"OBJECT=AR", "AR:TYPE=ARRAY"});
    e.run(e.b, "AR^CLONE(2)");
    CHECK(e.run(e.b, "AR^RESETCLONES()").isNull());
    CHECK(e.run(e.b, "AR^GETCLONESNO()").i == 0);
    CHECK(e.b->getLocal("AR_2"));
    e.run(e.b, "AR^CLONE()");
    CHECK(e.run(e.b, "AR^GETCLONESNO()").i == 1);
}

TEST_CASE("REMOVEBEHAVIOUR: only entries the calling container attached (0x10004958)") {
    AppEnv e;
    e.objects(e.ep, {"OBJECT=I", "I:TYPE=INTEGER", "OBJECT=BE", "BE:TYPE=BEHAVIOUR", "BE:CODE={}"});
    e.objects(e.b, {"OBJECT=BS", "BS:TYPE=BEHAVIOUR", "BS:CODE={}"});
    e.run(e.ep, "I^OVERIDESIGNALS(FALSE)");
    e.run(e.ep, "I^ADDBEHAVIOUR(\"ONSIGNAL^X\",\"BE\")");
    e.run(e.b, "I^ADDBEHAVIOUR(\"ONSIGNAL^X\",\"BS\")");
    Container* i = dynamic_cast<Container*>(e.ep);
    CHECK(i->getObject("I")->hasHandler("ONSIGNAL^X"));
    CHECK(e.run(e.b, "I^REMOVEBEHAVIOUR(\"ONSIGNAL$X\")").isNull());
    CHECK(i->getObject("I")->hasHandler("ONSIGNAL^X"));  // EP's entry stays
    e.run(e.ep, "I^REMOVEBEHAVIOUR(\"ONSIGNAL^X\")");
    CHECK(!i->getObject("I")->hasHandler("ONSIGNAL^X"));
}

TEST_CASE("REMOVEBEHAVIOURFORCE: every entry of the signal (0x10006c85)") {
    AppEnv e;
    e.objects(e.ep, {"OBJECT=I", "I:TYPE=INTEGER", "OBJECT=BE", "BE:TYPE=BEHAVIOUR", "BE:CODE={}"});
    e.objects(e.b, {"OBJECT=BS", "BS:TYPE=BEHAVIOUR", "BS:CODE={}"});
    e.run(e.ep, "I^OVERIDESIGNALS(FALSE)");
    e.run(e.ep, "I^ADDBEHAVIOUR(\"ONSIGNAL^X\",\"BE\")");
    e.run(e.b, "I^ADDBEHAVIOUR(\"ONSIGNAL^X\",\"BS\")");
    e.run(e.b, "I^ADDBEHAVIOUR(\"ONSIGNAL^Y\",\"BS\")");
    CHECK(e.run(e.b, "I^REMOVEBEHAVIOURFORCE(\"ONSIGNAL$X\")").isNull());
    CHECK(!e.ep->getObject("I")->hasHandler("ONSIGNAL^X"));
    CHECK(e.ep->getObject("I")->hasHandler("ONSIGNAL^Y"));
}

TEST_CASE("REMOVEALLBEHAVIOURS: vcall +0x78, handlers and signal flags go") {
    AppEnv e;
    e.objects(e.b, {"OBJECT=I", "I:TYPE=INTEGER", "I:ONCHANGED={}", "I:ONSIGNAL^X={}"});
    auto* i = e.b->getObject("I");
    CHECK(i->signalFlag("ONCHANGED"));
    CHECK(e.run(e.b, "I^REMOVEALLBEHAVIOURS()").isNull());
    CHECK(!i->hasHandler("ONCHANGED"));
    CHECK(!i->hasHandler("ONSIGNAL^X"));
    CHECK(!i->signalFlag("ONCHANGED"));
    // the signal name list is gone too: a new handler sets no flag
    e.objects(e.b, {"OBJECT=BS", "BS:TYPE=BEHAVIOUR", "BS:CODE={}"});
    e.run(e.b, "I^ADDBEHAVIOUR(\"ONCHANGED\",\"BS\")");
    CHECK(i->hasHandler("ONCHANGED"));
    CHECK(!i->signalFlag("ONCHANGED"));
}

TEST_CASE("GETCLONESNO: +0x44 (getClonesNo 0x10005f74)") {
    AppEnv e;
    e.objects(e.b, {"OBJECT=I", "I:TYPE=ARRAY"});
    CHECK(e.run(e.b, "I^GETCLONESNO()").i == 0);
    e.run(e.b, "I^CLONE(3)");
    CHECK(e.run(e.b, "I^GETCLONESNO()").i == 3);
    CHECK(e.run(e.b, "I_1^GETCLONESNO()").i == 0);
}

TEST_CASE("OVERIDESIGNALS: +0x26 off makes ADDBEHAVIOUR append (0x10006163)") {
    AppEnv e;
    e.objects(e.b, with(kLog, {"OBJECT=I", "I:TYPE=ANIMO", "OBJECT=B2", "B2:TYPE=BEHAVIOUR",
                               "B2:CODE={LOG^SET([LOG+\"2\"]);}"}));
    CHECK(e.b->getObject("I")->overrideSignals);
    CHECK(e.run(e.b, "I^OVERIDESIGNALS(FALSE)").isNull());
    e.run(e.b, "I^ADDBEHAVIOUR(\"ONSIGNAL^X\",\"B2\")");
    e.run(e.b, "I^ADDBEHAVIOUR(\"ONSIGNAL^X\",\"B2\")");
    e.run(e.b, "I^SEND(\"X\")");
    CHECK(e.str(e.b, "LOG") == "22");
    // clones take the flag
    e.run(e.b, "I^CLONE()");
    CHECK(!e.b->getObject("I_1")->overrideSignals);
    e.run(e.b, "I^OVERIDESIGNALS(TRUE)");
    e.run(e.b, "I^ADDBEHAVIOUR(\"ONSIGNAL^X\",\"B2\")");
    e.run(e.b, "I^SEND(\"X\")");
    CHECK(e.str(e.b, "LOG") == "222");
}

TEST_CASE("onSignal(signal, params) 0x10006983: each entry takes the params once, the list runs per entry") {
    AppEnv e;
    e.objects(e.b, with(kLog, {"OBJECT=I", "I:TYPE=INTEGER", "OBJECT=B2", "B2:TYPE=BEHAVIOUR",
                               "B2:CODE={LOG^SET([LOG+\"<\"+$1+\">\"]);}"}));
    auto* i = e.b->getObject("I");
    i->overrideSignals = false;
    i->addHandler("ONSIGNAL", static_cast<objects::Behaviour*>(e.b->getObject("BL")), {"a"});
    i->addHandler("ONSIGNAL", static_cast<objects::Behaviour*>(e.b->getObject("B2")), {"b"});
    CHECK(i->onSignal("ONSIGNAL", {"P"}));
    CHECK(e.str(e.b, "LOG") == "P<b>a<P>");
    CHECK(!i->onSignal("ONSIGNAL^NONE", {"P"}));
}

// ---- CMC_Scene_Runner ------------------------------------------------------------

TEST_CASE("STARTMUSIC / STOPMUSIC: MUSIC replaced, CUnit6 name, +0x130 (0x10084520, vcall +0xdc)") {
    AppEnv e;
    CHECK(e.run(e.b, "B^STARTMUSIC(\"X.WAV\")").isNull());
    CHECK(e.b->music == "X.WAV");
    CHECK(e.eng.lastMusic == "X.WAV");
    CHECK(e.b->musicToStart);
    CHECK(e.run(e.b, "B^STOPMUSIC()").isNull());
    CHECK(e.b->musicToStart);
    CHECK(!e.eng.musicPlaying());
    e.b->musicToStart = false;
    e.run(e.b, "B^STARTMUSIC()");  // forced, the scene's own MUSIC
    CHECK(e.eng.lastMusic == "X.WAV");
}

TEST_CASE("GETDRAGGEDNAME: +0x110, empty without dragging") {
    AppEnv e;
    CHECK(e.run(e.b, "B^GETDRAGGEDNAME()").s == "");
    e.eng.input().unit().draggedName = "AN";
    CHECK(e.run(e.b, "B^GETDRAGGEDNAME()").s == "AN");
}

TEST_CASE("GETPLAYINGSEQ: playing sequences added, the array not cleared (0x100079dc)") {
    AppEnv e;
    e.objects(e.b, {"OBJECT=AR", "AR:TYPE=ARRAY"});
    e.run(e.b, "AR^ADD(\"OLD\")");
    CHECK(e.run(e.b, "B^GETPLAYINGSEQ(\"AR\")").isNull());
    auto* ar = dynamic_cast<objects::Array*>(e.b->getObject("AR"));
    REQUIRE(ar->items.size() == 1);
    CHECK(ar->items[0].toStr() == "OLD");
}

TEST_CASE("RUN: behaviour RUN / RUNC with string params, other methods by name (0x100027d4)") {
    AppEnv e;
    e.objects(e.b, with(kLog, {"OBJECT=I", "I:TYPE=INTEGER", "OBJECT=BT", "BT:TYPE=BEHAVIOUR",
                               "BT:CODE={LOG^SET([LOG+\"t\"]);@RETURN(5);}"}));
    CHECK(e.run(e.b, "B^RUN(\"BL\",\"RUN\",\"x\")").isNull());
    CHECK(e.str(e.b, "LOG") == "x");
    e.run(e.b, "B^RUN(\"BL\",\"RUNC\",\"y\",\"z\")");
    CHECK(e.str(e.b, "LOG") == "xy");
    e.run(e.b, "B^RUN(\"BL\",\"RUN\")");  // no params: $1 stays
    CHECK(e.str(e.b, "LOG") == "xy$1");
    // a behaviour's own result is dropped
    CHECK(e.run(e.b, "B^RUN(\"BT\",\"RUN\")").isNull());
    // case sensitive: "run" goes to the behaviour's runner by name, which has no "run"
    e.run(e.b, "B^RUN(\"BL\",\"run\",\"q\")");
    CHECK(e.str(e.b, "LOG") == "xy$1t");
    // anything else: the object's method with the remaining arguments
    e.run(e.b, "B^RUN(\"I\",\"SET\",42)");
    CHECK(e.num(e.b, "I") == 42);
    CHECK(e.run(e.b, "B^RUN(\"I\",\"GET\")").i == 42);
    CHECK(e.run(e.b, "B^RUN(\"NOPE\",\"GET\")").isNull());
}

TEST_CASE("RUNCLONES: NAME_i for clones 1..count or from..to, code text as a temp behaviour (0x1000213f)") {
    AppEnv e;
    e.objects(e.b, with(kLog, {"OBJECT=I", "I:TYPE=ARRAY"}));
    e.run(e.b, "I^CLONE(3)");
    CHECK(e.run(e.b, "B^RUNCLONES(\"I\",0,0,\"BL\")").isNull());
    CHECK(e.str(e.b, "LOG") == "I_1I_2I_3");
    e.run(e.b, "LOG^SET(\"\")");
    e.run(e.b, "B^RUNCLONES(\"I\",2,5,\"BL\")");  // to past the clones still runs
    CHECK(e.str(e.b, "LOG") == "I_2I_3I_4I_5");
    e.run(e.b, "LOG^SET(\"\")");
    e.objects(e.b, {"OBJECT=B3", "B3:TYPE=BEHAVIOUR", "B3:CODE={LOG^SET([LOG+$1+$2+\"|\"]);}"});
    e.run(e.b, "B^RUNCLONES(\"I\",3,0,\"B3\",\"p\")");
    CHECK(e.str(e.b, "LOG") == "I_3p|");
    e.run(e.b, "B^RUNCLONES(\"NOPE\",0,0,\"BL\")");
    CHECK(e.str(e.b, "LOG") == "I_3p|");
}

TEST_CASE("CREATEOBJECT: BUTTON makes a bare button, other types nothing (0x1000727f)") {
    AppEnv e;
    CHECK(e.run(e.b, "B^CREATEOBJECT(\"BUTTON\",\"BN\")").isNull());
    REQUIRE(e.b->getLocal("BN"));
    CHECK(e.b->getLocal("BN")->type() == objects::TButton);
    // CButton(window, empty rect, 0, null), vt 0x30 Enable(1), CMC_Button(scene, it, name): no element
    auto* bn = dynamic_cast<objects::Button*>(e.b->getLocal("BN"));
    REQUIRE(bn);
    CHECK(bn->btnEnabled);
    CHECK(bn->btnRect.x0 == 0);
    CHECK(bn->btnRect.x1 == 0);
    CHECK(bn->gfxStd == nullptr);
    CHECK(bn->container() == e.b);
    e.run(e.b, "B^CREATEOBJECT(\"ANIMO\",\"AX\")");
    CHECK(!e.b->getLocal("AX"));
    e.run(e.b, "B^CREATEOBJECT(\"VGO\",\"VX\")");
    auto* vx = dynamic_cast<objects::VirtualGfx*>(e.b->getLocal("VX"));
    REQUIRE(vx);
    CHECK(vx->visible);
    CHECK(e.eng.canvas().contains(vx));
    CHECK(vx->container() == e.b);  // the scene's +0x3c is the scene itself
    e.run(e.b, "B^CREATEOBJECT(\"vgo\",\"VY\")");
    CHECK(!e.b->getLocal("VY"));
}

TEST_CASE("~CButton (0x100a3130): a CREATEOBJECT button hides, unlinks and deletes the graphics it was given") {
    // the rect ctor sets +0x6f, only createButton clears it: an element button keeps its graphics
    {
        AppEnv e;
        e.objects(e.b, {"OBJECT=IM", "IM:TYPE=IMAGE", "OBJECT=BT", "BT:TYPE=BUTTON", "BT:GFXSTANDARD=IM",
                        "BT:ENABLE=TRUE"});
        auto* bt = dynamic_cast<objects::Button*>(e.b->getLocal("BT"));
        auto* im = dynamic_cast<objects::Image*>(e.b->getLocal("IM"));
        REQUIRE(bt);
        REQUIRE(im);
        CHECK(!bt->deleteGfx);
        CHECK(!bt->deleteSnd);
        CHECK(bt->gfxStd == static_cast<gfx::Drawable*>(im));
        im->visible = true;
        CHECK(!sceneAbortsInStrictMode([&] { e.run(e.b, "B^REMOVE(\"BT\")"); e.eng.graveyard.clear(); }));
        e.run(e.b, "B^REMOVE(\"BT\")");
        e.eng.graveyard.clear();
        CHECK(!e.b->getLocal("BT"));
        CHECK(im->visible);
        CHECK(e.eng.canvas().contains(static_cast<gfx::Drawable*>(im)));
    }
    {
        AppEnv e;
        e.objects(e.b, {"OBJECT=IM", "IM:TYPE=IMAGE"});
        e.run(e.b, "B^CREATEOBJECT(\"BUTTON\",\"BN\")");
        auto* bn = dynamic_cast<objects::Button*>(e.b->getLocal("BN"));
        auto* im = dynamic_cast<objects::Image*>(e.b->getLocal("IM"));
        REQUIRE(bn);
        REQUIRE(im);
        CHECK(bn->deleteGfx);
        CHECK(!bn->deleteSnd);
        e.run(e.b, "BN^SETSTD(\"IM\")");
        CHECK(bn->gfxStd == static_cast<gfx::Drawable*>(im));
        CHECK(e.eng.canvas().contains(static_cast<gfx::Drawable*>(im)));
        im->visible = true;
        // the dll deletes the image its IMAGE still holds; the delete goes through, the IMAGE's
        // next use is the crash (test_btnfree.cpp)
        CHECK(!sceneAbortsInStrictMode([&] { e.run(e.b, "B^REMOVE(\"BN\")"); e.eng.graveyard.clear(); }));
        CHECK(sceneAbortsInStrictMode([&] {
            e.run(e.b, "B^REMOVE(\"BN\")");
            e.eng.graveyard.clear();
            e.run(e.b, "IM^SHOW()");
        }));
        // default: hidden and off the canvas, the IMAGE keeps its object
        e.run(e.b, "B^REMOVE(\"BN\")");
        e.eng.graveyard.clear();
        CHECK(!e.b->getLocal("BN"));
        CHECK(!im->visible);
        CHECK(!e.eng.canvas().contains(static_cast<gfx::Drawable*>(im)));
    }
    {
        // the owner first: the dll's destructor calls into the freed image
        AppEnv e;
        e.objects(e.b, {"OBJECT=IM", "IM:TYPE=IMAGE"});
        e.run(e.b, "B^CREATEOBJECT(\"BUTTON\",\"BN\")");
        e.run(e.b, "BN^SETSTD(\"IM\")");
        e.run(e.b, "B^REMOVE(\"IM\")");
        e.eng.graveyard.clear();
        auto* bn = dynamic_cast<objects::Button*>(e.b->getLocal("BN"));
        REQUIRE(bn);
        CHECK(bn->gfxFreed);
        CHECK(bn->gfxStd == nullptr);
        CHECK(sceneAbortsInStrictMode([&] { e.run(e.b, "B^REMOVE(\"BN\")"); e.eng.graveyard.clear(); }));
    }
}

TEST_CASE("BUTTON RECT: CXString::toRect (0x100fde80) on \".|, \", a missing value 0") {
    AppEnv e;
    e.objects(e.b, {"OBJECT=B1", "B1:TYPE=BUTTON", "B1:RECT=1.2|3 4", "OBJECT=B2", "B2:TYPE=BUTTON",
                    "B2:RECT=5,6,7", "OBJECT=B3", "B3:TYPE=BUTTON", "B3:RECT=, 10,,20 ,30,40,50"});
    auto rect = [&](const char* n) { return dynamic_cast<objects::Button*>(e.b->getLocal(n))->btnRect; };
    CHECK(rect("B1").x0 == 1);
    CHECK(rect("B1").y0 == 2);
    CHECK(rect("B1").x1 == 3);
    CHECK(rect("B1").y1 == 4);
    CHECK(rect("B2").x0 == 5);
    CHECK(rect("B2").y0 == 6);
    CHECK(rect("B2").x1 == 7);
    CHECK(rect("B2").y1 == 0);
    CHECK(rect("B3").x0 == 10);
    CHECK(rect("B3").y0 == 20);
    CHECK(rect("B3").x1 == 30);
    CHECK(rect("B3").y1 == 40);
}

TEST_CASE("REMOVE: out of the scene and deleted, no done() (0x1000347c)") {
    AppEnv e;
    e.objects(e.b, with(kLog, {"OBJECT=I", "I:TYPE=INTEGER", "I:ONDONE={LOG^SET([LOG+\"d\"]);}"}));
    e.objects(e.ep, {"OBJECT=J", "J:TYPE=INTEGER"});
    CHECK(e.run(e.b, "B^REMOVE(\"I\")").isNull());
    CHECK(!e.b->getLocal("I"));
    CHECK(e.str(e.b, "LOG") == "");
    e.run(e.b, "B^REMOVE(\"J\")");  // found through the parent: leaves the episode
    CHECK(!e.ep->getLocal("J"));
    e.run(e.b, "B^REMOVE(\"NOPE\")");
}

TEST_CASE("REMOVECLONES: clones from..to of the scene's object, -1 = 1 / count (0x100032c4)") {
    AppEnv e;
    e.objects(e.b, {"OBJECT=I", "I:TYPE=ARRAY"});
    e.run(e.b, "I^CLONE(3)");
    CHECK(e.run(e.b, "B^REMOVECLONES(\"I\",2,-1)").isNull());
    CHECK(e.b->getLocal("I_1"));
    CHECK(!e.b->getLocal("I_2"));
    CHECK(!e.b->getLocal("I_3"));
    CHECK(e.run(e.b, "I^GETCLONESNO()").i == 3);
}

TEST_CASE("SETMUSICVOLUME / GETMUSICVOLUME: the formula both ways (0x100062b2, 0x10002928)") {
    AppEnv e;
    CHECK(e.run(e.b, "B^SETMUSICVOLUME(800)").isNull());  // dropped without a stream
    // no stream reads 0 cb, then ((0 - 800) * 3200) / 800 = -3200, below -3099: -10000
    CHECK(e.run(e.b, "B^GETMUSICVOLUME()").i == -10000);
}

TEST_CASE("GETMUSICVOLUME of a stream that did not open: GetVolume on no buffer (CSndStream::getVolume 0x100ecae0)") {
    AppEnv e;
    e.eng.startMusic("NOPE.WAV", true);
    REQUIRE(e.eng.musicStream());
    CHECK_FALSE(e.eng.musicStream()->opened());
    CHECK(sceneAbortsInStrictMode([&] { e.run(e.b, "B^GETMUSICVOLUME()"); }));
    // the guard reads the stored 0 cb
    CHECK(e.run(e.b, "B^GETMUSICVOLUME()").i == -10000);
    // an open one reads its buffer
    auto p = std::make_shared<audio::Pcm>();
    p->rate = 22050;
    p->samples.assign(22050 * 2, 0);
    engine::MusicStream m(p, e.clk, nullptr);
    m.setVolume(-800);
    CHECK(m.volume() == -800);
}

TEST_CASE("SETMUSICPAN / SETMUSICFREQ: to the stream's buffer unchecked, SetPan / SetFrequency (0x10085690, 0x10085730, 0x100ecaa0, 0x100ecac0)") {
    AppEnv e;
    CHECK(e.run(e.b, "B^SETMUSICPAN(400)").isNull());  // the guard drops it without a stream
    CHECK(e.run(e.b, "B^SETMUSICFREQ(22050)").isNull());
    // CMusic +0x14 null, then a stream that did not open (+0x28 null): both crash in the dll
    CHECK(sceneAbortsInStrictMode([&] { e.run(e.b, "B^SETMUSICPAN(400)"); }));
    CHECK(sceneAbortsInStrictMode([&] { e.run(e.b, "B^SETMUSICFREQ(22050)"); }));
    e.eng.startMusic("NOPE.WAV", true);
    REQUIRE(e.eng.musicStream());
    CHECK_FALSE(e.eng.musicStream()->opened());
    CHECK(sceneAbortsInStrictMode([&] { e.run(e.b, "B^SETMUSICPAN(400)"); }));
    CHECK(sceneAbortsInStrictMode([&] { e.run(e.b, "B^SETMUSICFREQ(22050)"); }));
    // an open stream: pan (v - 400) * 3200 / 1600, +-10000 past +-3099; SetPan / SetFrequency
    // refuse values out of range
    auto p = std::make_shared<audio::Pcm>();
    p->rate = 22050;
    p->samples.assign(22050 * 2, 0);
    engine::MusicStream m(p, e.clk, nullptr);
    REQUIRE(m.opened());
    m.setPan(-2400);
    CHECK(m.pan() == -2400);
    m.setPan(10001);
    CHECK(m.pan() == -2400);
    m.setFrequency(50);
    CHECK(m.frequency() == 0);
    m.setFrequency(44100);
    CHECK(m.frequency() == 44100);
    // the cursor moves at the new rate: 50 ms is 2205 frames, not 1102
    m.play(true);
    e.clk.t += 50;
    m.poll();
    CHECK(m.progress() == 2205);
}

TEST_CASE("PAUSE / RESUME / ISPAUSED: once, animations and timers (0x10001172, 0x10002194, 0x10005c63)") {
    AppEnv e;
    e.objects(e.b, {"OBJECT=AN", "AN:TYPE=ANIMO", "OBJECT=AS", "AS:TYPE=ANIMO"});
    auto* an = static_cast<objects::Animo*>(e.b->getObject("AN"));
    auto* as = static_cast<objects::Animo*>(e.b->getObject("AS"));
    an->state = 0;  // playing
    CHECK(e.run(e.b, "B^ISPAUSED()").b == false);
    CHECK(e.run(e.b, "B^PAUSE()").isNull());
    CHECK(e.run(e.b, "B^ISPAUSED()").b);
    CHECK(an->state == 2);
    CHECK(as->state == 1);  // stopped stays stopped
    an->state = 0;
    e.run(e.b, "B^PAUSE()");  // already paused: nothing
    CHECK(an->state == 0);
    an->state = 2;
    CHECK(e.run(e.b, "B^RESUME()").isNull());
    CHECK(an->state == 0);
    CHECK(!e.run(e.b, "B^ISPAUSED()").b);
    an->state = 2;
    e.run(e.b, "B^RESUME()");  // not paused: nothing
    CHECK(an->state == 2);
}

TEST_CASE("RESUMEONLY: the group's animations only, then the timers by argument 1 (0x100058f3)") {
    AppEnv e;
    e.objects(e.b, {"OBJECT=AN", "AN:TYPE=ANIMO", "OBJECT=AS", "AS:TYPE=ANIMO", "OBJECT=G", "G:TYPE=GROUP"});
    e.run(e.b, "G^ADD(\"AN\")");
    auto* an = static_cast<objects::Animo*>(e.b->getObject("AN"));
    auto* as = static_cast<objects::Animo*>(e.b->getObject("AS"));
    an->state = as->state = 0;
    e.run(e.b, "B^PAUSE()");
    CHECK(an->state == 2);
    CHECK(as->state == 2);
    CHECK(e.run(e.b, "B^RESUMEONLY(\"G\")").isNull());
    CHECK(an->state == 0);
    CHECK(as->state == 2);
    CHECK(!e.run(e.b, "B^ISPAUSED()").b);
    e.run(e.b, "B^RESUMEONLY(\"G\")");  // not paused: nothing
}

TEST_CASE("RESUMESEQONLY: needs the pause, leaves it set (resumeSeqExcept 0x10004f11)") {
    AppEnv e;
    e.objects(e.b, {"OBJECT=AR", "AR:TYPE=ARRAY"});
    e.run(e.b, "B^PAUSE()");
    CHECK(e.run(e.b, "B^RESUMESEQONLY(\"AR\")").isNull());
    CHECK(e.run(e.b, "B^ISPAUSED()").b);
    e.run(e.b, "B^RESUME()");  // the timer enable flag is global
}

TEST_CASE("RESUMESEQONLY resumes the paused sequences the array names (CMC_Scene::resumeExcept 0x10083290)") {
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_resumeseq";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
    platform::vfs().putDir("t");
    platform::vfs().put("t/one.seq", "NAME = ONE\r\nONE:TYPE = SEQUENCE\r\nONE:MODE = SEQUENCE\r\n");
    platform::vfs().put("t/two.seq", "NAME = TWO\r\nTWO:TYPE = SEQUENCE\r\nTWO:MODE = SEQUENCE\r\n");
    AppEnv e;
    e.objects(e.b, {"OBJECT=SQA", "SQA:TYPE=SEQUENCE", "SQA:FILENAME=$T\\ONE.SEQ", "OBJECT=SQB", "SQB:TYPE=SEQUENCE",
                    "SQB:FILENAME=$T\\TWO.SEQ", "OBJECT=AR", "AR:TYPE=ARRAY"});
    auto* a = static_cast<objects::Sequence*>(e.b->getObject("SQA"));
    auto* b = static_cast<objects::Sequence*>(e.b->getObject("SQB"));
    REQUIRE(a->root());
    REQUIRE(b->root());
    for (auto* q : {a, b}) {
        auto* g = static_cast<objects::SeqGroup*>(q->root());
        g->current = 0;
        g->playingFlag = true;
        g->paused = true;
    }
    // the names compared case blind (equalsIgnoreCase)
    e.run(e.b, "AR^ADD(\"sqa\")");
    CHECK(e.run(e.b, "B^RESUMESEQONLY(\"AR\")").isNull());
    CHECK(!a->root()->isPaused());
    CHECK(b->root()->isPaused());
    std::filesystem::remove_all(dir);
}

TEST_CASE("SET/GETMINHSPRIORITY, SET/GETMAXHSPRIORITY: CHotSpot statics (0x10002ca2..0x10005bd2)") {
    AppEnv e;
    CHECK(e.run(e.b, "B^GETMINHSPRIORITY()").i == 0);
    CHECK(e.run(e.b, "B^GETMAXHSPRIORITY()").i == 10000000);
    CHECK(e.run(e.b, "B^SETMINHSPRIORITY(5)").isNull());
    e.run(e.b, "B^SETMAXHSPRIORITY(50)");
    CHECK(e.eng.input().minPriority == 5);
    CHECK(e.run(e.b, "A^GETMINHSPRIORITY()").i == 5);
    CHECK(e.run(e.b, "B^GETMAXHSPRIORITY()").i == 50);
}

TEST_CASE("GETELEMENTSNO: the scene's own objects (0x10004bc4)") {
    AppEnv e;
    int n0 = e.run(e.b, "B^GETELEMENTSNO()").i;
    e.objects(e.b, {"OBJECT=I", "I:TYPE=INTEGER", "OBJECT=J", "J:TYPE=INTEGER"});
    e.objects(e.ep, {"OBJECT=K", "K:TYPE=INTEGER"});
    CHECK(e.run(e.b, "B^GETELEMENTSNO()").i == n0 + 2);
}

TEST_CASE("TOTIME: m/10 m%10 s/10 s%10 (0x10003eae)") {
    AppEnv e;
    CHECK(e.run(e.b, "B^TOTIME(125)").s == "0205");
    CHECK(e.run(e.b, "B^TOTIME(3599)").s == "5959");
    CHECK(e.run(e.b, "B^TOTIME(6000)").s == "10000");
    CHECK(e.run(e.b, "B^TOTIME(0)").s == "0000");
}

TEST_CASE("GETPLAYINGANIMO: the group emptied, then the scene's playing ANIMOs (0x1000231f)") {
    AppEnv e;
    e.objects(e.b, {"OBJECT=AN", "AN:TYPE=ANIMO", "OBJECT=AS", "AS:TYPE=ANIMO", "OBJECT=I", "I:TYPE=INTEGER",
                    "OBJECT=G", "G:TYPE=GROUP"});
    e.run(e.b, "G^ADD(\"I\")");
    static_cast<objects::Animo*>(e.b->getObject("AS"))->state = 0;
    CHECK(e.run(e.b, "B^GETPLAYINGANIMO(\"G\")").isNull());
    auto* g = e.group(e.b, "G");
    REQUIRE(g->members.size() == 1);
    CHECK(g->members[0].name == "AS");
}

TEST_CASE("GETRUNNINGTIMER: TIMERs with +0x50 set (0x10006889)") {
    AppEnv e;
    e.objects(e.b, {"OBJECT=T1", "T1:TYPE=TIMER", "T1:ELAPSE=100", "OBJECT=T2", "T2:TYPE=TIMER", "T2:ELAPSE=100",
                    "OBJECT=G", "G:TYPE=GROUP"});
    e.run(e.b, "T2^DISABLE()");
    CHECK(e.run(e.b, "B^GETRUNNINGTIMER(\"G\")").isNull());
    auto* g = e.group(e.b, "G");
    REQUIRE(g->members.size() == 1);
    CHECK(g->members[0].name == "T1");
}

TEST_CASE("GETOBJECTS: (type name, group), the scene's objects of that type (0x10003e72)") {
    AppEnv e;
    e.objects(e.b, {"OBJECT=I", "I:TYPE=INTEGER", "OBJECT=J", "J:TYPE=INTEGER", "OBJECT=S", "S:TYPE=STRING",
                    "OBJECT=G", "G:TYPE=GROUP"});
    e.objects(e.ep, {"OBJECT=K", "K:TYPE=INTEGER"});
    CHECK(e.run(e.b, "B^GETOBJECTS(\"INTEGER\",\"G\")").isNull());
    auto* g = e.group(e.b, "G");
    REQUIRE(g->members.size() == 2);
    CHECK(g->members[0].name == "I");
    CHECK(g->members[1].name == "J");
    e.run(e.b, "B^GETOBJECTS(\"integer\",\"G\")");  // operator==: no type
    CHECK(g->members.empty());
}

TEST_CASE("scene methods belong to SCENE only: EPISODE / APPLICATION runners stop at CMC_Runner") {
    AppEnv e;
    CHECK(e.run(e.b, "EP^TOTIME(125)").isNull());
    CHECK(e.run(e.b, "APP^TOTIME(125)").isNull());
    e.run(e.b, "EP^STARTMUSIC(\"Y.WAV\")");
    CHECK(e.ep->music.empty());
    e.run(e.b, "EP^PAUSE()");
    CHECK(!e.eng.scenePaused());
    CHECK(e.run(e.b, "EP^GETNAME()").s == "EP");
}

// ---- CMC_Episode_Runner ----------------------------------------------------------

TEST_CASE("EPISODE NEXT / PREV: by the position in SCENES (0x10001109, 0x10007081)") {
    AppEnv e;
    REQUIRE(e.ep->current == e.b);
    CHECK(e.run(e.b, "EP^NEXT()").isNull());
    CHECK(e.ep->pending == e.c);
    e.app->domodal();
    CHECK(e.ep->current == e.c);
    e.run(e.c, "EP^NEXT()");  // the last: nothing
    CHECK(e.ep->pending == nullptr);
    e.run(e.c, "EP^PREV()");
    CHECK(e.ep->pending == e.b);
    e.app->domodal();
    e.run(e.b, "EP^PREV()");
    e.app->domodal();
    CHECK(e.ep->current == e.a);
    e.run(e.a, "EP^PREV()");  // the first: nothing
    CHECK(e.ep->pending == nullptr);
}

TEST_CASE("domodal 0x10082910: a GOTO made while switching is dropped (+0x100 cleared after _goto)") {
    AppEnv e({{"C", {"OBJECT=I", "I:TYPE=INTEGER", "I:ONINIT={EP^GOTO(\"A\");I^SET(7);}"}}});
    REQUIRE(e.ep->current == e.b);
    e.run(e.b, "EP^GOTO(\"C\")");
    e.app->domodal();
    // C's object asked for A during the switch: the dll clears +0x100 after _goto, C stays
    CHECK(e.ep->current == e.c);
    CHECK(e.num(e.c, "I") == 7);  // the ONINIT ran
    CHECK(e.ep->pending == nullptr);
    e.app->domodal();
    CHECK(e.ep->current == e.c);
}

TEST_CASE("EPISODE BACK: the scene before the last, the last leaves the history (0x10005f47)") {
    AppEnv e;
    e.run(e.b, "EP^GOTO(\"A\")");
    e.app->domodal();
    e.run(e.a, "EP^GOTO(\"C\")");
    e.app->domodal();
    REQUIRE(e.ep->history.size() == 3);  // B A C
    CHECK(e.run(e.c, "EP^BACK()").isNull());
    CHECK(e.ep->pending == e.a);
    CHECK(e.ep->history.size() == 2);
    e.app->domodal();
    CHECK(e.ep->current == e.a);
    CHECK(e.ep->history.size() == 3);  // B A A
    e.ep->history.resize(1);
    e.run(e.a, "EP^BACK()");  // one entry: nothing
    CHECK(e.ep->pending == nullptr);
}

TEST_CASE("EPISODE RESTART: CMC_Scene::restart, the first of SCENES, then ONRESTART (0x10001587)") {
    AppEnv e;
    e.objects(e.ep, kLog);
    e.objects(e.ep, {"OBJECT=BR", "BR:TYPE=BEHAVIOUR", "BR:CODE={LOG^SET([LOG+\"r\"]);}"});
    CHECK(e.run(e.b, "EP^RESTART()").isNull());
    CHECK(e.ep->pending == e.a);  // not STARTWITH (B)
    CHECK(e.str(e.ep, "LOG") == "");
    e.run(e.ep, "EP^ADDBEHAVIOUR(\"ONRESTART\",\"BR\")");
    e.run(e.b, "EP^RESTART()");
    CHECK(e.str(e.ep, "LOG") == "r");
}

TEST_CASE("EPISODE GOTO: pending = exact name among SCENES (0x1000612c, CMC_Scene::find 0x1000100f)") {
    AppEnv e;
    CHECK(e.run(e.b, "EP^GOTO(\"C\")").isNull());
    CHECK(e.ep->pending == e.c);
    e.run(e.b, "EP^GOTO(\"c\")");  // case sensitive: a miss clears it
    CHECK(e.ep->pending == nullptr);
    e.run(e.b, "EP^GOTO(\"D\")");  // another episode's scene
    CHECK(e.ep->pending == nullptr);
}

TEST_CASE("EPISODE GETLATESTSCENE: the scene unloaded last, +0x13c (0x10006bb3)") {
    AppEnv e;
    CHECK(e.run(e.b, "EP^GETLATESTSCENE()").s == "");
    e.run(e.b, "EP^GOTO(\"C\")");
    e.app->domodal();
    CHECK(e.run(e.c, "EP^GETLATESTSCENE()").s == "B");
    e.run(e.c, "EP^GOTO(\"A\")");
    e.app->domodal();
    CHECK(e.run(e.a, "EP^GETLATESTSCENE()").s == "C");
}

TEST_CASE("EPISODE GETCURRENTSCENE: name of +0xfc (0x100046f1)") {
    AppEnv e;
    CHECK(e.run(e.b, "EP^GETCURRENTSCENE()").s == "B");
    CHECK(e.run(e.b, "EP2^GETCURRENTSCENE()").s == "");  // none: a null call in the dll
}

// ---- CMC_Application_Runner -------------------------------------------------------

TEST_CASE("APPLICATION EXIT: quit flag, then ONEXIT (0x10003733)") {
    AppEnv e;
    e.objects(e.b, with(kLog, {"OBJECT=BX", "BX:TYPE=BEHAVIOUR", "BX:CODE={LOG^SET([LOG+\"x\"]);}"}));
    e.run(e.b, "APP^ADDBEHAVIOUR(\"ONEXIT\",\"BX\")");
    CHECK(e.run(e.b, "APP^EXIT()").isNull());
    CHECK(e.app->exitRequested);
    CHECK(e.str(e.b, "LOG") == "x");
}

TEST_CASE("APPLICATION RESTART: STARTWITH again, or the episode's restart (0x10005fc9)") {
    AppEnv e;
    // the start episode is current: its CMC_Scene::restart
    CHECK(e.run(e.b, "APP^RESTART()").isNull());
    CHECK(e.ep->pending == e.a);
    e.ep->pending = nullptr;
    e.run(e.b, "APP^GOTO(\"EP2\")");
    e.app->domodal();
    REQUIRE(e.app->current == e.ep2);
    REQUIRE(e.ep2->current == e.d);
    e.run(e.d, "APP^RESTART()");
    CHECK(e.app->current == e.ep);
    CHECK(e.ep->current == e.b);
    CHECK(e.ep2->current == nullptr);
    CHECK(e.app->history.size() == 2);  // not added
}

TEST_CASE("APPLICATION GOTO: an episode, through APP's unload (ONDONE) then its initialize") {
    AppEnv e;
    e.objects(e.app.get(), with(kLog, {"OBJECT=BD", "BD:TYPE=BEHAVIOUR", "BD:CODE={LOG^SET([LOG+\"D\"]);}",
                                       "OBJECT=BE", "BE:TYPE=BEHAVIOUR", "BE:CODE={LOG^SET([LOG+\"E\"]);}"}));
    e.run(e.app.get(), "APP^ADDBEHAVIOUR(\"ONDONE\",\"BD\")");
    // the application's table holds the scenes, not the episodes: EP is named from its scene
    e.run(e.b, "EP^ADDBEHAVIOUR(\"ONDONE\",\"BE\")");
    CHECK(e.run(e.b, "APP^GOTO(\"EP2\")").isNull());
    CHECK(e.app->pending == e.ep2);
    e.app->domodal();
    CHECK(e.app->current == e.ep2);
    CHECK(e.ep2->current == e.d);
    CHECK(e.ep->current == nullptr);
    CHECK(e.str(e.app.get(), "LOG") == "DE");
    CHECK(static_cast<engine::Episode*>(e.ep)->latestScene == "B");
    e.run(e.d, "APP^GOTO(\"ep\")");  // exact names
    CHECK(e.app->pending == nullptr);
}

TEST_CASE("APPLICATION SETLANGUAGE / GETLANGUAGE: CLanguageOSVer codes and folders (0x100027e3)") {
    AppEnv e;
    e.app->language = 9;  // whatever the host locale gave
    CHECK(e.run(e.b, "APP^GETLANGUAGE()").s == "");
    CHECK(e.run(e.b, "APP^SETLANGUAGE(\"0415\")").isNull());
    CHECK(e.run(e.b, "APP^GETLANGUAGE()").s == "POL");
    e.run(e.b, "APP^SETLANGUAGE(\"0405\")");
    CHECK(e.run(e.b, "APP^GETLANGUAGE()").s == "CZE");
    e.run(e.b, "APP^SETLANGUAGE(\"0409\")");  // unknown: kept
    CHECK(e.run(e.b, "APP^GETLANGUAGE()").s == "CZE");
    e.run(e.b, "APP^SETLANGUAGE(\"040e\")");  // operator==
    CHECK(e.run(e.b, "APP^GETLANGUAGE()").s == "CZE");
    e.run(e.b, "APP^SETLANGUAGE(\"0422\")");
    CHECK(e.run(e.b, "APP^GETLANGUAGE()").s == "UKR");
}

TEST_CASE("APPLICATION PRINT: the printer is made and dropped, null (0x10003b16)") {
    AppEnv e;
    CHECK(e.run(e.b, "APP^PRINT()").isNull());
    CHECK(e.run(e.b, "APP^PRINT(0,0,10,10)").isNull());
}

TEST_CASE("APPLICATION ENABLEMUSIC / DISABLEMUSIC: CWindow+0x79 gates StartMusic only") {
    AppEnv e;
    CHECK(e.run(e.b, "APP^DISABLEMUSIC()").isNull());
    CHECK(!e.app->musicOn);
    e.run(e.b, "B^STARTMUSIC(\"Z.WAV\")");
    CHECK(e.eng.lastMusic == "Z.WAV");  // CUnit6 keeps the name
    CHECK(e.eng.musicStream() == nullptr);  // no stream was made
    e.run(e.b, "APP^ENABLEMUSIC()");
    CHECK(e.app->musicOn);
}

TEST_CASE("APPLICATION RUN: like the scene's, from the caller's container, run/runC ignoring case (0x1000340e)") {
    AppEnv e;
    e.objects(e.b, with(kLog, {"OBJECT=I", "I:TYPE=INTEGER"}));
    CHECK(e.run(e.b, "APP^RUN(\"BL\",\"run\",\"a\")").isNull());
    CHECK(e.str(e.b, "LOG") == "a");
    e.run(e.b, "APP^RUN(\"BL\",\"RunC\",\"b\")");
    CHECK(e.str(e.b, "LOG") == "ab");
    e.run(e.b, "APP^RUN(\"I\",\"SET\",3)");
    CHECK(e.num(e.b, "I") == 3);
    e.run(e.a, "APP^RUN(\"I\",\"SET\",4)");  // from A, B's I is not found
    CHECK(e.num(e.b, "I") == 3);
}

TEST_CASE("APPLICATION STOREBINARY: vcall +0x134, null") {
    AppEnv e;
    CHECK(e.run(e.b, "APP^STOREBINARY()").isNull());
}

TEST_CASE("APPLICATION RUNENV: the scene from the application, its behaviour runs there (0x1000664a)") {
    AppEnv e;
    e.objects(e.a, {"OBJECT=V", "V:TYPE=INTEGER", "OBJECT=BEH", "BEH:TYPE=BEHAVIOUR", "BEH:CODE={V^ADD(5);}"});
    CHECK(e.run(e.b, "APP^RUNENV(\"A\",\"BEH\")").isNull());
    CHECK(e.num(e.a, "V") == 5);
    e.run(e.b, "APP^RUNENV(\"D\",\"BEH\")");  // D has no BEH: its parents neither
    CHECK(e.num(e.a, "V") == 5);
}

TEST_CASE("APPLICATION EXISTSENV: (scene, object) found the same way (0x100066a9)") {
    AppEnv e;
    e.objects(e.a, {"OBJECT=V", "V:TYPE=INTEGER"});
    e.objects(e.ep, {"OBJECT=W", "W:TYPE=INTEGER"});
    CHECK(e.run(e.b, "APP^EXISTSENV(\"A\",\"V\")").b);
    CHECK(!e.run(e.b, "APP^EXISTSENV(\"C\",\"V\")").b);
    CHECK(e.run(e.b, "APP^EXISTSENV(\"C\",\"W\")").b);  // getObject walks up
    CHECK(!e.run(e.b, "APP^EXISTSENV(\"NOPE\",\"V\")").b);
    // an episode is not in the application's table and its +0x58 is 0 (runEnv 0x100389a0)
    CHECK(!e.run(e.b, "APP^EXISTSENV(\"EP\",\"W\")").b);
    e.objects(e.ep, {"OBJECT=BW", "BW:TYPE=BEHAVIOUR", "BW:CODE={W^ADD(1);}"});
    e.run(e.b, "APP^RUNENV(\"EP\",\"BW\")");
    CHECK(e.num(e.ep, "W") == 0);
}

TEST_CASE("APPLICATION STARTDRAGGINGWINDOW / STOPDRAGGINGWINDOW: CWindow +0xb8 +0xbc +0xc0") {
    AppEnv e;
    CHECK(e.run(e.b, "APP^STARTDRAGGINGWINDOW(10,20)").isNull());
    CHECK(e.app->dragging);
    CHECK(e.app->dragX == 10);
    CHECK(e.app->dragY == 20);
    CHECK(e.run(e.b, "APP^STOPDRAGGINGWINDOW()").isNull());
    CHECK(!e.app->dragging);
    CHECK(e.app->dragX == 10);
}

TEST_CASE("APPLICATION RELOAD: setNextGame +0x148 (0x10002590)") {
    AppEnv e;
    CHECK(e.run(e.b, "APP^RELOAD(\"OTHER\")").isNull());
    CHECK(e.app->nextGame == "OTHER");
    CHECK(!e.app->exitRequested);
}

TEST_CASE("APPLICATION GETPLAYER: CCommandLine6+0x60, empty without a command line") {
    AppEnv e;
    CHECK(e.run(e.b, "APP^GETPLAYER()").s == "");
    e.app->player = "KUBA";
    CHECK(e.run(e.b, "APP^GETPLAYER()").s == "KUBA");
}

// ---- lifecycle -------------------------------------------------------------------

TEST_CASE("scene initialize: objects' ONINIT, __INIT__, then the scene's ONINIT (0x10005407)") {
    AppEnv e({{"EP", with(kLog, {"OBJECT=__INIT__", "__INIT__:TYPE=BEHAVIOUR", "__INIT__:CODE={LOG^SET([LOG+\"e\"]);}"})},
              {"APP", {"OBJECT=__INIT__", "__INIT__:TYPE=BEHAVIOUR", "__INIT__:CODE={}"}},
              {"B", {"OBJECT=B", "B:ONINIT={LOG^SET([LOG+\"S\"]);}",
                     "OBJECT=I", "I:TYPE=INTEGER", "I:ONINIT={LOG^SET([LOG+\"o\"]);}",
                     "OBJECT=__INIT__", "__INIT__:TYPE=BEHAVIOUR", "__INIT__:CODE={LOG^SET([LOG+\"n\"]);}"}}});
    REQUIRE(e.ep->current == e.b);
    // the episode's own __INIT__ never runs (CMC_Episode::initialize 0x10005542). onInit's
    // walk starts with the scene itself (its own table, CMC_Scene ctor 0x10080e50): ONINIT twice
    CHECK(e.str(e.ep, "LOG") == "SonS");
    CHECK(e.b->signalFlag("ONINIT"));
}

TEST_CASE("scene ONINIT needs its flag; an unhandled scene signal runs __NAME__ (CMC_Scene::onSignal 0x10001c71)") {
    AppEnv e({{"EP", with(kLog, {"OBJECT=__ONSIGNAL^X__", "__ONSIGNAL^X__:TYPE=BEHAVIOUR",
                                  "__ONSIGNAL^X__:CODE={LOG^SET([LOG+\"x\"]);}",
                                  "OBJECT=__ONINIT__", "__ONINIT__:TYPE=BEHAVIOUR",
                                  "__ONINIT__:CODE={LOG^SET([LOG+\"i\"]);}"})}});
    CHECK(e.str(e.ep, "LOG") == "");  // B has no ONINIT handler, so no flag and no signal
    e.run(e.b, "B^SEND(\"X\")");
    CHECK(e.str(e.ep, "LOG") == "x");
    CHECK(e.b->onSignal("ONSIGNAL^X"));
    CHECK(!e.b->onSignal("ONSIGNAL^Y"));
    // a plain object has no such fallback
    e.objects(e.b, {"OBJECT=I", "I:TYPE=INTEGER"});
    CHECK(!e.b->getObject("I")->onSignal("ONSIGNAL^X"));
}

TEST_CASE("scene switch: episode ONDONE, old objects done, the new scene's init; no scene ONDONE (0x100829b0)") {
    AppEnv e({{"EP", with(kLog, {"OBJECT=EP", "EP:ONDONE={LOG^SET([LOG+\"E\"]);}"})},
              {"B", {"OBJECT=B", "B:ONDONE={LOG^SET([LOG+\"b\"]);}",
                     "OBJECT=I", "I:TYPE=INTEGER", "I:ONDONE={LOG^SET([LOG+\"d\"]);}"}},
              {"C", {"OBJECT=J", "J:TYPE=INTEGER", "J:ONINIT={LOG^SET([LOG+\"c\"]);}"}}});
    REQUIRE(e.ep->signalFlag("ONDONE"));
    e.run(e.b, "EP^GOTO(\"C\")");
    e.app->domodal();
    CHECK(e.ep->current == e.c);
    CHECK(!e.b->loaded);
    CHECK(!e.b->getLocal("I"));
    CHECK(e.str(e.ep, "LOG").substr(0, 1) == "E");
    CHECK(e.str(e.ep, "LOG").back() == 'c');
    CHECK(e.str(e.ep, "LOG").find('b') == std::string::npos);
    CHECK(!e.b->signalFlag("ONDONE"));  // flushBehList
}

TEST_CASE("scene switch: +0x130 stays clear when the previous scene had the same music") {
    AppEnv e;
    e.c->music = "M.WAV";
    e.a->music = "M.WAV";
    e.run(e.b, "EP^GOTO(\"C\")");
    e.app->domodal();
    CHECK(e.c->musicToStart);
    e.run(e.c, "EP^GOTO(\"A\")");
    e.app->domodal();
    CHECK(!e.a->musicToStart);
}

TEST_CASE("application initialize: __INIT__ runs with its condition, then STARTWITH (0x100044a8)") {
    AppEnv e({{"APP", with(kLog, {"OBJECT=__INIT__", "__INIT__:TYPE=BEHAVIOUR", "__INIT__:CODE={LOG^SET([LOG+\"a\"]);}"})},
              {"B", {"OBJECT=I", "I:TYPE=INTEGER", "I:ONINIT={LOG^SET([LOG+\"b\"]);}"}}});
    // B has no __INIT__ of its own: getObject walks up to the application's
    CHECK(e.str(e.app.get(), "LOG") == "aba");
    CHECK(e.app->current == e.ep);
    REQUIRE(e.app->history.size() == 1);
    CHECK(e.ep->history.size() == 1);
    CHECK(e.app->getLocal("RANDOM"));
}

TEST_CASE("application signals: ONUPGRADE in its list, ONEXIT not") {
    AppEnv e;
    auto n = e.app->signalNames();
    CHECK(std::find(n.begin(), n.end(), "ONUPGRADE") != n.end());
    CHECK(std::find(n.begin(), n.end(), "ONEXIT") == n.end());
    auto s = e.b->signalNames();
    CHECK(std::find(s.begin(), s.end(), "ONUPGRADE") == s.end());
}

// ---- follow ups --------------------------------------------------------------------

TEST_CASE("name table: CStringHashCode::set 0x100078e2 and getElements order through a rehash (0x1000315c)") {
    // sum of (1 << (i % 16)) + (i + 1) * c
    CHECK(objects::NameTable::hash("") == 0);
    CHECK(objects::NameTable::hash("A") == 1 + 65);
    CHECK(objects::NameTable::hash("AB") == (1 + 65) + (2 + 2 * 66));
    CHECK(objects::NameTable::hash("\xb1") == 1 - 79);  // signed char
    objects::NameTable t(2, 1.0);
    objects::Object* p[3] = {(objects::Object*)0x10, (objects::Object*)0x20, (objects::Object*)0x30};
    t.put("B", p[0]);  // 1 + 66 = 67
    t.put("A", p[1]);  // 66
    CHECK(t.elements() == std::vector<objects::Object*>{p[0], p[1]});
    // the third put doubles to 4 buckets and re-puts bucket by bucket: A (66 % 4 = 2) before
    // B (67 % 4 = 3)
    t.put("C", p[2]);
    CHECK(t.elements() == std::vector<objects::Object*>{p[1], p[0], p[2]});
    t.remove(p[1]);
    CHECK(t.elements() == std::vector<objects::Object*>{p[0], p[2]});
    CHECK(t.size() == 2);
}

TEST_CASE("containers: the name table follows addObject / removeObject (0x100054c5, 0x10001a00)") {
    AppEnv e;
    e.objects(e.b, {"OBJECT=I", "I:TYPE=INTEGER", "OBJECT=J", "J:TYPE=INTEGER", "OBJECT=K", "K:TYPE=INTEGER"});
    int n = e.b->tableSize();
    e.run(e.b, "B^REMOVE(\"J\")");
    CHECK(e.b->tableSize() == n - 1);
    e.objects(e.b, {"OBJECT=I", "I:TYPE=INTEGER"});  // the same name again: the old one leaves first
    CHECK(e.b->elements().back()->name() == "I");
    CHECK(e.b->tableSize() == n - 1);
    CHECK(e.run(e.b, "B^GETELEMENTSNO()").i == n - 1);
}

TEST_CASE("PAUSE / RESUME: playing sounds pause, paused ones resume (CSoundManager 0x100057c7 / 0x100014e7)") {
    AppEnv e;
    auto pcm = std::make_shared<audio::Pcm>();
    pcm->rate = 1000;
    pcm->samples.assign(5000, 0);
    engine::SoundPlayer playing(e.clk, nullptr, &e.eng.sounds()), idle(e.clk, nullptr, &e.eng.sounds());
    playing.setData(pcm);
    idle.setData(pcm);
    playing.play();
    CHECK(playing.isPlaying());
    e.run(e.b, "B^PAUSE()");
    CHECK(playing.isPaused());
    CHECK(!idle.isPaused());
    e.run(e.b, "B^RESUME()");
    CHECK(playing.isPlaying());
    e.run(e.b, "B^PAUSE()");
    e.run(e.b, "B^RESUMEONLY(\"NOPE\")");  // the sounds resume whatever the group
    CHECK(playing.isPlaying());
}

TEST_CASE("language: the system LANGID upper cased through the table (CLanguageOSVer ctor 0x100043bd)") {
    CHECK(engine::Application::languageFor("0415", 9) == 1);
    CHECK(engine::Application::languageFor("040E", 9) == 6);
    CHECK(engine::Application::languageFor("040e", 9) == 9);
    CHECK(engine::Application::languageFor("", 3) == 3);
    ::setenv("BLOOMOO_LANGID", "040e", 1);
    {
        AppEnv e;
        CHECK(e.run(e.b, "APP^GETLANGUAGE()").s == "HUN");
    }
    ::setenv("BLOOMOO_LANGID", "0409", 1);
    {
        AppEnv e;
        CHECK(e.run(e.b, "APP^GETLANGUAGE()").s == "");
    }
    ::unsetenv("BLOOMOO_LANGID");
}

TEST_CASE("scene unload: the parents' objects drop handlers the scene attached (onSubSceneDone 0x10007978)") {
    AppEnv e;
    e.objects(e.ep, {"OBJECT=I", "I:TYPE=INTEGER", "OBJECT=BE", "BE:TYPE=BEHAVIOUR", "BE:CODE={}"});
    e.objects(e.b, {"OBJECT=BS", "BS:TYPE=BEHAVIOUR", "BS:CODE={}"});
    e.run(e.b, "I^ADDBEHAVIOUR(\"ONSIGNAL^X\",\"BS\")");
    e.run(e.ep, "I^ADDBEHAVIOUR(\"ONSIGNAL^Y\",\"BE\")");
    e.run(e.b, "APP^ADDBEHAVIOUR(\"ONSIGNAL^Z\",\"BS\")");
    e.run(e.b, "A^ADDBEHAVIOUR(\"ONSIGNAL^W\",\"BS\")");  // the scene runner: owner is A itself
    auto* i = e.ep->getObject("I");
    e.run(e.b, "EP^GOTO(\"C\")");
    e.app->domodal();
    CHECK(!i->hasHandler("ONSIGNAL^X"));
    CHECK(i->hasHandler("ONSIGNAL^Y"));
    CHECK(!e.app->hasHandler("ONSIGNAL^Z"));  // through the structure parser's table
    CHECK(e.a->hasHandler("ONSIGNAL^W"));
}

#ifndef _WIN32
#include <csignal>
#include <functional>
#include <sys/wait.h>
#include <unistd.h>
namespace {
bool sceneAbortsStrict(const std::function<void()>& fn) {
    pid_t pid = fork();
    if (pid == 0) {
        std::signal(SIGABRT, SIG_DFL);
        std::freopen("/dev/null", "w", stderr);  // keep the FILE alive: strictCrash still prints to it
        objects::strictMode() = true;
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFSIGNALED(st) && WTERMSIG(st) == SIGABRT;
}
}

TEST_CASE("name table: a negative hash (bytes >= 0x80) is folded into range, strict aborts (put 0x100062b7)") {
    objects::NameTable t(4, 1.0);
    auto* p = (objects::Object*)0x10;
    // "\xb1": 1 + 1 * -79 = -78, -78 % 4 = -2 in idiv: folded to 2
    t.put("\xb1", p);
    CHECK(t.size() == 1);
    CHECK(t.elements().front() == p);
    t.remove(p);
    CHECK(t.size() == 0);
    CHECK(sceneAbortsStrict([] {
        objects::NameTable s(4, 1.0);
        s.put("\xb1", nullptr);
    }));
    CHECK(!sceneAbortsStrict([] {
        objects::NameTable s(4, 1.0);
        s.put("A", nullptr);
    }));
}
#endif

TEST_CASE("scene background: none -> the (7,7,7) screen surface, a missing file keeps the old one (0x100032ce)") {
    AppEnv e;
    // B has no BACKGROUND
    REQUIRE(e.eng.canvas().background());
    CHECK(e.eng.canvas().background()->w == e.eng.canvas().width);
    CHECK(e.eng.canvas().background()->px[0] == 0x0020);
    e.c->background = "NOPE.IMG";
    e.run(e.b, "EP^GOTO(\"C\")");
    e.app->domodal();
    // CUnit6::done dropped the old one at B's unload; the failed load leaves none
    CHECK(!e.eng.canvas().background());
}

TEST_CASE("getMCApplication: scene -> parent's parent, episode -> parent, application -> itself") {
    AppEnv e;
    CHECK(e.b->application() == e.app.get());
    CHECK(e.ep->application() == e.app.get());
    CHECK(e.app->application() == e.app.get());
}

TEST_CASE("structure parser: STARTWITH exact or the first scene, DEMO renamed GAME, scenes under the application (0x1000109b)") {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    auto def = script::parseCnvLines({
        "OBJECT=DEMO", "DEMO:TYPE=APPLICATION", "DEMO:EPISODES=E1,E2", "DEMO:SCENES=S", "DEMO:STARTWITH=E1",
        "OBJECT=E1", "E1:TYPE=EPISODE", "E1:SCENES=A,B",
        "OBJECT=E2", "E2:TYPE=EPISODE", "E2:SCENES=C", "E2:STARTWITH=c",
        "OBJECT=A", "A:TYPE=SCENE", "OBJECT=B", "B:TYPE=SCENE", "OBJECT=C", "C:TYPE=SCENE",
        "OBJECT=S", "S:TYPE=SCENE",
    });
    auto app = engine::loadApplication(eng, def);
    REQUIRE(app);
    CHECK(app->name() == "GAME");
    REQUIRE(app->subs.size() == 3);  // E1, E2, then S (+0xf8)
    CHECK(app->subs[2]->name() == "S");
    CHECK(app->subs[0]->start == app->subs[0]->subs[0]);  // no STARTWITH: the first scene
    CHECK(app->subs[1]->start == app->subs[1]->subs[0]);  // "c" misses (exact), so the first
    CHECK(app->start == app->subs[0]);
    app->initialize(nullptr);
    CHECK(app->current == app->subs[0]);
    CHECK(app->subs[0]->current->name() == "A");
}

TEST_CASE("structure parser: STARTWITH through the parser, the first of +0xf8 when it finds nothing (0x10036bc0, 0x10058880)") {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    auto def = script::parseCnvLines({"OBJECT=APP", "APP:TYPE=APPLICATION", "APP:EPISODES=E1,E2", "APP:STARTWITH=e1",
                                      "OBJECT=E1", "E1:TYPE=EPISODE", "E1:SCENES=A", "E1:STARTWITH=X",
                                      "OBJECT=E2", "E2:TYPE=EPISODE", "E2:SCENES=B",
                                      "OBJECT=A", "A:TYPE=SCENE", "OBJECT=B", "B:TYPE=SCENE", "OBJECT=X", "X:TYPE=SCENE"});
    auto app = engine::loadApplication(eng, def);
    // "e1" misses (exact): the first episode
    REQUIRE(app->start == app->subs[0]);
    // X is no scene of E1 but the parser made it: E1 starts with it
    CHECK(app->subs[0]->start->name() == "X");
    // an empty STARTWITH is looked up too and finds nothing: the first scene
    CHECK(app->subs[1]->start == app->subs[1]->subs[0]);
    CHECK(app->initialize(nullptr));
    CHECK(app->current == app->subs[0]);
    CHECK(app->subs[0]->current->name() == "X");
}

TEST_CASE("typeToString 0x100039c2: the dll's names, the decimal number for the rest (default 0x10075dc7)") {
    CHECK(objects::typeToString(objects::TCanvasObserver) == "CANVAS OBSERVER");
    CHECK(objects::typeToString(objects::TComplexCondition) == "COMPLEX CONDITION");
    CHECK(objects::typeToString(objects::TRandom) == "RANDOM");
    // 0x10075dbb assigns "FILTER", then falls into the default's CXString::toString 0x100066ae
    CHECK(objects::typeToString(2014) == "2014");
    CHECK(objects::typeToString(objects::TGroup) == "3000");
    CHECK(objects::typeToString(objects::TClass) == "3004");
    CHECK(objects::typeToString(objects::TEditBox) == "2009");
    CHECK(objects::typeToString(objects::TArray) == "ARRAY");
}

TEST_CASE("loadCnv: without its own definition a scene looks its handlers' behaviours up again (initializeBehaviours null)") {
    const std::vector<std::string> bfile = {"OBJECT=BS", "BS:TYPE=BEHAVIOUR", "BS:CODE={}"};
    AppEnv e({{"B", bfile}});
    auto* bs1 = dynamic_cast<objects::Behaviour*>(e.b->getLocal("BS"));
    REQUIRE(bs1);
    e.b->addHandler("ONSIGNAL^X", bs1, {}, e.ep);  // an owner that survives B's unload
    e.run(e.b, "EP^GOTO(\"C\")");
    e.app->domodal();
    e.put("B", bfile);
    e.run(e.c, "EP^GOTO(\"B\")");
    e.app->domodal();
    auto* bs2 = dynamic_cast<objects::Behaviour*>(e.b->getLocal("BS"));
    REQUIRE(bs2);
    CHECK(e.b->hasHandler("ONSIGNAL^X"));
    CHECK(e.b->signalFlag("ONSIGNAL"));
    CHECK(e.b->onSignal("ONSIGNAL^X"));  // runs the new BS, not the freed one
}

TEST_CASE("initializeBehaviours: a property naming a non behaviour still makes an entry") {
    AppEnv e;
    e.objects(e.b, {"OBJECT=I", "I:TYPE=INTEGER", "OBJECT=J", "J:TYPE=INTEGER", "J:ONCHANGED=I"});
    auto* j = e.b->getObject("J");
    CHECK(j->hasHandler("ONCHANGED"));
    CHECK(j->signalFlag("ONCHANGED"));
}

#include "engine/runtime.h"
#include "platform/vfs.h"

#include <filesystem>
#include <fstream>

TEST_CASE("RELOAD: CApplication::domodal 0x1000270c loads the next game from its directory under the root") {
    namespace fs = std::filesystem;
    auto root = fs::temp_directory_path() / "bloomoo_test_reload";
    fs::remove_all(root);
    auto writeDef = [](const fs::path& dir, const std::string& app) {
        fs::create_directories(dir / "dane");
        std::ofstream(dir / "dane" / "application.def")
            << "OBJECT=" << app << "\n" << app << ":TYPE=APPLICATION\n" << app
            << ":EPISODES=EP\n" << app << ":STARTWITH=EP\nOBJECT=EP\nEP:TYPE=EPISODE\nEP:SCENES=S\n"
            << "OBJECT=S\nS:TYPE=SCENE\n";
    };
    writeDef(root, "FIRST");
    writeDef(root / "NEXT", "SECOND");
    REQUIRE(platform::vfs().mount(root.string()));
    engine::ManualClock clk;
    engine::Runtime rt(&clk);
    REQUIRE(rt.boot());
    REQUIRE(rt.app());
    CHECK(rt.app()->name() == "FIRST");
    script::Ctx ctx;
    ctx.cont = rt.currentScene();
    // a directory that is not there: everything goes on, asked again each pass
    script::runText("FIRST^RELOAD(\"NOPE\")", ctx);
    CHECK(rt.frame(false));
    CHECK(rt.app()->name() == "FIRST");
    CHECK(rt.app()->nextGame == "NOPE");
    script::runText("FIRST^RELOAD(\"NEXT\")", ctx);
    CHECK(rt.frame(false));  // the window loop goes on
    REQUIRE(rt.app());
    CHECK(rt.app()->name() == "SECOND");
    REQUIRE(rt.currentScene());
    CHECK(rt.currentScene()->name() == "S");
    fs::remove_all(root);
#ifdef BLOOMOO_GAME_DIR
    platform::vfs().mount(BLOOMOO_GAME_DIR);
#endif
}

TEST_CASE("scene initialize 0x10005407 sets its episode's and the application's getScene (+0x3c): @GETCURRENTSCENE, @RETURN") {
    // setScene 0x10001bb8 at 0x100826e7 / 0x100826fd; @GETCURRENTSCENE 0x10056850 and @RETURN
    // 0x10054d20 go through container->getScene()
    AppEnv e({}, false);
    CHECK(e.run(e.app.get(), "@GETCURRENTSCENE()").s == "APP");  // its own until a scene loads
    e.app->initialize(nullptr);
    CHECK(e.run(e.ep, "@GETCURRENTSCENE()").s == "B");
    CHECK(e.run(e.app.get(), "@GETCURRENTSCENE()").s == "B");
    CHECK(e.run(e.b, "@GETCURRENTSCENE()").s == "B");
    e.run(e.app.get(), "@RETURN(\"x\")");
    CHECK(e.b->getObject("__RETURN__"));
    CHECK(!e.app->getObject("__RETURN__"));
}

TEST_CASE("APPLICATION RUN 0x1000340e: the behaviour runs for the application (0x10038756)") {
    AppEnv e;
    e.objects(e.b, with(kLog, {"OBJECT=BS", "BS:TYPE=BEHAVIOUR", "BS:CODE={STMP^SET(THIS^GETNAME());LOG^SET([LOG+STMP]);}", "OBJECT=STMP", "STMP:TYPE=STRING"}));
    e.run(e.b, "APP^RUN(\"BS\",\"RUN\")");
    e.run(e.b, "B^RUN(\"BS\",\"RUN\")");
    CHECK(e.str(e.b, "LOG") == "APPB");
}

TEST_CASE("scene tree tables: each container in its own table, setParent adds the parent and its parent (0x10080e50, 0x10026190)") {
    AppEnv e({}, false);
    auto names = [](const Container* c) {
        std::string s;
        for (auto* o : c->objects()) s += o->name() + ",";
        return s;
    };
    CHECK(names(e.a) == "A,EP,");
    CHECK(names(e.ep) == "EP,A,B,C,APP,");
    CHECK(names(e.ep2) == "EP2,D,APP,");
    CHECK(names(e.app.get()) == "APP,A,B,C,D,");
    // from the application the episodes are not found, the scenes are
    CHECK(e.app->getObject("EP") == nullptr);
    CHECK(e.app->getObject("D") == e.d);
    CHECK(e.a->getObject("APP") == e.app.get());
    // the entries leave +0x3c alone: the scenes keep their parent as container here
    CHECK(e.a->container() == e.ep);
    e.app->initialize(nullptr);
    // B's first visit: itself and EP besides its cnv objects
    CHECK(e.run(e.b, "B^GETELEMENTSNO()").i == 2);
    e.objects(e.ep, with(kLog, {"OBJECT=BE", "BE:TYPE=BEHAVIOUR", "BE:CODE={LOG^SET([LOG+\"E\"]);}"}));
    e.run(e.b, "EP^ADDBEHAVIOUR(\"ONDONE\",\"BE\")");
    e.run(e.b, "EP^GOTO(\"C\")");
    e.app->domodal();
    // CMC_Episode::unload is not called between scenes; B's container unload calls done on EP
    CHECK(e.str(e.ep, "LOG") == "E");
    CHECK(names(e.b) == "");
    // a second visit has only the cnv's objects
    e.run(e.c, "EP^GOTO(\"B\")");
    e.app->domodal();
    CHECK(e.run(e.b, "B^GETELEMENTSNO()").i == 0);
}

TEST_CASE("scene tree tables: a cnv object named like its scene deletes the scene's entry, strict stops (addObject 0x10023050)") {
    CHECK(sceneAbortsInStrictMode([] { AppEnv e({{"B", {"OBJECT=B", "B:TYPE=INTEGER"}}}); }));
    AppEnv e({{"B", {"OBJECT=B", "B:TYPE=INTEGER"}}});
    CHECK(e.b->getLocal("B")->type() == objects::TInteger);
}

TEST_CASE("structure parser: a scene listed twice is one object, added twice; a missing one is setParent on null (0x10058880)") {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    auto load = [&](const std::string& scenes) {
        auto def = script::parseCnvLines({"OBJECT=APP", "APP:TYPE=APPLICATION", "APP:EPISODES=E1,E2",
                                          "OBJECT=E1", "E1:TYPE=EPISODE", "E1:SCENES=" + scenes,
                                          "OBJECT=E2", "E2:TYPE=EPISODE", "E2:SCENES=A",
                                          "OBJECT=A", "A:TYPE=SCENE", "OBJECT=B", "B:TYPE=SCENE"});
        return engine::loadApplication(eng, def);
    };
    CHECK(sceneAbortsInStrictMode([&] { load("A,NOPE"); }));
    CHECK(sceneAbortsInStrictMode([&] { load("A,A"); }));
    auto app = load("A,B");
    engine::SceneBase *e1 = app->subs[0], *e2 = app->subs[1];
    // A is shared: E2's setParent took it over, E1 still lists it
    CHECK(e1->subs[0] == e2->subs[0]);
    CHECK(e1->subs[0]->parent() == e2);
    CHECK(e1->getLocal("A") == e2->subs[0]);
    // its own table lost E1 and got E2
    CHECK(!e2->subs[0]->getLocal("E1"));
    CHECK(e2->subs[0]->getLocal("E2") == e2);
}

TEST_CASE("application delete: ONDONE and the episode's unload, the container's unload, +0xf8 deleted, then CMC_Scene::unload (0x10037bb0, 0x10059210, 0x10084310)") {
    struct Rec : engine::Engine {
        using Engine::Engine;
        std::string order;
        void onSceneUnloading(objects::Container* s) override { order += s->name() + ","; }
    };
    engine::ManualClock clk;
    Rec eng{&clk};
    auto def = script::parseCnvLines({
        "OBJECT=APP", "APP:TYPE=APPLICATION", "APP:EPISODES=EP,EP2", "APP:STARTWITH=EP",
        "OBJECT=EP", "EP:TYPE=EPISODE", "EP:SCENES=A,B,C", "EP:STARTWITH=B",
        "OBJECT=EP2", "EP2:TYPE=EPISODE", "EP2:SCENES=D",
        "OBJECT=A", "A:TYPE=SCENE", "OBJECT=B", "B:TYPE=SCENE", "OBJECT=C", "C:TYPE=SCENE",
        "OBJECT=D", "D:TYPE=SCENE", "OBJECT=Z", "Z:TYPE=SCENE",
    });
    auto app = engine::loadApplication(eng, def);
    app->initialize(nullptr);
    REQUIRE(app->subs[0]->current->name() == "B");
    app.reset();
    // B as the current scene, then every scene of each episode, the episode, the application.
    // Z is in no list: never deleted
    CHECK(eng.order == "B,A,B,C,EP,D,EP2,APP,");
}

TEST_CASE("application delete: a scene in two lists is deleted twice, strict stops (0x10059210)") {
    CHECK(sceneAbortsInStrictMode([] {
        engine::ManualClock clk;
        engine::Engine eng{&clk};
        auto def = script::parseCnvLines({"OBJECT=APP", "APP:TYPE=APPLICATION", "APP:EPISODES=E1,E2",
                                          "OBJECT=E1", "E1:TYPE=EPISODE", "E1:SCENES=A",
                                          "OBJECT=E2", "E2:TYPE=EPISODE", "E2:SCENES=A", "OBJECT=A", "A:TYPE=SCENE"});
        auto app = engine::loadApplication(eng, def);
        app.reset();
    }));
}

TEST_CASE("CNVLOADER: type 12000 (CMC_CNVLoader ctor 0x1004e800, push 0x2ee0), typeToString's default the number") {
    AppEnv e;
    objects::Object* l = e.app->getLocal("CNVLOADER");
    REQUIRE(l);
    CHECK(l->type() == 12000);
    CHECK(objects::typeToString(l->type()) == "12000");
}

TEST_CASE("scene unload: saveStats puts Time and Played under the scene's name, then CMC_Mouse::reset(true) (0x100829b0, 0x10084150)") {
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_scene_stats";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
    platform::vfs().put("bloomoo.ini", "[MAIN]\r\nINI=Stats.ini\r\n");
    objects::iniPut("B", "Time", "100");
    objects::iniPut("B", "Played", "2");
    {
        AppEnv e({}, false);
        e.clk.t = 5000;
        e.app->initialize(nullptr);
        REQUIRE(e.ep->current == e.b);
        CHECK(e.b->statsStart == 5);
        e.eng.input().setClipRect(gfx::Rect{10, 10, 100, 100});
        e.clk.t = 65999;
        e.run(e.b, "EP^GOTO(\"C\")");
        e.app->domodal();
        CHECK(objects::iniGet("B", "Time") == "160");
        CHECK(objects::iniGet("B", "Played") == "3");
        CHECK(e.b->statsStart == 0);
        CHECK(e.eng.input().mouseClip.x1 == 0);
        CHECK(!e.eng.input().clipOn);
        // a scene not visited since: both put as they are
        CHECK(objects::iniGet("A", "Time") == "");
        e.clk.t = 69000;
    }
    // the delete unloads every scene again: unvisited ones get 0 and 0, C its 4 seconds
    CHECK(objects::iniGet("A", "Time") == "0");
    CHECK(objects::iniGet("A", "Played") == "0");
    CHECK(objects::iniGet("C", "Time") == "4");
    CHECK(objects::iniGet("C", "Played") == "1");
    CHECK(objects::iniGet("B", "Played") == "3");
    CHECK(objects::iniGetInt("B", "Time") == 160);
    objects::iniPut("X", "N", " -0x10z");
    CHECK(objects::iniGetInt("X", "N") == -16);
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir("");
}

TEST_CASE("RESTART of an episode without scenes reads +0xf8[0] unchecked, strict stops (CMC_Scene::restart 0x10082b60)") {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    auto def = script::parseCnvLines({"OBJECT=APP", "APP:TYPE=APPLICATION", "APP:EPISODES=E",
                                      "OBJECT=E", "E:TYPE=EPISODE"});
    auto app = engine::loadApplication(eng, def);
    engine::SceneBase* ep = app->subs[0];
    CHECK(sceneAbortsInStrictMode([&] { ep->restart(); }));
    ep->restart();
    CHECK(ep->pending == nullptr);
}

TEST_CASE("REMOVE / REMOVECLONES go through the scene: an object of a parent is freed while listed there, strict stops (0x100852c0, 0x10085390)") {
    CHECK(sceneAbortsInStrictMode([] {
        AppEnv e;
        e.objects(e.ep, {"OBJECT=K", "K:TYPE=INTEGER"});
        e.run(e.b, "B^REMOVE(\"K\")");
    }));
    CHECK(sceneAbortsInStrictMode([] {
        AppEnv e;
        e.objects(e.ep, {"OBJECT=K", "K:TYPE=INTEGER"});
        e.run(e.ep, "K^CLONE(1)");
        e.run(e.b, "B^REMOVECLONES(\"K\",-1,-1)");
    }));
    AppEnv e;
    e.objects(e.b, {"OBJECT=J", "J:TYPE=INTEGER"});
    e.run(e.b, "B^REMOVE(\"J\")");
    CHECK(!e.b->getLocal("J"));
}

TEST_CASE("scene onSignal: a __NAME__ object that is no behaviour gets its own vt 0xa0, strict stops (0x10084010)") {
    CHECK(sceneAbortsInStrictMode([] {
        AppEnv e({{"EP", {"OBJECT=__ONSIGNAL^X__", "__ONSIGNAL^X__:TYPE=INTEGER"}}});
        e.b->onSignal("ONSIGNAL^X");
    }));
    AppEnv e({{"EP", {"OBJECT=__ONSIGNAL^X__", "__ONSIGNAL^X__:TYPE=INTEGER"}}});
    CHECK(e.b->onSignal("ONSIGNAL^X"));
}

TEST_CASE("RESUMEONLY of an object that is no group: read as one by CAnimationManager::resume, strict stops (0x10085990)") {
    CHECK(sceneAbortsInStrictMode([] {
        AppEnv e;
        e.objects(e.b, {"OBJECT=K", "K:TYPE=INTEGER"});
        e.run(e.b, "B^PAUSE()");
        e.run(e.b, "B^RESUMEONLY(\"K\")");
    }));
}

TEST_CASE("DLLS: a module type is made only by a scene whose DLLS names the module, while it is loaded (resolveEx 0x10083990, resolveDLLs 0x100837a0)") {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    eng.registerType("MODTYPE", 5, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<objects::Object> {
        return std::make_unique<objects::Object>(c, e->name, 7777);
    });
    eng.registerModuleType("MODTYPE", "MODULE");
    auto def = script::parseCnvLines({"OBJECT=APP", "APP:TYPE=APPLICATION", "APP:EPISODES=EP",
                                      "OBJECT=EP", "EP:TYPE=EPISODE", "EP:SCENES=A,B",
                                      "OBJECT=A", "A:TYPE=SCENE", "A:DLLS=X,module",
                                      "OBJECT=B", "B:TYPE=SCENE"});
    auto app = engine::loadApplication(eng, def);
    engine::SceneBase *a = app->subs[0]->subs[0], *b = app->subs[0]->subs[1];
    auto file = cnv({"OBJECT=M", "M:TYPE=MODTYPE"});
    eng.putPreparsed(a->cnvPath(), file);
    eng.putPreparsed(b->cnvPath(), file);
    CHECK(!a->hasModule("MODULE"));
    app->initialize(nullptr);  // A first
    REQUIRE(app->subs[0]->current == a);
    CHECK(a->getLocal("M"));
    app->subs[0]->switchTo(b);
    CHECK(!a->hasModule("MODULE"));
    CHECK(!b->getLocal("M"));
}

TEST_CASE("CREATEOBJECT VGO: named, initializeBehaviours with no element, then added to the scene (CMC_Scene::createObject 0x10083440)") {
    AppEnv e;
    e.run(e.b, "B^CREATEOBJECT(\"VGO\",\"V1\")");
    objects::Object* v = e.b->getLocal("V1");
    REQUIRE(v);
    CHECK(v->type() == objects::TVirtualGfx);
    CHECK(v->container() == e.b);
    CHECK(v->tmpBehList().empty());
}

TEST_CASE("handler keys: +0x2c's getKeys order, buckets of CStringHashCode % 101, put order in a bucket, rehash past 75 (0x1002b030, 0x1002a680)") {
    AppEnv e;
    e.objects(e.b, {"OBJECT=K", "K:TYPE=INTEGER", "OBJECT=BK", "BK:TYPE=BEHAVIOUR", "BK:CODE={}"});
    objects::Object* k = e.b->getLocal("K");
    auto* beh = dynamic_cast<objects::Behaviour*>(e.b->getLocal("BK"));
    std::vector<std::string> keys;
    for (int i = 0; i < 80; i++) keys.push_back("ONCHANGED^" + std::to_string(i));
    for (auto& s : keys) k->addHandler(s, beh);
    // the expected order: the same put sequence through a table of 101 doubling at 75
    objects::KeyTable t;
    t.create(0x65, 0.75);
    for (auto& s : keys) t.put(s);
    CHECK(k->handlerKeyOrder() == t.keys());
    CHECK(k->handlerKeyOrder().size() == 80);
    // the map's order is not the dll's
    std::vector<std::string> sorted = keys;
    std::sort(sorted.begin(), sorted.end());
    CHECK(k->handlerKeyOrder() != sorted);
    e.run(e.b, "K^REMOVEALLBEHAVIOURS()");
    CHECK(k->handlerKeyOrder().empty());
}

#include "objects/archive.h"
#include "objects/condition.h"
#include "objects/filter.h"
#include "objects/misc.h"
#include "objects/path.h"
#include "objects/queue.h"
#include "objects/vector.h"

TEST_CASE("CMC_Object::serialize 0x100788b0: name and key count; the first key's CXVector read as a CXPair crashes") {
    AppEnv e;
    e.objects(e.b, {"OBJECT=K", "K:TYPE=INTEGER", "OBJECT=BK", "BK:TYPE=BEHAVIOUR", "BK:CODE={}"});
    objects::Object* k = e.b->getLocal("K");
    auto* beh = dynamic_cast<objects::Behaviour*>(e.b->getLocal("BK"));
    objects::XArchive ar;
    k->serializeBase(ar);  // no table: the name and 0
    objects::XArchive want;
    want.putString("K");
    want.putInt(0);
    CHECK(ar.data == want.data);
    k->addHandler("ONCHANGED^1", beh);
    CHECK(sceneAbortsInStrictMode([&] {
        objects::XArchive a2;
        k->serializeBase(a2);
    }));
    if (!objects::strictMode()) {
        objects::XArchive a3;
        k->serializeBase(a3);
        objects::XArchive w3;
        w3.putString("K");
        w3.putInt(1);
        w3.putString("ONCHANGED^1");
        CHECK(a3.data == w3.data);
    }
    // loading: a new table of CXPairs, the name read back
    objects::XArchive in;
    in.putString("NEWNAME");
    in.putInt(2);
    in.putString("ONA");
    in.putString("BEH1");
    in.putInt(2);
    in.putString("p1");
    in.putString("p2");
    in.putString("ONB");
    in.putString("BEH2");
    in.putInt(0);
    in.storing = false;
    k->serializeBase(in);
    CHECK(k->name() == "NEWNAME");
    REQUIRE(k->serialPairs().size() == 2);
    CHECK(k->serialPairs()[0].behName == "BEH1");
    CHECK(k->serialPairs()[0].params == std::vector<std::string>{"p1", "p2"});
    CHECK_FALSE(k->serialPairs()[1].hasParams);
    CHECK(k->handlerKeyOrder().size() == 2);
    CHECK_FALSE(k->hasHandler("ONCHANGED^1"));  // the old table is gone from +0x2c
    k->setName("K");
}

TEST_CASE("clone(obj) 0x10078310: the copy's +0x2c is CHashtable(0xb, 0.75) in the source's key order, no ONINIT") {
    AppEnv e;
    e.objects(e.b, {"OBJECT=K", "K:TYPE=INTEGER", "OBJECT=BK", "BK:TYPE=BEHAVIOUR", "BK:CODE={}"});
    objects::Object* k = e.b->getLocal("K");
    auto* beh = dynamic_cast<objects::Behaviour*>(e.b->getLocal("BK"));
    std::vector<std::string> keys{"ONINIT"};
    for (int i = 0; i < 12; i++) keys.push_back("ONCHANGED^" + std::to_string(i * 7));
    for (auto& s : keys) k->addHandler(s, beh);
    e.run(e.b, "K^CLONE(1)");
    objects::Object* c = e.b->getLocal("K_1");
    REQUIRE(c);
    objects::KeyTable t;
    t.create(0xb, 0.75);
    for (auto& s : k->handlerKeyOrder())
        if (s != "ONINIT") t.put(s);
    CHECK(c->handlerKeyOrder() == t.keys());
    CHECK(c->handlerKeyOrder().size() == 12);
    CHECK_FALSE(c->hasHandler("ONINIT"));
    // only ONINIT: the clone's table is deleted
    e.objects(e.b, {"OBJECT=J", "J:TYPE=INTEGER"});
    objects::Object* j = e.b->getLocal("J");
    j->addHandler("ONINIT", beh);
    e.run(e.b, "J^CLONE(1)");
    objects::Object* jc = e.b->getLocal("J_1");
    REQUIRE(jc);
    CHECK_FALSE(jc->handlerTableExists());
}

TEST_CASE("the RUN wrapper 0x100847f0: getRunner 0x10003607 by type, else vt 0x64 (null for every CMC_ class)") {
    CHECK(objects::factoryRunner(objects::TInteger));
    CHECK(objects::factoryRunner(objects::TCnvLoader));
    CHECK(objects::factoryRunner(objects::TBehaviour));
    CHECK_FALSE(objects::factoryRunner(objects::TNetPeer));
    CHECK_FALSE(objects::factoryRunner(5));
    CHECK_FALSE(objects::factoryRunner(0x271d));
}

// the name and an empty +0x2c: what CMC_Object::serialize stores for an object without handlers
static void serialBase(objects::XArchive& w, const std::string& name) {
    w.putString(name);
    w.putInt(0);
}

TEST_CASE("STOREBINARY: application.bin and a NAME.bin per scene (storeBinary 0x100376b0, CMC_Scene / CMC_Episode / CMC_Application::serialize)") {
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_storebinary";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
    {
        AppEnv e;
        e.objects(e.b, {"OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=7"});
        e.b->music = "M.WAV";
        CHECK(e.run(e.b, "APP^STOREBINARY()").isNull());
        auto bin = platform::vfs().readPlain("application.bin");
        REQUIRE(bin);
        // the application, its +0xf8 count and getSubId(start), each episode (its count, the
        // start's index), each scene's own part: the name, the key count, PATH
        objects::XArchive w;
        serialBase(w, "APP");
        w.putString("");
        w.putInt(2);
        w.putInt(0);
        serialBase(w, "EP");
        w.putString("");
        w.putInt(3);
        w.putInt(1);
        for (const char* n : {"A", "B", "C"}) {
            serialBase(w, n);
            w.putString("");
        }
        serialBase(w, "EP2");
        w.putString("");
        w.putInt(1);
        w.putInt(0);
        serialBase(w, "D");
        w.putString("");
        CHECK(*bin == w.data);
        // B's own file: DLLS, BACKGROUND, MUSIC, the +0x4c count, then type and vt 0x98 of every
        // object but the scenes, the random object, SYSTEM and CNVLOADER
        auto bb = platform::vfs().readPlain("b.bin");
        REQUIRE(bb);
        objects::XArchive wb;
        wb.putString("");
        wb.putString("");
        wb.putString("M.WAV");
        wb.putInt((int32_t)e.b->objects().size());
        int written = 0;
        for (objects::Object* o : e.b->objects()) {
            int t = o->type();
            if (t == 1000 || t == 0x3e9 || t == 0x3ea || t == 0x66 || t == 11000 || t == 12000) continue;
            wb.putInt(t);
            o->archive(wb);
            written++;
        }
        CHECK(written >= 1);
        CHECK(*bb == wb.data);
        objects::XArchive wi;
        e.b->getLocal("I")->archive(wi);
        CHECK(bb->find(wi.data) != std::string::npos);
        for (const char* f : {"app.bin", "ep.bin", "ep2.bin", "a.bin", "c.bin", "d.bin"})
            CHECK(platform::vfs().readPlain(f));
        // a PATH whose folder is not under the current one: the "w+b" open fails, the first write
        // goes through the null FILE
        e.b->path = "GAME\\NOWHERE";
        CHECK(sceneAbortsInStrictMode([&] { e.app->storeBinary(); }));
        // and a name that leaves the start-up folder is refused
        e.b->path = "..\\..\\OUT";
        CHECK(sceneAbortsInStrictMode([&] { e.app->storeBinary(); }));
        if (!objects::strictMode()) {
            platform::vfs().remove("b.bin");
            e.app->storeBinary();
            CHECK_FALSE(platform::vfs().readPlain("b.bin"));
            CHECK(platform::vfs().readPlain("application.bin"));
        }
    }
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir("");
}

TEST_CASE("CMC_Application(CWindow*) (0x10037a40): preinitializeApplication reads application.bin instead of the def") {
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_appbin";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
    platform::vfs().putDir("dane");
    {
        AppEnv e({}, false);
        // no file: null, the def is parsed
        CHECK(!engine::loadApplicationBinary(e.eng, "dane/application.bin"));
        objects::XArchive in;
        serialBase(in, "BINAPP");
        in.putString("P");
        in.putInt(1);
        in.putInt(0);
        serialBase(in, "E1");
        in.putString("PE");
        in.putInt(0);
        in.putInt(-1);
        REQUIRE(platform::vfs().put("dane/application.bin", in.data));
        auto app = engine::loadApplicationBinary(e.eng, "dane/application.bin");
        REQUIRE(app);
        CHECK(app->binary);
        CHECK(app->type() == objects::TApplication);
        CHECK(app->name() == "BINAPP");
        REQUIRE(app->subs.size() == 1);
        CHECK(app->subs[0]->name() == "E1");
        // a binary scene's loadCnv reads its NAME.bin, which is not there: the fread on the null
        // FILE stops (portwave1)
        CHECK(sceneAbortsInStrictMode([&] { app->initialize(nullptr); }));
    }
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir("");
}

TEST_CASE("CMC_Scene::loadCnv 0x10081720, the binary branch: NAME.bin's objects by type, serialize, addObject, initializeBehaviours") {
    // unreachable in RiKN/RiKwA: no application.bin (portwave1)
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_loadcnvbin";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
    {
        AppEnv e;
        e.objects(e.b, {"OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=7", "OBJECT=T", "T:TYPE=STRING", "T:VALUE=hey"});
        e.b->music = "M.WAV";
        e.b->background = "BG.IMG";
        e.app->storeBinary();
        REQUIRE(platform::vfs().readPlain("b.bin"));
        engine::Scene s(e.eng, 0x3ea);
        s.setName("B");
        CHECK(s.binary);
        REQUIRE(s.loadCnvBinary());
        CHECK(s.music == "M.WAV");
        CHECK(s.background == "BG.IMG");
        REQUIRE(s.getLocal("I"));
        CHECK(s.getLocal("I")->value().toInt() == 7);
        REQUIRE(s.getLocal("T"));
        CHECK(s.getLocal("T")->value().toStr() == "hey");
        // no file: the first operator>> reads through the null FILE
        engine::Scene g(e.eng, 0x3ea);
        g.setName("NONE");
        CHECK(sceneAbortsInStrictMode([&] { g.loadCnvBinary(); }));
    }
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir("");
}

TEST_CASE("the binary loadCnv's plain ctors: EXPRESSION, FILTER, STATICFILTER, VECTOR, PATH, and a FIFO as a CMC_Lifo, a LIFO as a CMC_Fifo") {
    // N 0x1005a420 (""), 0x1005d160, 0x1008c1f0, 0x1009f350 (no source), 0x1007bc00, 0x1007cdb0 for 0x7e2 and
    // 0x1007cc30 for 0x7e3 (both CXFifoQuene). unreachable in RiKN/RiKwA: no application.bin (np7)
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_loadcnvbin2";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
    platform::vfs().putDir("");
    {
        AppEnv e;
        e.objects(e.b, {"OBJECT=V", "V:TYPE=VECTOR", "V:SIZE=2", "V:VALUE=1.5,2.5", "OBJECT=P", "P:TYPE=PATH",
                        "P:NODES=V", "OBJECT=Q", "Q:TYPE=FIFO", "OBJECT=L", "L:TYPE=LIFO", "OBJECT=SF",
                        "SF:TYPE=STATICFILTER", "SF:ACTION=ROTATE", "OBJECT=F", "F:TYPE=FILTER", "F:ACTION=FADEIN",
                        "OBJECT=X", "X:TYPE=EXPRESSION", "X:OPERAND1=1", "X:OPERATOR=ADD", "X:OPERAND2=2"});
        e.app->storeBinary();
        REQUIRE(platform::vfs().readPlain("b.bin"));
        engine::Scene s(e.eng, 0x3ea);
        s.setName("B");
        REQUIRE(s.loadCnvBinary());
        auto* v = dynamic_cast<objects::Vector*>(s.getLocal("V"));
        REQUIRE(v);
        CHECK(v->v == std::vector<double>{1.5, 2.5});
        auto* p = dynamic_cast<objects::Path*>(s.getLocal("P"));
        REQUIRE(p);
        REQUIRE(p->nodes.size() == 1);
        CHECK(p->node(0, "test") == v);
        CHECK(p->density == 1.0);
        // the stored FIFO comes back a CMC_Lifo (type 0x7e3), the LIFO a CMC_Fifo; both pop first in
        auto* q = dynamic_cast<objects::Queue*>(s.getLocal("Q"));
        auto* l = dynamic_cast<objects::Queue*>(s.getLocal("L"));
        REQUIRE(q);
        REQUIRE(l);
        CHECK(q->type() == objects::TLifo);
        CHECK(l->type() == objects::TFifo);
        CHECK_FALSE(q->lifoPop);
        CHECK_FALSE(l->lifoPop);
        auto* sf = dynamic_cast<objects::StaticFilter*>(s.getLocal("SF"));
        REQUIRE(sf);
        CHECK(sf->kind == objects::StaticFilter::Kind::Rotate);
        auto* f = dynamic_cast<objects::Filter*>(s.getLocal("F"));
        REQUIRE(f);
        REQUIRE(f->filter());
        CHECK(f->filter()->kind == objects::DynamicFilter::Kind::FadeIn);
        auto* x = dynamic_cast<objects::ExpressionObject*>(s.getLocal("X"));
        REQUIRE(x);
        CHECK(x->type() == objects::TExpression);
        // the "" ctor split no operand: calculate reads +0x54's first slot of an empty array
        CHECK(sceneAbortsInStrictMode([&] { (void)x->value(); }));
    }
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir("");
}

TEST_CASE("serialize loading: CMC_Application makes CMC_Episode(window), the episode CMC_Scene(window, 0x3ea), +0x13c / +0x138 unchecked") {
    AppEnv e({}, false);
    objects::XArchive in;
    serialBase(in, "NEWAPP");
    in.putString("P");
    in.putInt(1);  // one episode
    in.putInt(0);
    serialBase(in, "E1");
    in.putString("PE");
    in.putInt(2);  // two scenes
    in.putInt(1);
    serialBase(in, "S1");
    in.putString("PS1");
    serialBase(in, "S2");
    in.putString("PS2");
    in.storing = false;
    e.app->archive(in);
    CHECK(e.app->name() == "NEWAPP");
    CHECK(e.app->path == "P");
    REQUIRE(e.app->subs.size() == 1);
    engine::SceneBase* ep = e.app->subs[0];
    CHECK(ep->type() == objects::TEpisode);
    CHECK(ep->binary);
    CHECK(e.app->start == ep);
    CHECK(ep->name() == "E1");
    CHECK(ep->path == "PE");
    CHECK(ep->parent() == e.app.get());
    REQUIRE(ep->subs.size() == 2);
    CHECK(ep->subs[1]->name() == "S2");
    CHECK(ep->subs[1]->path == "PS2");
    CHECK(ep->subs[1]->binary);
    CHECK(ep->start == ep->subs[1]);
    CHECK(ep->contains(ep->subs[0]));
    // an index past the vector
    objects::XArchive bad;
    serialBase(bad, "E2");
    bad.putString("");
    bad.putInt(0);
    bad.putInt(3);
    bad.storing = false;
    engine::Episode lone(e.eng);
    CHECK(sceneAbortsInStrictMode([&] { lone.archive(bad); }));
}

#include "objects/canvasobj.h"
#include "objects/condition.h"
#include "objects/misc.h"
#include "objects/pattern.h"
#include "objects/scroll.h"
#include "objects/sequence.h"
#include "objects/sound.h"

TEST_CASE("vt 0x98 of the types: CONDITION, COMPLEXCONDITION, SCROLL, SEQUENCE, SOUND, STATICFILTER, BUTTON, CANVAS, PATTERN") {
    AppEnv e;
    e.objects(e.b, {"OBJECT=CO", "CO:TYPE=CONDITION", "CO:OPERAND1=X", "CO:OPERATOR=LESS", "CO:OPERAND2=Y",
                    "OBJECT=CX", "CX:TYPE=COMPLEXCONDITION", "CX:CONDITION1=CO", "CX:OPERATOR=OR", "CX:CONDITION2=CO",
                    "OBJECT=SC", "SC:TYPE=SCROLL", "SC:VIEWPORT=1,2,30,40",
                    "OBJECT=SF", "SF:TYPE=STATICFILTER", "SF:ACTION=BLUR",
                    "OBJECT=BT", "BT:TYPE=BUTTON", "BT:RECT=0,0,10,10", "BT:ENABLE=TRUE", "BT:PRIORITY=7",
                    "BT:SNDONCLICK=S", "BT:DRAG=D",
                    "OBJECT=CV", "CV:TYPE=CANVAS", "CV:WIDTH=4", "CV:HEIGHT=3", "CV:ALPHA=TRUE", "CV:PRIORITY=9",
                    "OBJECT=PT", "PT:TYPE=PATTERN", "PT:WIDTH=40", "PT:HEIGHT=20", "PT:GRIDX=10", "PT:GRIDY=5",
                    "PT:LAYERS=2", "PT:VISIBLE=TRUE", "PT:TOCANVAS=TRUE", "PT:PRIORITY=3"});
    auto stored = [&](const char* n) {
        objects::XArchive a;
        e.b->getLocal(n)->archive(a);
        return a.data;
    };
    objects::XArchive w;
    serialBase(w, "CO");
    w.putString("X");
    w.putString("Y");
    w.putString("LESS");
    CHECK(stored("CO") == w.data);
    w = {};
    serialBase(w, "CX");
    w.putString("CO");
    w.putString("CO");
    w.putString("OR");
    CHECK(stored("CX") == w.data);
    w = {};
    serialBase(w, "SC");
    w.putRect(dynamic_cast<objects::ScrollObject*>(e.b->getLocal("SC"))->viewport);
    CHECK(stored("SC") == w.data);
    w = {};
    serialBase(w, "SF");
    w.putString("BLUR");
    CHECK(stored("SF") == w.data);
    w = {};
    serialBase(w, "BT");
    for (const char* s : {"", "", "", "", "", "", "S", "D", "0,0,10,10"}) w.putString(s);
    w.putBool(1);
    w.putBool(0);
    w.putInt(7);
    CHECK(stored("BT") == w.data);
    w = {};
    serialBase(w, "CV");
    w.putInt(4);
    w.putInt(3);
    w.putInt(9);
    w.putBool(1);
    w.putBool(0);
    CHECK(stored("CV") == w.data);
    w = {};
    serialBase(w, "PT");
    w.putBool(1);
    w.putInt(3);
    w.putInt(40);
    w.putInt(20);
    w.putInt(10);
    w.putInt(5);
    w.putInt(2);
    CHECK(stored("PT") == w.data);

    // loading: the condition operators resolved again, the rect, a new filter, a new CCanvas
    // and CPattern
    auto load = [&](const char* n, objects::XArchive in) {
        in.storing = false;
        e.b->getLocal(n)->archive(in);
    };
    w = {};
    serialBase(w, "CO");
    w.putString("A");
    w.putString("B");
    w.putString("GREATER");
    load("CO", w);
    auto* co = dynamic_cast<objects::Condition*>(e.b->getLocal("CO"));
    CHECK(co->opCode == 5);
    CHECK(co->operand2 == "B");
    w = {};
    serialBase(w, "CX");
    w.putString("C1");
    w.putString("C2");
    w.putString("XOR");  // neither AND nor OR: resolveOperator leaves +0x8c
    load("CX", w);
    CHECK(dynamic_cast<objects::ComplexCondition*>(e.b->getLocal("CX"))->opCode == 2);
    w = {};
    serialBase(w, "SC");
    w.putRect(gfx::Rect{5, 6, 7, 8});
    load("SC", w);
    CHECK(dynamic_cast<objects::ScrollObject*>(e.b->getLocal("SC"))->viewport.y1 == 8);
    auto* sf = dynamic_cast<objects::StaticFilter*>(e.b->getLocal("SF"));
    sf->blurSize = 9;
    w = {};
    serialBase(w, "SF");
    w.putString("RANDOMJITTER");  // not in serialize's list: +0x48 stays
    load("SF", w);
    CHECK(sf->action == "RANDOMJITTER");
    CHECK(sf->kind == objects::StaticFilter::Kind::Blur);
    CHECK(sf->blurSize == 9);
    w = {};
    serialBase(w, "SF");
    w.putString("NEGATIVE");
    load("SF", w);
    CHECK(sf->kind == objects::StaticFilter::Kind::Negative);
    CHECK(sf->blurSize == 3);
    w = {};
    serialBase(w, "CV");
    w.putInt(6);
    w.putInt(2);
    w.putInt(4);
    w.putBool(0);
    w.putBool(1);
    load("CV", w);
    auto* cv = dynamic_cast<objects::CanvasObject*>(e.b->getLocal("CV"));
    CHECK(cv->img.w == 6);
    CHECK_FALSE(cv->img.hasAlpha());
    CHECK(cv->bkg);
    CHECK(e.eng.canvas().priority(cv) == 4);
    w = {};
    serialBase(w, "PT");
    w.putBool(0);
    w.putInt(-1);
    w.putInt(30);
    w.putInt(30);
    w.putInt(10);
    w.putInt(15);
    w.putInt(1);
    load("PT", w);
    auto* pt = dynamic_cast<objects::PatternObject*>(e.b->getLocal("PT"));
    CHECK(pt->cols == 3);
    CHECK(pt->rows == 2);
    CHECK(pt->layers == 1);
    CHECK_FALSE(pt->visible);
    CHECK(e.eng.canvas().priority(pt) == -1);
    w = {};
    serialBase(w, "PT");
    w.putBool(0);
    w.putInt(0);
    w.putInt(30);
    w.putInt(30);
    w.putInt(0);
    w.putInt(15);
    w.putInt(1);
    CHECK(sceneAbortsInStrictMode([&] { load("PT", w); }));
    // a SOUND: the CSound4's name (the wavs path), PRELOAD, FLUSHAFTERPLAYED
    e.objects(e.b, {"OBJECT=SN", "SN:TYPE=SOUND", "SN:FILENAME=X.WAV", "SN:FLUSHAFTERPLAYED=TRUE"});
    auto* sn = dynamic_cast<objects::Sound*>(e.b->getLocal("SN"));
    REQUIRE(sn->player());
    w = {};
    serialBase(w, "SN");
    w.putString(sn->player()->fileName);
    w.putBool(0);
    w.putBool(1);
    CHECK(stored("SN") == w.data);
    CHECK_FALSE(sn->player()->fileName.empty());
    // an ANIMO: the bytes +0x62, +0x65, +0x66, the player's name, off the screen, visible,
    // PRIORITY, releaseAfterUse, PRELOAD; a SEQUENCE: FILENAME
    e.objects(e.b, {"OBJECT=AN", "AN:TYPE=ANIMO", "AN:ASBUTTON=TRUE", "AN:PRIORITY=5", "AN:PRELOAD=FALSE",
                    "AN:FLUSHAFTERPLAYED=TRUE", "OBJECT=SQ", "SQ:TYPE=SEQUENCE", "SQ:FILENAME=Q.SEQ"});
    w = {};
    serialBase(w, "AN");
    w.putBool(1);
    w.putBool(0);
    w.putBool(0);
    w.putString("");
    w.putBool(1);
    w.putBool(0);
    w.putInt(5);
    w.putBool(1);
    w.putBool(0);
    CHECK(stored("AN") == w.data);
    w = {};
    serialBase(w, "SQ");
    w.putString("Q.SEQ");
    CHECK(stored("SQ") == w.data);
    w = {};
    serialBase(w, "AN");
    w.putBool(0);
    w.putBool(0);
    w.putBool(0);
    w.putString("");
    w.putBool(1);  // was off the screen: put at the stored PRIORITY
    w.putBool(1);
    w.putInt(8);
    w.putBool(0);
    w.putBool(1);
    load("AN", w);
    auto* an = dynamic_cast<objects::Animo*>(e.b->getLocal("AN"));
    CHECK(an->priority == 8);
    CHECK(an->preloadProp);
    CHECK_FALSE(an->asButton);
    CHECK(an->player()->visible);
    CHECK_FALSE(an->player()->flushAfterPlayed);
    CHECK(e.eng.canvas().priority(an->player()) == 8);
}

TEST_CASE("the binary loadCnv's conditions: CMC_Condition(container) 0x1004f7e0, CMC_ComplexCondition(container) 0x1004f120") {
    AppEnv e;
    objects::Condition co(e.b);
    CHECK(co.name() == "temp");
    CHECK(co.type() == objects::TCondition);
    CHECK(co.container() == nullptr);
    CHECK(co.opCode == 1);
    CHECK(co.operand1.empty());
    // +0x50..+0x58 were never written: init and done use the heap's
    CHECK(sceneAbortsInStrictMode([&] { co.init(); }));
    CHECK(sceneAbortsInStrictMode([&] { co.done(); }));
    objects::ComplexCondition cx(e.b);
    CHECK(cx.name() == "temp");
    CHECK(cx.type() == objects::TComplexCondition);
    CHECK(cx.container() == nullptr);
    CHECK(cx.opCode == 1);
    // serialize fills them as the binary loadCnv does
    objects::XArchive in;
    serialBase(in, "CX");
    in.putString("A");
    in.putString("B");
    in.putString("OR");
    in.storing = false;
    cx.archive(in);
    CHECK(cx.name() == "CX");
    CHECK(cx.opCode == 2);
}
