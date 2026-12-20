// the riu / risp sweep's serializers: riu's MATRIX object. a grid in the middle of a NEXT
// walk is saved, loaded over a fresh one, saved again (the same bytes) and both walk on the same way
#include <doctest.h>

#include "engine/game.h"
#include "engine/runtime.h"
#include "engine/scene.h"
#include "engine/state/registry.h"
#include "engine/state/savestate.h"
#include "platform/vfs.h"
#include "matrix/matrix.h"
#include "objects/container.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <filesystem>
#include <fstream>
#include <memory>
#include <unistd.h>

using namespace bloomoo;
using namespace bloomoo::engine::state;

namespace bloomoo::objects {
void registerMatrixDll(engine::Engine& eng);
void loadModulesMatrixDll(engine::SceneBase& s);
const matrix::CMC_Matrix* matrixOf(const Object* o);
}

namespace {
struct MatrixSide {
    engine::ManualClock clk;
    engine::Runtime rt{&clk};
    HostLoop host;
    std::unique_ptr<engine::SceneBase> s;
    objects::Object* mat = nullptr;
    script::Ctx ctx;
    MatrixSide() {
        objects::registerMatrixDll(rt);
        s = std::make_unique<engine::SceneBase>(rt, "S", objects::TScene, nullptr);
        s->dlls = "MATRIX.DLL";
        s->modulesLoaded = true;
        objects::loadModulesMatrixDll(*s);
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines({
            "OBJECT=X", "X:TYPE=INTEGER", "OBJECT=Y", "Y:TYPE=INTEGER", "OBJECT=C", "C:TYPE=INTEGER", "OBJECT=N", "N:TYPE=INTEGER",
            "OBJECT=BMONNEXT", "BMONNEXT:TYPE=BEHAVIOUR", "BMONNEXT:CODE={X^SET( $1 );Y^SET( $2 );C^SET( $3 );N^INC();}",
            "OBJECT=BMONLATEST", "BMONLATEST:TYPE=BEHAVIOUR", "BMONLATEST:CODE={X^SET( $1 );Y^SET( $2 );C^SET( $3 );N^ADD(10);}",
            "OBJECT=MAT", "MAT:TYPE=MATRIX", "MAT:SIZE=5,4", "MAT:BASEPOS=0,100", "MAT:CELLWIDTH=40", "MAT:CELLHEIGHT=40",
            "MAT:ONNEXT=BMONNEXT", "MAT:ONLATEST=BMONLATEST",
        }));
        rt.initObjects(rt.createObjects(s.get(), f));
        mat = s->getObject("MAT");
        REQUIRE(mat);
        ctx.cont = s.get();
    }
    script::Value run(const std::string& t) { return script::runText(t, ctx); }
    int num(const char* n) { return s->getObject(n)->value().toInt(); }
    std::vector<uint8_t> block() {
        const TypeIo* t = Registry::get().typeOf(*mat);
        REQUIRE(t);
        CHECK(t->name == "MATRIX");
        SaveCtx c(rt, host);
        Writer w;
        t->save(c, w, *mat);
        CHECK(c.ok());
        return w.b;
    }
};
}

TEST_CASE("state w6: riu's MATRIX in the middle of a NEXT walk, with a gate and a moved cell") {
    const engine::GameProfile* was = &engine::game();
    engine::setGame("riu");
    matrix::resetMatrixDll();
    {
        MatrixSide a, b;
        a.run("MAT^SETROW(0,0,2,0,0,0)");
        a.run("MAT^SETROW(1,0,2,0,2,0)");
        a.run("MAT^SETROW(2,0,0,0,2,0)");
        a.run("MAT^SETROW(3,6,6,6,6,6)");
        a.run("MAT^SETGATE(0,0,1,0)");
        a.run("MAT^TICK()");
        CHECK(a.run("MAT^NEXT()").i == 1);
        a.run("MAT^MOVE(6,11,3)");
        std::vector<uint8_t> saved = a.block();
        CHECK(saved != b.block());
        {
            const TypeIo* t = Registry::get().typeOf(*b.mat);
            LoadCtx c(b.rt, b.host);
            Reader r(saved);
            t->load(c, r, *b.mat);
            CHECK(c.ok());
            CHECK_FALSE(r.bad);
            CHECK(r.at == saved.size());
        }
        CHECK(b.block() == saved);
        // both go on: the scan cursor, the marks and the gate are the state's
        for (int i = 0; i < 6; i++) {
            CHECK(a.run("MAT^NEXT()").i == b.run("MAT^NEXT()").i);
            CHECK(a.num("X") == b.num("X"));
            CHECK(a.num("Y") == b.num("Y"));
            CHECK(a.num("C") == b.num("C"));
        }
        CHECK(a.run("MAT^ISINGATE(1)").b == b.run("MAT^ISINGATE(1)").b);
        CHECK(b.run("MAT^ISINGATE(1)").b);
        a.run("MAT^TICK()"), b.run("MAT^TICK()");
        CHECK(a.block() == b.block());
        // a grid of another size is other game data
        const TypeIo* t = Registry::get().typeOf(*b.mat);
        std::vector<uint8_t> other = saved;
        other[1] = 9;
        LoadCtx c(b.rt, b.host);
        Reader r(other);
        t->load(c, r, *b.mat);
        CHECK(c.why.kind == Refusal::DataChanged);
    }
    matrix::resetMatrixDll();
    engine::setGame(was->key);
}

namespace {
namespace fs = std::filesystem;

// a game of two scenes, SC with DLLS=MATRIX.DLL and a MATRIX object
struct ModuleGame {
    fs::path root = fs::temp_directory_path() / ("bloomoo_test_state_w6_" + std::to_string(::getpid()));
    ModuleGame() {
        fs::remove_all(root);
        fs::create_directories(root / "dane" / "a" / "e" / "s");
        fs::create_directories(root / "dane" / "a" / "e" / "o");
        std::ofstream(root / "dane" / "application.def")
            << "OBJECT=APP\nAPP:TYPE=APPLICATION\nAPP:PATH=a\nAPP:EPISODES=EP\nAPP:STARTWITH=EP\nOBJECT=EP\nEP:TYPE=EPISODE\nEP:PATH=a\\e\n"
               "EP:SCENES=SC,OTHER\nEP:STARTWITH=OTHER\nOBJECT=SC\nSC:TYPE=SCENE\nSC:PATH=a\\e\\s\nSC:DLLS=MATRIX.DLL\n"
               "OBJECT=OTHER\nOTHER:TYPE=SCENE\nOTHER:PATH=a\\e\\o\n";
        std::ofstream(root / "dane" / "a" / "e" / "s" / "sc.cnv")
            << "OBJECT=MAT\nMAT:TYPE=MATRIX\nMAT:SIZE=5,4\nMAT:BASEPOS=0,100\nMAT:CELLWIDTH=40\nMAT:CELLHEIGHT=40\n"
               "OBJECT=N\nN:TYPE=INTEGER\nN:VALUE=0\n";
        std::ofstream(root / "dane" / "a" / "e" / "o" / "other.cnv") << "OBJECT=M\nM:TYPE=INTEGER\nM:VALUE=0\n";
        platform::vfs().setSaveDir((root / "save").string());
        REQUIRE(platform::vfs().mount(root.string()));
    }
    ~ModuleGame() {
        fs::remove_all(root);
#ifdef BLOOMOO_GAME_DIR
        platform::vfs().mount(BLOOMOO_GAME_DIR);
#endif
    }
};

struct GameSide {
    engine::ManualClock clk;
    engine::Runtime rt{&clk};
    HostLoop host;
    void pass() {
        clk.t += 17;
        rt.frame(true);
    }
    void go(const std::string& scene) {
        rt.currentEpisode()->gotoScene(scene);
        for (int i = 0; i < 3; i++) pass();
        REQUIRE(rt.currentScene()->name() == scene);
    }
    // (a scene by its path: the same lookup the state's own pointers go through)
    engine::SceneBase* scene(const std::string& n) {
        ObjectIndex ix;
        ix.build(rt);
        auto it = ix.byPath.find("APP/EP/" + n);
        REQUIRE(it != ix.byPath.end());
        return dynamic_cast<engine::SceneBase*>(it->second);
    }
    std::string save() {
        host.frame = (int)rt.passCount;
        host.fixedClock = clk.t;
        host.headless = true;
        settle(5000);
        SaveCtx c(rt, host);
        Saved s;
        bool ok = engine::state::save(c, s);
        INFO(c.why.text);
        REQUIRE(ok);
        return s.zip;
    }
};
}

TEST_CASE("state w6: riu keeps the DLLS modules of a scene it left; a state saved in another scene has them") {
    const std::string was = engine::game().key;
    REQUIRE(engine::setGame("riu"));
    matrix::resetMatrixDll();
    {
        ModuleGame game;
        std::string zip, end;
        {
            GameSide a;
            REQUIRE(a.rt.boot());
            a.pass();
            a.go("SC");
            REQUIRE(a.scene("SC")->getObject("MAT"));
            a.go("OTHER");
            // PIKLIB71 never deletes a scene's modules
            REQUIRE(a.scene("SC")->modulesLoaded);
            zip = a.save();
            a.go("SC");
            REQUIRE(a.scene("SC")->getObject("MAT"));
            end = a.save();
        }
        matrix::resetMatrixDll();
        GameSide b;
        Opened st;
        Refusal why;
        REQUIRE(open(zip, engine::game().key, st, why));
        LoadCtx c(b.rt, b.host);
        bool ok = start(c, "dane/application.def", st);
        INFO(c.why.text);
        REQUIRE(ok);
        b.clk.t = b.host.fixedClock;
        REQUIRE(b.rt.currentScene()->name() == "OTHER");
        CHECK(b.scene("SC")->modulesLoaded);
        CHECK(b.scene("SC")->hasModule("MATRIX.DLL"));
        CHECK(matrix::getModuleInterface());
        b.go("SC");
        REQUIRE(b.scene("SC")->getObject("MAT"));
        CHECK(b.save().size() > 0);
    }
    matrix::resetMatrixDll();
    engine::setGame(was);
}
