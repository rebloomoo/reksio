// STRUCT / DATABASE / CLASS, and the cutscene row loop that ran away without them
#include <doctest.h>

#include "engine/engine.h"
#include "objects/container.h"
#include "objects/database.h"
#include "objects/structure.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <filesystem>

using namespace bloomoo;
using objects::Container;

namespace {
struct DbEnv {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    explicit DbEnv(const std::vector<std::string>& lines) {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
    }
    script::Value run(const std::string& s) { return script::runText(s, ctx); }
};

void useTempSaves() {
    auto dir = std::filesystem::temp_directory_path() / "bloomoo_test_saves";
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
}
}

TEST_CASE("database rows: blank lines are rows, empty pieces skipped, cursor shares the row") {
    useTempSaves();
    platform::vfs().put("t/rows.txt", "a|1\r\n\r\n#c||2\r\nb|3");
    DbEnv e({"OBJECT=ST", "ST:TYPE=STRUCT", "ST:FIELDS=OBJ<STRING>,ARG<STRING>",
             "OBJECT=DB", "DB:TYPE=DATABASE", "DB:MODEL=ST"});
    e.run("DB^LOAD(\"$t\\rows.txt\")");
    CHECK(e.run("DB^GETROWSNO()").i == 4);
    CHECK(e.run("DB^GETCURSORPOS()").i == 0);
    e.run("ST^SET(\"DB_CURSOR\")");
    CHECK(e.run("[ST|OBJ]").s == "a");
    e.run("DB^NEXT()");
    e.run("ST^SET(\"DB_CURSOR\")");
    CHECK(e.run("[ST|OBJ]").s == "");  // the blank line
    e.run("DB^NEXT()");
    e.run("ST^SET(\"DB_CURSOR\")");
    CHECK(e.run("[ST|ARG]").s == "2");  // "||" is one separator
    CHECK(e.run("DB^FIND(\"OBJ\",\"B\",0)").i == 3);  // string compare ignores case
    CHECK(e.run("DB^FIND(\"OBJ\",\"a\",1)").i == -1);
    // NEXT wraps to the first row
    e.run("DB^NEXT()");
    e.run("DB^NEXT()");
    CHECK(e.run("DB^GETCURSORPOS()").i == 0);
    e.run("DB^PREV()");
    CHECK(e.run("DB^GETCURSORPOS()").i == 3);
    // the cursor shares the row: writing through it changes what SAVE writes
    e.run("DB^SELECT(0)");
    e.run("DB_CURSOR|ARG^SET(\"9\")");
    e.run("DB^SAVE(\"$t\\out.txt\")");
    auto out = platform::vfs().read("t/out.txt");
    REQUIRE(out);
    CHECK(*out == "a|9\r\n|\r\n#c|2\r\nb|3\r\n");
}

#ifdef BLOOMOO_GAME_DIR
// cutscenki.cnv BEHNEXT: skip comment rows by recursing, stop at the scene end row. without
// DATABASE every row read empty and this recursed until the depth guard tripped
TEST_CASE("cutscene row loop walks the real __scena.txt and ends") {
    REQUIRE(platform::vfs().mount(BLOOMOO_GAME_DIR));
    useTempSaves();
    DbEnv e({
        "OBJECT=STLINE", "STLINE:TYPE=STRUCT", "STLINE:FIELDS=OBJ<STRING>,ACTION<STRING>,ARG<STRING>",
        "OBJECT=DBSCENE", "DBSCENE:TYPE=DATABASE", "DBSCENE:MODEL=STLINE",
        "OBJECT=S1", "S1:TYPE=STRING", "OBJECT=SOBJNAME", "SOBJNAME:TYPE=STRING",
        "OBJECT=SREMCHAR", "SREMCHAR:TYPE=STRING", "SREMCHAR:VALUE=#",
        "OBJECT=LOG", "LOG:TYPE=STRING", "OBJECT=N", "N:TYPE=INTEGER",
        "OBJECT=BEHNEXT", "BEHNEXT:TYPE=BEHAVIOUR",
        "BEHNEXT:CODE={DBSCENE^NEXT();STLINE^SET(\"DBSCENE_CURSOR\");S1^SET(STLINE|OBJ);S1^UPPER();"
        "SOBJNAME^SET(S1);@IF(SOBJNAME^GET(0,1),\"!_\",\"SREMCHAR\",\"BROW\",\"BEHNEXT\");}",
        "OBJECT=BROW", "BROW:TYPE=BEHAVIOUR",
        "BROW:CODE={N^INC();S1^SET(STLINE|ACTION);LOG^SET([LOG+S1+\".\"]);@IF(S1,\"!_\",\"\"__END__\"\",\"BEHNEXT\",\"\");}",
    });
    e.run("DBSCENE^LOAD(\"$DANE\\GAME\\PRZYGODA\\CUTSCENKI\\00_INTRO_TYTUL\\__SCENA.TXT\")");
    CHECK(e.run("DBSCENE^GETROWSNO()").i == 7);
    // BEHPLAY handles row 0, BEHNEXT the rest
    e.run("DBSCENE^SELECT(0)");
    e.run("BEHNEXT^RUN()");
    CHECK(e.run("LOG^GET()").s == "loadmulti.play.__wait__.load.play.__end__.");
    CHECK(e.run("N^GET()").i == 6);
}

TEST_CASE("CLSSAVE: NEW runs the constructor, methods return through @RETURN") {
    REQUIRE(platform::vfs().mount(BLOOMOO_GAME_DIR));
    useTempSaves();
    DbEnv e({"OBJECT=SGSLOTNAME", "SGSLOTNAME:TYPE=STRING", "SGSLOTNAME:VALUE=0",
             "OBJECT=CLSSAVEOBJ", "CLSSAVEOBJ:TYPE=CLASS", "CLSSAVEOBJ:DEF=CLSSAVE.CLASS", "CLSSAVEOBJ:BASE="});
    e.run("CLSSAVEOBJ^NEW(\"GSAVE\")");
    REQUIRE(e.scene.getObject("GSAVE"));
    CHECK(e.run("GSAVE^GGET(\"GAME_STATUS\")").s == "INTRO_TYTUL");
    CHECK(e.run("GSAVE^GGET(\"NO_SUCH_VAR\")").s == "ERROR");
    // GSET writes the global file through the save overlay, not the game folder
    e.run("GSAVE^GSET(\"GAME_STATUS\",\"started\")");
    CHECK(e.run("GSAVE^GGET(\"GAME_STATUS\")").s == "STARTED");
    auto saved = platform::vfs().read("common/save/global_info.dta");
    REQUIRE(saved);
    CHECK(saved->rfind("game_status|started\r\n", 0) == 0);
}

// menusloty's BTNSZUFLADA0 ONCLICKED: GSAVE^GGET("SLOT0_STATUS") leaves STLINE at
// {slot0_status, empty}, then GSAVE^DBLOAD clones STLINE for each row of slot0.dta. clone
// N 0x10090750 keeps the declare defaults, so the `scene_info|` row reads "" (not "EMPTY")
TEST_CASE("CLSSAVE: a slot file's `name|` rows load empty after a GGET (CMC_Structure::clone 0x10090750)") {
    REQUIRE(platform::vfs().mount(BLOOMOO_GAME_DIR));
    useTempSaves();
    auto slot = platform::vfs().read("common/save/slot0.dta");
    REQUIRE(slot);
    REQUIRE(slot->find("\nscene_info|\r\n") != std::string::npos);
    DbEnv e({"OBJECT=SGSLOTNAME", "SGSLOTNAME:TYPE=STRING", "SGSLOTNAME:VALUE=0",
             "OBJECT=CLSSAVEOBJ", "CLSSAVEOBJ:TYPE=CLASS", "CLSSAVEOBJ:DEF=CLSSAVE.CLASS", "CLSSAVEOBJ:BASE="});
    e.run("CLSSAVEOBJ^NEW(\"GSAVE\")");
    CHECK(e.run("GSAVE^GGET(\"SLOT0_STATUS\")").s == "EMPTY");
    e.run("GSAVE^DBLOAD()");
    CHECK(e.run("GSAVE^GET(\"SCENE_INFO\")").s == "");
    CHECK(e.run("GSAVE^GET(\"INVENTORY\")").s == "");
    CHECK(e.run("GSAVE^GET(\"EGIPT_PLANSZA6_RECZNIKI1_SAVE\")").s == "");
    CHECK(e.run("GSAVE^GET(\"SCENE_NAME\")").s == "CUTSCENKI");
    // a SET saves the slot: the empty rows stay empty
    e.run("GSAVE^SET(\"CS_SCENE_NAME\",\"00B_INTRO\")");
    auto out = platform::vfs().read("common/save/slot0.dta");
    REQUIRE(out);
    CHECK(out->find("\nscene_info|\r\ninventory|\r\n") != std::string::npos);
    CHECK(out->find("\ncs_scene_name|00B_INTRO\r\n") != std::string::npos);
}

TEST_CASE("CLSLOG: CONSTRUCTOR sees the instance name as $1, so NEW(\"LOG\",FALSE) keeps it quiet") {
    REQUIRE(platform::vfs().mount(BLOOMOO_GAME_DIR));
    useTempSaves();
    DbEnv e({"OBJECT=CLSLOGOBJ", "CLSLOGOBJ:TYPE=CLASS", "CLSLOGOBJ:DEF=CLSLOG.CLASS", "CLSLOGOBJ:BASE="});
    e.run("CLSLOGOBJ^NEW(\"LOG\",FALSE)");
    REQUIRE(e.scene.getObject("LOG"));
    e.run("LOG^PUT(\"x\")");
    auto* inst = dynamic_cast<objects::Container*>(e.scene.getObject("LOG"));
    REQUIRE(inst);
    CHECK(inst->getObject("BLOGON")->value().b == false);
    script::Args none;
    CHECK(inst->getObject("ARRMSG")->call(e.ctx, "GETSIZE", none).i == 0);
}
#endif

#ifndef _WIN32
#include <csignal>
#include <functional>
#include <sys/wait.h>
#include <unistd.h>
#include "objects/behaviour.h"

namespace {
char dbStrictOutcome(const std::function<void()>& fn) {
    std::fflush(stdout);
    std::fflush(stderr);
    pid_t pid = fork();
    if (pid == 0) {
        std::signal(SIGABRT, SIG_DFL);
        std::freopen("/dev/null", "w", stderr);
        objects::strictMode() = true;
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFSIGNALED(st) && WTERMSIG(st) == SIGABRT ? 'a' : 'r';
}
}

TEST_CASE("STRUCT SET from a cursor no row was mapped to (rikn WYKOPALISKA, CMC_Structure::set 0x100912a0)") {
    useTempSaves();
    // DBLEVEL^LOAD of a missing level file, SELECT(0), STLEVEL^SET("DBLEVEL_CURSOR"): the cursor's field vector is
    // empty, the dll reads past it and its field's set (vt 0xa0) takes a null, CMC_Object::getType 0x100759d0 faults
    auto body = [] {
        DbEnv e({"OBJECT=STLEVEL", "STLEVEL:TYPE=STRUCT", "STLEVEL:FIELDS=S0<STRING>", "OBJECT=DBLEVEL",
                 "DBLEVEL:TYPE=DATABASE", "DBLEVEL:MODEL=STLEVEL"});
        e.run("DBLEVEL^REMOVEALL()");
        e.run("DBLEVEL^LOAD(\"LEV0_NORMAL.FLD\")");
        e.run("DBLEVEL^SELECT(0)");
        e.run("STLEVEL^SET(\"DBLEVEL_CURSOR\")");
    };
    CHECK(dbStrictOutcome(body) == 'a');
    // default mode runs on, the field unchanged
    body();
}
#endif
