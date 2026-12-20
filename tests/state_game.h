#pragma once
// the small game the save state tests run (test_state_*.cpp): an application, an episode and the scene SC whose
// cnv the test gives, in a folder of its own, and a runtime on a clock the test moves
#include <doctest.h>

#include "engine/runtime.h"
#include "engine/state/savestate.h"
#include "objects/variable.h"
#include "platform/vfs.h"
#include "script/interp.h"

#include <filesystem>
#include <string>
#include <unistd.h>
#include <fstream>

namespace statetest {
namespace fs = std::filesystem;
using namespace bloomoo;
using namespace bloomoo::engine::state;

struct Game {
    fs::path root;
    std::string sceneCnv;
    explicit Game(std::string cnv, const char* folder = "bloomoo_test_state_vars", const std::string& appCnv = "")
        : root(fs::temp_directory_path() / (std::string(folder) + "_" + std::to_string(::getpid()))), sceneCnv(std::move(cnv)) {
        fs::remove_all(root);
        fs::create_directories(root / "dane" / "a" / "e" / "s");
        std::ofstream(root / "dane" / "application.def")
            << "OBJECT=APP\nAPP:TYPE=APPLICATION\nAPP:PATH=a\nAPP:EPISODES=EP\nAPP:STARTWITH=EP\nOBJECT=EP\nEP:TYPE=EPISODE\nEP:PATH=a\\e\n"
               "EP:SCENES=SC,OTHER\nEP:STARTWITH=OTHER\nOBJECT=SC\nSC:TYPE=SCENE\nSC:PATH=a\\e\\s\nOBJECT=OTHER\nOTHER:TYPE=SCENE\nOTHER:PATH=a\\e\\o\n";
        std::ofstream(root / "dane" / "a" / "app.cnv") << "OBJECT=G\nG:TYPE=INTEGER\nG:VALUE=3\n" << appCnv;
        write();
        platform::vfs().setSaveDir((root / "save").string());
        REQUIRE(platform::vfs().mount(root.string()));
    }
    void write() { std::ofstream(root / "dane" / "a" / "e" / "s" / "sc.cnv") << sceneCnv; }
    // a file beside the scene's cnv
    void file(const char* name, const std::string& text) { std::ofstream(root / "dane" / "a" / "e" / "s" / name, std::ios::binary) << text; }
    ~Game() {
        fs::remove_all(root);
#ifdef BLOOMOO_GAME_DIR
        platform::vfs().mount(BLOOMOO_GAME_DIR);
#endif
    }
};

struct Side {
    engine::ManualClock clk;
    engine::Runtime rt{&clk};
    HostLoop host;
    objects::Variable* var(const char* n) { return static_cast<objects::Variable*>(rt.currentScene()->getObject(n)); }
    void run(const std::string& code) {
        script::Ctx ctx;
        ctx.cont = rt.currentScene();
        script::runText(code, ctx);
    }
    void pass(int ms) {
        clk.t += ms;
        rt.frame(true);
    }
    // started and gone to SC (its __INIT__ runs)
    void enter() {
        REQUIRE(rt.boot());
        rt.currentEpisode()->gotoScene("SC");
        pass(17);
        REQUIRE(rt.currentScene()->name() == "SC");
        // the left scene's timer entry goes with the next poll
        pass(17);
    }
    // the state now, as the headless loop saves it
    std::string saved() {
        host.fixedClock = clk.t;
        host.headless = true;
        settle(5000);
        SaveCtx c(rt, host);
        Saved s;
        bool ok = save(c, s);
        INFO(c.why.text);
        REQUIRE(ok);
        return s.zip;
    }
    // this new runtime started from the state
    void load(const std::string& zip) {
        Opened st;
        Refusal why;
        REQUIRE(open(zip, engine::game().key, st, why));
        LoadCtx c(rt, host);
        bool ok = start(c, "dane/application.def", st);
        INFO(c.why.text);
        REQUIRE(ok);
        clk.t = host.fixedClock;
    }
};

// every part of two states the same bytes
inline void checkSameState(const std::string& za, const std::string& zb) {
    File fa, fb;
    Refusal w;
    REQUIRE(readZip(za, "", fa, w));
    REQUIRE(readZip(zb, "", fb, w));
    REQUIRE(fa.sections.size() == fb.sections.size());
    for (size_t i = 0; i < fa.sections.size(); i++) {
        INFO(tagName(fa.sections[i].tag));
        CHECK(fa.sections[i].data == fb.sections[i].data);
    }
}

}
