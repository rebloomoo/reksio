#include "engine/game.h"
// ARRAY / GROUP / MULTIARRAY / DATABASE / CNVLOADER / CLASS / RAND / STRUCT / variable runner
// methods, each against the dll function named in the test
#include <doctest.h>

#include "engine/findfile.h"

#include "engine/engine.h"
#include "engine/random.h"
#include "objects/behaviour.h"
#include "objects/collections.h"
#include "objects/misc.h"
#include "objects/container.h"
#include "objects/rand.h"
#include "objects/structure.h"
#include "objects/variable.h"
#include "engine/paths.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <cmath>
#include <csignal>
#include <cstring>
#include <filesystem>
#include <functional>
#include <sys/wait.h>
#include <unistd.h>

using namespace bloomoo;
using objects::Container;
using script::VType;

namespace {
struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    explicit Env(const std::vector<std::string>& lines) {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
    }
    script::Value run(const std::string& s) { return script::runText(s, ctx); }
    script::Value get(const std::string& n) { return scene.getObject(n)->value(); }
    objects::Array* arr(const std::string& n) { return dynamic_cast<objects::Array*>(scene.getObject(n)); }
};

void saves(const char* tag) {
    auto dir = std::filesystem::temp_directory_path() / tag;
    std::filesystem::remove_all(dir);
    platform::vfs().setSaveDir(dir.string());
    platform::vfs().putDir("t");  // the game's folder the saves go into
}

// an array with SENDONCHANGE and counters: C counts plain ONCHANGED, M1 / Z / O count ^-1 / ^0 / ^1
std::vector<std::string> watched(const std::string& extra = "") {
    std::vector<std::string> v = {"OBJECT=AR", "AR:TYPE=ARRAY", "AR:SENDONCHANGE=TRUE",
                                  "AR:ONCHANGED={C^INC();}", "AR:ONCHANGED^-1={M1^INC();}",
                                  "AR:ONCHANGED^0={Z^INC();}", "AR:ONCHANGED^1={O^INC();}",
                                  "OBJECT=C", "C:TYPE=INTEGER", "OBJECT=M1", "M1:TYPE=INTEGER",
                                  "OBJECT=Z", "Z:TYPE=INTEGER", "OBJECT=O", "O:TYPE=INTEGER"};
    if (!extra.empty()) v.push_back(extra);
    return v;
}

double bitsToDouble(uint64_t u) {
    double d;
    std::memcpy(&d, &u, 8);
    return d;
}
}

// ---- ARRAY ------------------------------------------------------------------------

TEST_CASE("ARRAY ADD (0x10004bce -> 0x100023b0): copies appended, onChanged(size - 2), so the first is ^-1") {
    Env e(watched());
    e.run("AR^ADD(5)");
    CHECK(e.get("M1").i == 1);
    e.run("AR^ADD(6,7)");
    CHECK(e.get("Z").i == 1);
    CHECK(e.get("O").i == 1);
    CHECK(e.run("AR^GETSIZE()").i == 3);
    // no SENDONCHANGE: no signal at all
    Env q({"OBJECT=AR", "AR:TYPE=ARRAY", "AR:ONCHANGED={C^INC();}", "OBJECT=C", "C:TYPE=INTEGER"});
    q.run("AR^ADD(1,2,3)");
    CHECK(q.get("C").i == 0);
}

TEST_CASE("ARRAY SENDONCHANGE (0x10002432): no argument turns it on, a bool sets it; plain ONCHANGED when no ^index handler") {
    Env e({"OBJECT=AR", "AR:TYPE=ARRAY", "AR:ONCHANGED={C^INC();}", "OBJECT=C", "C:TYPE=INTEGER"});
    e.run("AR^SENDONCHANGE()");
    e.run("AR^ADD(1,2)");  // ^-1 and ^0, nobody takes them, the plain signal twice
    CHECK(e.get("C").i == 2);
    e.run("AR^SENDONCHANGE(FALSE)");
    e.run("AR^ADD(3)");
    CHECK(e.get("C").i == 2);
}

TEST_CASE("ARRAY GETSIZE (0x10006d93) / GET (0x10006668): copy inside, NULL outside") {
    Env e({"OBJECT=AR", "AR:TYPE=ARRAY"});
    CHECK(e.run("AR^GETSIZE()").i == 0);
    e.run("AR^ADD(1.5)");
    CHECK(e.run("AR^GET(0)").d == 1.5);
    CHECK(e.run("AR^GET(1)").s == "NULL");
}

TEST_CASE("ARRAY INSERTAT (0x10003c06): only 0 <= i < size, onChanged(i)") {
    Env e(watched());
    e.run("AR^ADD(1,2)");
    e.run("AR^INSERTAT(1,9)");
    CHECK(e.run("AR^GET(1)").i == 9);
    CHECK(e.get("O").i == 1);
    e.run("AR^INSERTAT(3,8)");  // == size: refused
    CHECK(e.run("AR^GETSIZE()").i == 3);
}

TEST_CASE("ARRAY REMOVEAT (0x100035c1) / REMOVE (0x10002b3f) / REMOVEALL (vcall 0xb8): no signal") {
    Env e(watched());
    e.run("AR^ADD(1,2,3,2)");
    int c = e.get("C").i + e.get("Z").i + e.get("O").i + e.get("M1").i;
    e.run("AR^REMOVE(2)");
    CHECK(e.run("AR^GET(1)").i == 3);
    e.run("AR^REMOVEAT(0)");
    CHECK(e.run("AR^GET(0)").i == 3);
    e.run("AR^REMOVEALL()");
    CHECK(e.run("AR^GETSIZE()").i == 0);
    CHECK(e.get("C").i + e.get("Z").i + e.get("O").i + e.get("M1").i == c);
}

TEST_CASE("ARRAY CHANGEAT (0x100060aa): a copy of the new value and type, onChanged(i)") {
    Env e(watched());
    e.run("AR^ADD(1,2)");
    e.run("AR^CHANGEAT(1,\"s\")");
    CHECK(e.run("AR^GET(1)").s == "s");
    CHECK(e.get("Z").i == 1);  // the second ADD reported index 0
    CHECK(e.get("O").i == 1);
}

TEST_CASE("ARRAY FIND (0x100010d2) / REVERSEFIND (0x10006000) / CONTAINS (0x10002671): element equals") {
    Env e({"OBJECT=AR", "AR:TYPE=ARRAY"});
    e.run("AR^ADD(\"a\",2,\"A\")");
    CHECK(e.run("AR^FIND(\"A\")").i == 0);
    CHECK(e.run("AR^REVERSEFIND(\"a\")").i == 2);
    CHECK(e.run("AR^REVERSEFIND(7)").i == -1);
    CHECK(e.run("AR^CONTAINS(2)").b);
    CHECK(!e.run("AR^CONTAINS(3)").b);
}

TEST_CASE("ARRAY FINDALL (0x100041dd): matching indices of each value added to the target, the count returned") {
    Env e({"OBJECT=AR", "AR:TYPE=ARRAY", "OBJECT=T", "T:TYPE=ARRAY"});
    e.run("AR^ADD(1,2,1,3)");
    CHECK(e.run("AR^FINDALL(\"T\",1,3,9)").i == 3);
    CHECK(e.run("T^GETSIZE()").i == 3);
    CHECK(e.run("T^GET(0)").i == 0);
    CHECK(e.run("T^GET(1)").i == 2);
    CHECK(e.run("T^GET(2)").i == 3);
    CHECK(e.run("AR^FINDALL(\"NOPE\",9)").i == 0);
}

TEST_CASE("ARRAY SAVEINI (0x10006b45) / LOADINI (0x10002dec): container / name / elements joined with ','") {
    saves("bloomoo_test_data_ini");
    platform::vfs().put("bloomoo.ini", "[MAIN]\r\nINI=Test.ini\r\n");
    Env e({"OBJECT=AR", "AR:TYPE=ARRAY", "OBJECT=B", "B:TYPE=ARRAY"});
    e.run("AR^ADD(1,\"x\",TRUE)");
    e.run("AR^SAVEINI()");
    CHECK(objects::iniGet("S", "AR") == "1,x,TRUE");
    objects::iniPut("S", "B", "7,,y");
    e.run("B^ADD(5)");
    e.run("B^LOADINI()");
    CHECK(e.run("B^GETSIZE()").i == 2);  // empty pieces dropped
    CHECK(e.run("B^GET(0)").type == VType::Str);
    CHECK(e.run("B^GET(0)").s == "7");
}

TEST_CASE("ARRAY NEXT (0x1000719e) / PREV (0x10001f96) / RESETMARKER / GETMARKERPOS / SETMARKERPOS (0x10003fe9)") {
    Env e({"OBJECT=AR", "AR:TYPE=ARRAY"});
    CHECK(e.run("AR^GETMARKERPOS()").i == -1);
    CHECK(e.run("AR^NEXT()").isNull());  // empty: the dll loops forever, the marker is 0 by then
    e.run("AR^RESETMARKER()");
    e.run("AR^ADD(10,20,30)");
    CHECK(e.run("AR^NEXT()").i == 10);
    CHECK(e.run("AR^NEXT(2)").i == 30);
    CHECK(e.run("AR^NEXT()").i == 10);  // wraps
    CHECK(e.run("AR^PREV()").i == 30);
    CHECK(e.run("AR^GETMARKERPOS()").i == 2);
    e.run("AR^RESETMARKER()");
    CHECK(e.run("AR^GETMARKERPOS()").i == -1);
    CHECK(e.run("AR^PREV()").i == 20);  // -2 + 3
    e.run("AR^SETMARKERPOS(9)");
    CHECK(e.run("AR^GETMARKERPOS()").i == 2);
    e.run("AR^SETMARKERPOS(-5)");
    CHECK(e.run("AR^GETMARKERPOS()").i == -1);
}

TEST_CASE("ARRAY ADDCLONES (0x10002419 -> 0x100015dc): NAME_from..NAME_to strings of an existing object") {
    Env e({"OBJECT=AR", "AR:TYPE=ARRAY", "OBJECT=X", "X:TYPE=ARRAY"});
    e.run("X^CLONE(2)");
    e.run("AR^ADDCLONES(\"X\")");  // 1 .. clone count
    CHECK(e.run("AR^GETSIZE()").i == 2);
    CHECK(e.run("AR^GET(1)").s == "X_2");
    e.run("AR^ADDCLONES(\"X\",5,6)");
    CHECK(e.run("AR^GET(3)").s == "X_6");
    e.run("AR^ADDCLONES(\"NOPE\",1,3)");
    CHECK(e.run("AR^GETSIZE()").i == 4);
}

TEST_CASE("ARRAY SUM / SUB / MUL / DIV (0x1000357b 0x100026ad 0x100034e5 0x10003b25): every element with the argument") {
    Env e(watched());
    e.run("AR^ADD(10,\"a\",1.5)");
    int before = e.get("C").i + e.get("Z").i + e.get("O").i;
    e.run("AR^SUM(2)");
    CHECK(e.run("AR^GET(0)").i == 12);
    CHECK(e.run("AR^GET(1)").s == "a2");
    CHECK(e.run("AR^GET(2)").d == 3.5);
    CHECK(e.get("C").i + e.get("Z").i + e.get("O").i == before + 3);  // onChanged per element
    e.run("AR^SUB(2)");
    CHECK(e.run("AR^GET(0)").i == 10);
    e.run("AR^MUL(3)");
    CHECK(e.run("AR^GET(0)").i == 30);
    e.run("AR^DIV(4)");
    CHECK(e.run("AR^GET(0)").i == 7);
    CHECK(e.run("AR^GET(2)").d == 1.125);
}

TEST_CASE("ARRAY SUMA / SUBA / MULA / DIVA (0x10007072 0x100076c6 0x1000175d 0x10005f24): elements with themselves") {
    Env e({"OBJECT=AR", "AR:TYPE=ARRAY"});
    e.run("AR^ADD(3,4,5)");
    e.run("AR^SUMA(\"ANY\")");  // from 0 to the end: x + x
    CHECK(e.run("AR^GET(0)").i == 6);
    CHECK(e.run("AR^GET(2)").i == 10);
    e.run("AR^MULA(\"ANY\",1,1)");
    CHECK(e.run("AR^GET(1)").i == 64);
    CHECK(e.run("AR^GET(0)").i == 6);
    e.run("AR^SUBA(\"ANY\",2)");  // from 2, -1 keeps the end
    CHECK(e.run("AR^GET(2)").i == 0);
    e.run("AR^DIVA(\"ANY\",0,0)");
    CHECK(e.run("AR^GET(0)").i == 1);
    // SUBA's default start is -1: the dll reads before the vector, skipped here
    e.run("AR^SUBA(\"ANY\")");
    CHECK(e.run("AR^GET(0)").i == 0);
}

TEST_CASE("ARRAY MIN / MAX (0x1000580d 0x10005137): integers only, from 1000000 / 0") {
    Env e({"OBJECT=AR", "AR:TYPE=ARRAY"});
    CHECK(e.run("AR^MIN()").i == 1000000);
    CHECK(e.run("AR^MAX()").i == 0);
    e.run("AR^ADD(-4,\"-9\",7,2.5)");
    CHECK(e.run("AR^MIN()").i == -4);
    CHECK(e.run("AR^MAX()").i == 7);
}

TEST_CASE("ARRAY MIND (0x100040f2): doubles only; MAXD (0x10004e94): every element read as a double") {
    Env e({"OBJECT=AR", "AR:TYPE=ARRAY"});
    e.run("AR^ADD(2.5,-1.5,100)");
    CHECK(e.run("AR^MIND()").d == -1.5);
    CHECK(e.run("AR^MAXD()").d == 2.5);  // the int's 8 bytes are a tiny denormal
    Env i({"OBJECT=AR", "AR:TYPE=ARRAY"});
    i.run("AR^ADD(5,3)");
    CHECK(i.run("AR^MIND()").d == 1000000.0);
    CHECK(i.run("AR^MAXD()").d == bitsToDouble(5));
}

TEST_CASE("ARRAY GETSUMVALUE (0x10003a2b): the INTEGER elements only") {
    Env e({"OBJECT=AR", "AR:TYPE=ARRAY"});
    e.run("AR^ADD(2,\"40\",3,1.5,TRUE)");
    CHECK(e.run("AR^GETSUMVALUE()").i == 5);
}

TEST_CASE("ARRAY LOAD (0x10007270) / SAVE (0x10004c4b): removeAll first, each element through add") {
    saves("bloomoo_test_data_arr");
    Env e(watched());
    e.run("AR^ADD(1,2)");
    e.run("AR^SAVE(\"$t\\x.arr\")");
    int m1 = e.get("M1").i, z = e.get("Z").i;
    e.run("AR^LOAD(\"$t\\x.arr\")");
    CHECK(e.run("AR^GETSIZE()").i == 2);
    CHECK(e.get("M1").i == m1 + 1);
    CHECK(e.get("Z").i == z + 1);
    e.run("AR^LOAD(\"$t\\missing.arr\")");
    CHECK(e.run("AR^GETSIZE()").i == 0);
}

TEST_CASE("ARRAY SORT (0x10002176): sorted insertion, equal ones keep order, FALSE reverses; SORTMANY does nothing") {
    Env e({"OBJECT=AR", "AR:TYPE=ARRAY"});
    e.run("AR^ADD(3,1,2,\"1\")");
    e.run("AR^SORT(TRUE)");
    CHECK(e.run("AR^GET(0)").i == 1);
    CHECK(e.run("AR^GET(1)").type == VType::Str);  // equal to 1, came later
    CHECK(e.run("AR^GET(3)").i == 3);
    e.run("AR^SORT(FALSE)");
    CHECK(e.run("AR^GET(0)").i == 3);
    CHECK(e.run("AR^GET(2)").type == VType::Str);
    CHECK(e.run("AR^SORTMANY(1)").isNull());
    CHECK(e.run("AR^GET(0)").i == 3);
}

TEST_CASE("ARRAY ADDAT / SUBAT / MULAT / DIVAT / MODAT (0x10006ff0 0x10001e9c 0x10002031 0x10001c21 0x10004d9a)") {
    Env e(watched());
    e.run("AR^ADD(10,7)");
    int o = e.get("O").i;
    e.run("AR^ADDAT(1,5)");
    CHECK(e.run("AR^GET(1)").i == 12);
    CHECK(e.get("O").i == o + 1);
    e.run("AR^SUBAT(1,2)");
    CHECK(e.run("AR^GET(1)").i == 10);
    e.run("AR^MULAT(0,3)");
    CHECK(e.run("AR^GET(0)").i == 30);
    e.run("AR^DIVAT(0,4)");
    CHECK(e.run("AR^GET(0)").i == 7);
    e.run("AR^MODAT(0,4)");
    CHECK(e.run("AR^GET(0)").i == 3);
    e.run("AR^ADDAT(5,1)");  // unchecked index in the dll: nothing here
    CHECK(e.run("AR^GETSIZE()").i == 2);
}

TEST_CASE("ARRAY CLAMPAT (0x10006393): integer and double elements, no array signal") {
    Env e(watched());
    e.run("AR^ADD(9,0.5,\"s\")");
    int c = e.get("Z").i + e.get("O").i + e.get("C").i;
    e.run("AR^CLAMPAT(0,1,5)");
    CHECK(e.run("AR^GET(0)").i == 5);
    e.run("AR^CLAMPAT(1,1.0,2.0)");
    CHECK(e.run("AR^GET(1)").d == 1.0);
    e.run("AR^CLAMPAT(2,1,2)");
    CHECK(e.run("AR^GET(2)").s == "s");
    CHECK(e.get("Z").i + e.get("O").i + e.get("C").i == c);
}

TEST_CASE("ARRAY DIR (0x10005920): resolved path + file name for every match of the mask") {
    saves("bloomoo_test_data_dir");
    platform::vfs().put("t/d/a.txt", "1");
    platform::vfs().put("t/d/b.dat", "2");
    platform::vfs().put("t/d/c.txt", "3");
    Env e({"OBJECT=AR", "AR:TYPE=ARRAY"});
    e.run("AR^DIR(\"$t\\d\",\"*.TXT\")");
    REQUIRE(e.run("AR^GETSIZE()").i == 2);
    std::string first = e.run("AR^GET(0)").s;
    CHECK(first == "$t\\d\\a.txt");
    CHECK(platform::vfs().read(engine::resolveFile(first, "")));
    // "*" lists ".", ".." and the sub-folders too (CFolder::list 0x100f7c10, attrib 0)
    platform::vfs().put("t/d/sub/x.txt", "4");
    e.run("AR^REMOVEALL()");
    e.run("AR^DIR(\"$t\\d\",\"*\")");
    REQUIRE(e.run("AR^GETSIZE()").i == 6);
    CHECK(e.run("AR^GET(0)").s == "$t\\d\\.");
    CHECK(e.run("AR^GET(1)").s == "$t\\d\\..");
    CHECK(e.run("AR^GET(5)").s == "$t\\d\\sub");
}

TEST_CASE("CFile::findFirst (0x100f5c10): with 0x10 asked the handle takes findnext's 0") {
    saves("bloomoo_test_data_find");
    platform::vfs().put("f/a1.txt", "1");
    platform::vfs().put("f/a2.txt", "2");
    platform::vfs().put("f/a3.d/x", "3");
    platform::vfs().put("f/b1.txt", "4");
    platform::vfs().put("f/b2.d/x", "5");
    platform::vfs().put("f/c.d/x", "6");
    engine::FindData fd;
    // no folder asked: the files in order, findnext 0 each
    fd.attrib = 0;
    intptr_t h = engine::findFirst("f\\a*", fd);
    CHECK(h > 0);
    CHECK(fd.name == "a1.txt");
    CHECK(engine::findNext(h, fd) == 0);
    CHECK(fd.name == "a2.txt");
    // a folder asked, the folder first: its own handle
    fd.attrib = engine::kFindDir;
    h = engine::findFirst("f\\c.*", fd);
    CHECK(h > 0);
    CHECK(fd.name == "c.d");
    // ".": the first entry of "*"
    fd.attrib = engine::kFindDir;
    CHECK(engine::findFirst("f\\*", fd) > 0);
    CHECK(fd.name == ".");
    // the folder second: found, the handle 0
    fd.attrib = engine::kFindDir;
    CHECK(engine::findFirst("f\\b*", fd) == 0);
    CHECK(fd.name == "b2.d");
    // the folder third: handle 0 ends the walk
    fd.attrib = engine::kFindDir;
    CHECK(engine::findFirst("f\\a*", fd) == -1);
    CHECK(engine::findNext(0, fd) == -1);
    // no folder at all
    fd.attrib = engine::kFindDir;
    CHECK(engine::findFirst("f\\*.txt", fd) == -1);
}

TEST_CASE("ARRAY COMPARE (N 0x1003d900 / W 0x1003dd50): compareArr's result is dropped, the pool bool comes back unset") {
    Env e({"OBJECT=AR", "AR:TYPE=ARRAY", "OBJECT=B", "B:TYPE=ARRAY", "OBJECT=C", "C:TYPE=ARRAY", "OBJECT=I",
           "I:TYPE=INTEGER"});
    e.run("AR^ADD(1)");
    e.run("B^ADD(1)");
    e.run("C^ADD(2)");
    CHECK(e.run("AR^COMPARE(\"B\")").type == VType::Bool);
    // the pool bool is an intended exception (the variable pool model): FALSE whatever compareArr gave
    CHECK(!e.run("AR^COMPARE(\"B\")").b);
    CHECK(!e.run("AR^COMPARE(\"C\")").b);
    // compareArr N 0x1003a8a0: sizes differ false; a position whose element equals the other's false;
    // none equal true
    auto* ar = e.arr("AR");
    CHECK(!ar->compareArr(e.arr("B")));
    CHECK(ar->compareArr(e.arr("C")));
    e.run("C^ADD(3)");
    CHECK(!ar->compareArr(e.arr("C")));
    // a missing object and one that is no ARRAY: a call through their vtable, strict stops
    for (const char* code : {"AR^COMPARE(\"NOPE\")", "AR^COMPARE(\"I\")"}) {
        CHECK(!e.run(code).b);
        std::fflush(stdout);
        std::fflush(stderr);
        pid_t pid = fork();
        if (pid == 0) {
            std::signal(SIGABRT, SIG_DFL);
            std::fclose(stderr);
            objects::strictMode() = true;
            e.run(code);
            _exit(0);
        }
        int st = 0;
        waitpid(pid, &st, 0);
        CHECK((WIFSIGNALED(st) && WTERMSIG(st) == SIGABRT));
    }
}

TEST_CASE("ARRAY COPYTO (0x10007667): through the target's add, so the target signals") {
    Env e(watched("OBJECT=SRC"));
    e.scene.removeObject(e.scene.getObject("SRC"));
    auto f = std::make_shared<script::CnvFile>(script::parseCnvLines({"OBJECT=SRC", "SRC:TYPE=ARRAY"}));
    e.eng.initObjects(e.eng.createObjects(&e.scene, f));
    e.run("SRC^ADD(1,2)");
    e.run("SRC^COPYTO(\"AR\")");
    CHECK(e.get("M1").i == 1);
    CHECK(e.get("Z").i == 1);
}

TEST_CASE("ARRAY SWAP (0x1000666d): two elements trade places, onChanged for both") {
    Env e(watched());
    e.run("AR^ADD(1,\"b\")");
    int z = e.get("Z").i, o = e.get("O").i;
    e.run("AR^SWAP(0,1)");
    CHECK(e.run("AR^GET(0)").s == "b");
    CHECK(e.run("AR^GET(1)").i == 1);
    CHECK(e.get("Z").i == z + 1);
    CHECK(e.get("O").i == o + 1);
}

TEST_CASE("ARRAY SHIFTLEFT / SHIFTRIGHT / ROTATELEFT / ROTATERIGHT (0x10001915 0x1000502e 0x10005cfe 0x100054fc)") {
    Env e(watched());
    e.run("AR^ADD(\"a\",2,3)");
    int z = e.get("Z").i;
    e.run("AR^SHIFTLEFT()");
    CHECK(e.run("AR^GET(0)").i == 2);
    CHECK(e.run("AR^GET(2)").s == "NULL");  // the string's zero
    CHECK(e.get("Z").i == z + 1);
    e.run("AR^ROTATERIGHT()");
    CHECK(e.run("AR^GET(0)").s == "NULL");
    CHECK(e.run("AR^GET(1)").i == 2);
    e.run("AR^ROTATELEFT()");
    CHECK(e.run("AR^GET(2)").s == "NULL");
    e.run("AR^SHIFTRIGHT()");
    CHECK(e.run("AR^GET(0)").type == VType::Str);
    CHECK(e.run("AR^GET(0)").s == "NULL");
    CHECK(e.run("AR^GET(1)").i == 2);
    Env n({"OBJECT=AR", "AR:TYPE=ARRAY"});
    n.run("AR^SHIFTLEFT()");  // empty: the dll reads element 0
    CHECK(n.run("AR^GETSIZE()").i == 0);
}

TEST_CASE("ARRAY FILL (0x10004b5b) / RANDOMFILL (0x10005ad8): removeAll, then add") {
    Env e({"OBJECT=AR", "AR:TYPE=ARRAY"});
    e.run("AR^ADD(9)");
    e.run("AR^FILL(3,\"x\")");
    CHECK(e.run("AR^GETSIZE()").i == 3);
    CHECK(e.run("AR^GET(2)").s == "x");
    e.run("AR^RANDOMFILL(4,10,4,TRUE)");  // count, min, n, unique
    CHECK(e.run("AR^GETSIZE()").i == 4);
    int sum = 0;
    for (int i = 0; i < 4; i++) {
        int v = e.run("AR^GET(" + std::to_string(i) + ")").i;
        CHECK(v >= 10);
        CHECK(v < 14);
        sum += v;
    }
    CHECK(sum == 10 + 11 + 12 + 13);
}

// ---- GROUP ------------------------------------------------------------------------

TEST_CASE("GROUP ADD (0x1000306c) / REMOVE / REMOVEALL / GETSIZE / CONTAINS (0x10004345)") {
    Env e({"OBJECT=A", "A:TYPE=INTEGER", "OBJECT=B", "B:TYPE=INTEGER", "OBJECT=G", "G:TYPE=GROUP"});
    e.run("G^ADD(\"A\",\"B\",\"A\")");
    CHECK(e.run("G^GETSIZE()").i == 2);
    CHECK(e.run("G^CONTAINS(\"B\")").b);
    e.run("G^REMOVE(\"B\")");
    CHECK(!e.run("G^CONTAINS(\"B\")").b);
    e.run("G^REMOVEALL()");
    CHECK(e.run("G^GETSIZE()").i == 0);
}

TEST_CASE("GROUP GETNAME (0x100026e4): the name of member i, null past the end") {
    Env e({"OBJECT=A", "A:TYPE=INTEGER", "OBJECT=B", "B:TYPE=INTEGER", "OBJECT=G", "G:TYPE=GROUP"});
    e.run("G^ADD(\"A\",\"B\")");
    CHECK(e.run("G^GETNAME(1)").s == "B");
    CHECK(e.run("G^GETNAME(2)").isNull());
    CHECK(e.run("G^GETNAME()").s == "G");  // no argument: garbage in the dll, the own name here
}

TEST_CASE("GROUP NEXT / PREV (0x100021ee 0x10004f7f) / markers / GETNAMEATMARKER (0x10005e48)") {
    Env e({"OBJECT=A", "A:TYPE=INTEGER", "OBJECT=B", "B:TYPE=INTEGER", "OBJECT=G", "G:TYPE=GROUP"});
    CHECK(e.run("G^GETMARKERPOS()").i == -1);
    e.run("G^ADD(\"A\",\"B\")");
    CHECK(e.run("G^NEXT()").s == "A");
    CHECK(e.run("G^NEXT()").s == "B");
    CHECK(e.run("G^NEXT()").s == "A");
    CHECK(e.run("G^PREV(3)").s == "B");
    CHECK(e.run("G^GETNAMEATMARKER()").s == "B");
    e.run("G^RESETMARKER()");
    CHECK(e.run("G^GETMARKERPOS()").i == -1);
    e.run("G^SETMARKERPOS(7)");
    CHECK(e.run("G^GETMARKERPOS()").i == 1);
}

TEST_CASE("GROUP NEXT / PREV step 1 whatever the argument (0x10061390 / 0x10061300 PUSH 0x1)") {
    Env e({"OBJECT=A", "A:TYPE=INTEGER", "OBJECT=B", "B:TYPE=INTEGER", "OBJECT=C", "C:TYPE=INTEGER", "OBJECT=D",
           "D:TYPE=INTEGER", "OBJECT=E", "E:TYPE=INTEGER", "OBJECT=G", "G:TYPE=GROUP"});
    e.run("G^ADD(\"A\",\"B\",\"C\",\"D\",\"E\")");
    CHECK(e.run("G^NEXT(3)").s == "A");
    CHECK(e.run("G^GETMARKERPOS()").i == 0);
    CHECK(e.run("G^NEXT(2)").s == "B");
    CHECK(e.run("G^PREV(4)").s == "A");
    CHECK(e.run("G^PREV(2)").s == "E");
    CHECK(e.run("G^GETMARKERPOS()").i == 4);
}

TEST_CASE("GROUP ADDCLONES (0x10003436): NAME_i from the group's container, no duplicate check") {
    Env e({"OBJECT=A", "A:TYPE=ARRAY", "OBJECT=G", "G:TYPE=GROUP"});
    e.run("A^CLONE(2)");
    e.run("G^ADDCLONES(\"A\")");
    e.run("G^ADDCLONES(\"A\",2,3)");  // A_3 does not exist
    CHECK(e.run("G^GETSIZE()").i == 3);
    CHECK(e.run("G^GETNAME(2)").s == "A_2");
}

TEST_CASE("GROUP CLONE / GETCLONEINDEX stay with the group; other methods go to every member, null result") {
    Env e({"OBJECT=A", "A:TYPE=INTEGER", "OBJECT=B", "B:TYPE=INTEGER", "OBJECT=G", "G:TYPE=GROUP"});
    e.run("G^ADD(\"A\",\"B\")");
    CHECK(e.run("G^ADD(1)").isNull());
    CHECK(e.run("G^INC()").isNull());
    CHECK(e.get("A").i == 1);
    CHECK(e.get("B").i == 1);
    CHECK(e.run("G^GET()").isNull());
    e.run("G^CLONE()");
    REQUIRE(e.scene.getObject("G_1"));
    CHECK(e.run("G_1^GETSIZE()").i == 2);
    CHECK(e.run("G_1^GETCLONEINDEX()").i == 1);
}

// ---- MULTIARRAY ---------------------------------------------------------------------

TEST_CASE("MULTIARRAY SET / GET (0x10005b55 0x10003c2e): index c1 * size0 + c0, so an x past 16 aliases") {
    Env e({"OBJECT=M", "M:TYPE=MULTIARRAY", "M:DIMENSIONS=2"});
    e.run("M^SET(1,1,\"v\")");
    CHECK(e.run("M^GET(1,1)").s == "v");
    CHECK(e.run("M^GET(17,0)").s == "v");  // 0 * 16 + 17 is cell (1, 1)
    CHECK(e.run("M^GET(2,2)").s == "NULL");
    e.run("M^SET(20,0,5)");  // grows x to 32, cells move
    CHECK(e.run("M^GET(1,1)").s == "v");
    CHECK(e.run("M^GET(33,0)").s == "v");
    CHECK(e.run("M^GET(20,0)").i == 5);
}

TEST_CASE("MULTIARRAY GETSIZE (0x1000651e): per dimension, doubled until the coordinate fits") {
    Env e({"OBJECT=M", "M:TYPE=MULTIARRAY", "M:DIMENSIONS=3"});
    CHECK(e.run("M^GETSIZE(2)").i == 16);
    e.run("M^SET(0,40,0,1)");
    CHECK(e.run("M^GETSIZE(1)").i == 64);
    CHECK(e.run("M^GETSIZE(0)").i == 16);
}

TEST_CASE("MULTIARRAY COUNT (0x10004309) / SAFEGET (0x100013f2)") {
    Env e({"OBJECT=M", "M:TYPE=MULTIARRAY", "M:DIMENSIONS=2"});
    e.run("M^SET(0,0,\"a\")");
    e.run("M^SET(3,0,\"A\")");
    e.run("M^SET(4,0,2)");
    CHECK(e.run("M^COUNT(\"a\")").i == 2);
    CHECK(e.run("M^SAFEGET(9,9)").type == VType::Int);
    CHECK(e.run("M^SAFEGET(9,9)").i == 0);
    CHECK(e.run("M^SAFEGET(4,0)").i == 2);
}

TEST_CASE("MULTIARRAY SAVE / LOAD (0x1000271b 0x10003ab2): dims, sizes, (index, element)..., total") {
    saves("bloomoo_test_data_marr");
    Env e({"OBJECT=M", "M:TYPE=MULTIARRAY", "M:DIMENSIONS=2", "OBJECT=N", "N:TYPE=MULTIARRAY", "N:DIMENSIONS=2"});
    e.run("M^SET(2,1,7)");
    e.run("M^SAVE(\"$t\\m.dat\")");
    auto d = platform::vfs().read("t/m.dat");
    REQUIRE(d);
    CHECK(d->size() == 4 + 8 + 4 + 8 + 4);
    e.run("N^SET(0,0,1)");
    e.run("N^LOAD(\"$t\\m.dat\")");
    CHECK(e.run("N^GET(2,1)").i == 7);
    CHECK(e.run("N^GET(0,0)").s == "NULL");
}

// ---- DATABASE -----------------------------------------------------------------------

namespace {
std::vector<std::string> dbLines() {
    return {"OBJECT=ST", "ST:TYPE=STRUCT", "ST:FIELDS=OBJ<STRING>,N<INTEGER>",
            "OBJECT=DB", "DB:TYPE=DATABASE", "DB:MODEL=ST"};
}
}

TEST_CASE("DATABASE FIND (0x10002a22): maps the cursor structure to the row, the cursor index stays") {
    saves("bloomoo_test_data_db1");
    platform::vfs().put("t/r.txt", "a|1\nb|2\nc|3\n");
    Env e(dbLines());
    e.run("DB^LOAD(\"$t\\r.txt\")");
    CHECK(e.run("DB^FIND(\"N\",3,0)").i == 2);
    CHECK(e.run("DB^GETCURSORPOS()").i == 0);
    e.run("ST^SET(\"DB_CURSOR\")");
    CHECK(e.run("ST^GETFIELD(\"OBJ\")").s == "c");
    CHECK(e.run("DB^FIND(\"N\",1,1)").i == -1);
}

TEST_CASE("DATABASE init (0x10007513): NAME_CURSOR has no fields until a row is mapped (CMC_Structure(CXString) 0x10006f28)") {
    saves("bloomoo_test_data_db0");
    Env e(dbLines());
    auto* cur = dynamic_cast<objects::Structure*>(e.scene.getObject("DB_CURSOR"));
    REQUIRE(cur);
    CHECK(cur->fields.empty());  // not a copy of the model
    e.run("ST^SET(\"z\",9)");
    e.run("DB^LOAD(\"$t\\none.txt\")");  // no file: no rows, nothing mapped
    e.run("DB^SELECT(0)");
    e.run("ST^SET(\"DB_CURSOR\")");      // the dll reads past the empty list; guarded: nothing
    CHECK(e.run("ST^GETFIELD(\"OBJ\")").s == "z");
    platform::vfs().put("t/r.txt", "a|1\n");
    e.run("DB^LOAD(\"$t\\r.txt\")");
    CHECK(cur->fields.size() == 2);
    CHECK(cur->mapped);
}

TEST_CASE("DATABASE ADD of RiKN looks by the argument's name, a literal is a nameless temporary") {
    Env e(dbLines());
    e.run("ST^SET(\"x\",5)");
    e.run("DB^ADD(\"ST\")");
    CHECK(e.run("DB^GETROWSNO()").i == 0);
    // the runner's insertAt 0x10051540 takes getName too: a literal finds nothing
    e.run("DB^INSERTAT(0,\"ST\")");
    CHECK(e.run("DB^GETROWSNO()").i == 0);
}

// RiKWA's add 0x100516a0 looks by the string value
TEST_CASE("DATABASE ADD (0x100061bd) / INSERTAT (0x10006276) / REMOVEAT (0x10002cf2) / GETROWSNO") {
    REQUIRE(engine::setGame("rikwa"));
    struct Back {
        ~Back() { engine::setGame("rikn"); }
    } back;
    Env e(dbLines());
    e.run("ST^SET(\"x\",5)");
    e.run("DB^ADD(\"ST\")");
    e.run("ST^SET(\"y\",6)");
    e.run("DB^INSERTAT(0,\"ST\")");  // getName of a literal: nothing (0x100519c0)
    CHECK(e.run("DB^GETROWSNO()").i == 1);
    e.run("DB^ADD(\"ST\")");
    CHECK(e.run("DB^GETROWSNO()").i == 2);
    e.run("DB^ADD()");  // no structure: nothing (the dll clones through null)
    e.run("DB^SELECT(1)");
    e.run("ST^SET(\"DB_CURSOR\")");
    // clone 0x10090be0 keeps the declare defaults, not the model's x / 5
    CHECK(e.run("ST^GETFIELD(\"OBJ\")").s == "");
    CHECK(e.run("ST^GETFIELD(\"N\")").i == 0);
    e.run("DB^REMOVEAT(0)");
    CHECK(e.run("DB^GETROWSNO()").i == 1);
    engine::setGame("rikn");
}

TEST_CASE("STRUCT clone N 0x10090750 / W 0x10090be0: fields declared at their defaults, the source set from itself") {
    Env e({"OBJECT=ST", "ST:TYPE=STRUCT", "ST:FIELDS=S<STRING>,I<INTEGER>,D<DOUBLE>,B<BOOL>"});
    e.run("ST^SET(\"txt\",7,2.5,TRUE)");
    auto* st = dynamic_cast<objects::Structure*>(e.scene.getObject("ST"));
    REQUIRE(st);
    auto c = st->cloneStruct(&e.scene, "ST");
    REQUIRE(c->fields.size() == 4);
    CHECK(c->fields[0].name == "ST_S");  // the variable named STRUCT_FIELD, as declared
    CHECK(c->fields[0].var->value().type == VType::Str);
    CHECK(c->fields[0].var->value().s == "");
    CHECK(c->fields[1].var->value().type == VType::Int);
    CHECK(c->fields[1].var->value().i == 0);
    CHECK(c->fields[2].var->value().type == VType::Dbl);
    CHECK(c->fields[2].var->value().d == 0.0);
    CHECK(c->fields[3].var->value().type == VType::Bool);
    CHECK(c->fields[3].var->value().b == false);
    // the source keeps its values (set with itself)
    CHECK(st->fields[0].var->value().s == "txt");
    CHECK(st->fields[1].var->value().i == 7);
    CHECK(st->fields[3].var->value().b == true);
    // the copy's variables are its own
    CHECK(c->fields[0].var.get() != st->fields[0].var.get());
}

TEST_CASE("DATABASE LOAD N 0x10051070: a row starts as the model's clone, so a `name|` row keeps VALUE \"\" whatever the model holds") {
    saves("bloomoo_test_data_db_clone");
    platform::vfs().put("t/s.txt", "scene_info|\ninventory|\nnotes|X11X\n");
    Env e({"OBJECT=STLINE", "STLINE:TYPE=STRUCT", "STLINE:FIELDS=NAME<STRING>,VALUE<STRING>",
           "OBJECT=DB", "DB:TYPE=DATABASE", "DB:MODEL=STLINE"});
    // what GSAVE^GGET leaves in the model before DBLOAD (BFITMP126: STLINE^SET("DBGVARS_CURSOR"))
    e.run("STLINE^SET(\"slot0_status\",\"empty\")");
    e.run("DB^LOAD(\"$t\\s.txt\")");
    CHECK(e.run("DB^FIND(\"NAME\",\"scene_info\",0)").i == 0);
    e.run("STLINE^SET(\"DB_CURSOR\")");
    CHECK(e.run("STLINE^GETFIELD(0)").s == "scene_info");
    CHECK(e.run("[STLINE|VALUE]").s == "");
    // the save writes the row as it was read
    e.run("STLINE^SET(\"slot0_status\",\"empty\")");
    e.run("DB^SAVE(\"$t\\o.txt\")");
    CHECK(*platform::vfs().read("t/o.txt") == "scene_info|\r\ninventory|\r\nnotes|X11X\r\n");
}

TEST_CASE("DATABASE REMOVE (0x10001e0b): every row whose field equals the value") {
    saves("bloomoo_test_data_db2");
    platform::vfs().put("t/r.txt", "a|1\nb|2\nA|3\n");
    Env e(dbLines());
    e.run("DB^LOAD(\"$t\\r.txt\")");
    e.run("DB^REMOVE(\"OBJ\",\"a\")");
    CHECK(e.run("DB^GETROWSNO()").i == 1);
    e.run("DB^SELECT(0)");
    e.run("ST^SET(\"DB_CURSOR\")");
    CHECK(e.run("ST^GETFIELD(\"OBJ\")").s == "b");
}

TEST_CASE("DATABASE LOAD / SAVE / SELECT / NEXT / PREV / REMOVEALL / GETCURSORPOS (0x10003639 0x100065a5 0x1000128a 0x1000428c 0x10004cd2)") {
    saves("bloomoo_test_data_db3");
    platform::vfs().put("t/r.txt", "a|1\nb|2\n");
    Env e(dbLines());
    e.run("DB^LOAD(\"$t\\r.txt\")");
    e.run("DB^LOAD(\"$t\\r.txt\")");  // rows add up
    CHECK(e.run("DB^GETROWSNO()").i == 4);
    e.run("DB^PREV()");
    CHECK(e.run("DB^GETCURSORPOS()").i == 3);
    e.run("DB^NEXT()");
    CHECK(e.run("DB^GETCURSORPOS()").i == 0);
    e.run("DB^SELECT(9)");
    CHECK(e.run("DB^GETCURSORPOS()").i == 0);
    e.run("DB^SELECT(1)");
    e.run("DB^SAVE(\"$t\\o.txt\")");
    CHECK(*platform::vfs().read("t/o.txt") == "a|1\r\nb|2\r\na|1\r\nb|2\r\n");
    e.run("DB^REMOVEALL()");
    CHECK(e.run("DB^GETROWSNO()").i == 0);
}

// ---- CNVLOADER ----------------------------------------------------------------------

TEST_CASE("CNVLOADER LOAD (0x100065dc): objects gathered in a GROUP named like the file, once; RELEASE (0x100059f7)") {
    saves("bloomoo_test_data_cnv");
    platform::vfs().put("t/x.cnv",
                          "OBJECT=XV\nXV:TYPE=ARRAY\nOBJECT=XB\nXB:TYPE=BEHAVIOUR\nXB:CODE={XV^ADD(1);}\n");
    // made by the application (CMC_Application::initialize 0x100044a8), not by an element
    Env e({});
    e.scene.adopt(std::make_unique<objects::CnvLoader>(&e.scene, nullptr));
    e.run("CNVLOADER^LOAD(\"$t\\x.cnv\")");
    REQUIRE(e.scene.getObject("XV"));
    auto* g = dynamic_cast<objects::Group*>(e.scene.getObject("$t\\x.cnv"));
    REQUIRE(g);
    CHECK(g->members.size() == 2);
    e.run("XV^ADD(9)");
    e.run("CNVLOADER^LOAD(\"$t\\x.cnv\")");  // the group's name is taken: nothing
    CHECK(e.run("XV^GETSIZE()").i == 1);
    e.run("XV^CLONE(1)");
    REQUIRE(e.scene.getObject("XV_1"));
    e.run("CNVLOADER^RELEASE(\"$t\\x.cnv\")");
    CHECK(!e.scene.getObject("XV"));
    CHECK(!e.scene.getObject("XV_1"));
    CHECK(!e.scene.getObject("XB"));
    CHECK(!e.scene.getObject("$t\\x.cnv"));
}

// ---- CLASS --------------------------------------------------------------------------

TEST_CASE("CLASS NEW (0x100075ea) / DELETE (0x10006708) / methods through runClass (0x10007a9f)") {
    saves("bloomoo_test_data_cls");
    platform::vfs().put("common/classes/tc.class",
                          "OBJECT=V\nV:TYPE=INTEGER\n"
                          "OBJECT=CONSTRUCTOR\nCONSTRUCTOR:TYPE=BEHAVIOUR\nCONSTRUCTOR:CODE={V^SET($2);}\n"
                          "OBJECT=TWICE\nTWICE:TYPE=BEHAVIOUR\nTWICE:CODE={V^MUL(2);@RETURN(V);}\n"
                          "OBJECT=DESTRUCTOR\nDESTRUCTOR:TYPE=BEHAVIOUR\nDESTRUCTOR:CODE={LOG^SET($2);}\n");
    Env e({"OBJECT=CL", "CL:TYPE=CLASS", "CL:DEF=tc.class", "CL:BASE=", "OBJECT=LOG", "LOG:TYPE=STRING"});
    e.run("CL^NEW(\"I\",21)");
    REQUIRE(e.scene.getObject("I"));
    CHECK(e.run("I^TWICE()").s == "42");  // @RETURN stores a string
    CHECK(e.run("I^GETNAME()").isNull());  // a CMC_Runner name: case 99, the class run(int) ignores it
    CHECK(e.run("I^NOSUCH()").isNull());
    // NEW works on an instance too
    e.run("I^NEW(\"J\",1)");
    CHECK(e.scene.getObject("J"));
    e.run("CL^DELETE(\"I\",\"bye\")");  // DESTRUCTOR gets the arguments
    CHECK(!e.scene.getObject("I"));
    CHECK(e.get("LOG").s == "bye");
}

TEST_CASE("CLASS NEW / DELETE: a \"[...]\" name is calculated for the name and again for the method's params (0x100075ea, 0x10006708)") {
    saves("bloomoo_test_data_cls2");
    platform::vfs().put("common/classes/tc.class",
                          "OBJECT=V\nV:TYPE=INTEGER\n"
                          "OBJECT=CONSTRUCTOR\nCONSTRUCTOR:TYPE=BEHAVIOUR\nCONSTRUCTOR:CODE={V^SET($2);}\n"
                          "OBJECT=DESTRUCTOR\nDESTRUCTOR:TYPE=BEHAVIOUR\nDESTRUCTOR:CODE={V^SET(0);}\n");
    Env e({"OBJECT=CL", "CL:TYPE=CLASS", "CL:DEF=tc.class", "CL:BASE=", "OBJECT=CNT", "CNT:TYPE=INTEGER",
           "OBJECT=N", "N:TYPE=STRING", "N:VALUE=K"});
    // getParameter for the name, then runClass builds CONSTRUCTOR's params from the vector
    e.run("CL^NEW([N+[CNT^INC()]],21)");
    CHECK(e.get("CNT").i == 2);
    e.run("CL^DELETE([N+[CNT^INC()]])");
    CHECK(e.get("CNT").i == 4);
    // a name that finds nothing runs no DESTRUCTOR: calculated once
    e.run("CL^DELETE([\"NONE\"+[CNT^INC()]])");
    CHECK(e.get("CNT").i == 5);
}

// ---- RAND ---------------------------------------------------------------------------

TEST_CASE("RAND GET (0x10003ac1) / GETPLENTY (0x100060a5)") {
    Env e({"OBJECT=AR", "AR:TYPE=ARRAY", "OBJECT=V", "V:TYPE=INTEGER"});
    Container* sc = &e.scene;
    sc->adopt(std::make_unique<objects::RandomObj>(sc));
    CHECK(e.run("RANDOM^GET()").i == 0);
    int r = e.run("RANDOM^GET(5,3)").i;
    CHECK(r >= 5);
    CHECK(r < 8);
    e.run("RANDOM^GETPLENTY(\"AR\",3,0,3,TRUE)");
    CHECK(e.run("AR^GETSIZE()").i == 3);
    CHECK(e.run("AR^GETSUMVALUE()").i == 3);
    e.run("RANDOM^GETPLENTY(\"V\",3,0,3,TRUE)");  // not an array: its vt 0xa4 (below)
    CHECK(e.get("V").i == 0);
}

TEST_CASE("RAND GETPLENTY over 10000: the old buffer, then reads past its slots (N 0x1007d5b0)") {
    Env e({"OBJECT=AR", "AR:TYPE=ARRAY"});
    Container* sc = &e.scene;
    sc->adopt(std::make_unique<objects::RandomObj>(sc));
    // the guard: the 10000 slots, then it stops
    e.run("RANDOM^GETPLENTY(\"AR\",10001,0,5,FALSE)");
    CHECK(e.run("AR^GETSIZE()").i == 10000);
    // strict: slot 10000 is past the buffer
    std::fflush(stdout);
    std::fflush(stderr);
    pid_t pid = fork();
    if (pid == 0) {
        std::signal(SIGABRT, SIG_DFL);
        std::fclose(stderr);
        objects::strictMode() = true;
        e.run("RANDOM^GETPLENTY(\"AR\",10001,0,5,FALSE)");
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    CHECK((WIFSIGNALED(st) && WTERMSIG(st) == SIGABRT));
}

// ---- STRUCT -------------------------------------------------------------------------

TEST_CASE("STRUCT declare (0x10003558): unknown field types are skipped") {
    Env e({"OBJECT=ST", "ST:TYPE=STRUCT", "ST:FIELDS=A<STRING>,B<FLOAT>,C<integer>"});
    e.run("ST^SET(\"x\",7)");
    CHECK(e.run("ST^GETFIELD(1)").i == 7);
    CHECK(e.run("ST^GETFIELD(\"C\")").i == 7);
    CHECK(e.run("ST^GETFIELD(\"B\")").isNull());
}

TEST_CASE("STRUCT SET (0x10005ee3): one argument copies another structure, more set fields in order") {
    Env e({"OBJECT=ST", "ST:TYPE=STRUCT", "ST:FIELDS=A<STRING>,B<INTEGER>",
           "OBJECT=S2", "S2:TYPE=STRUCT", "S2:FIELDS=A<STRING>,B<INTEGER>"});
    e.run("S2^SET(\"q\",\"12\")");
    CHECK(e.run("S2^GETFIELD(1)").i == 12);
    e.run("ST^SET(\"S2\")");
    CHECK(e.run("ST^GETFIELD(\"A\")").s == "q");
    e.run("ST^SET(\"a\",1,2)");  // past the fields: stops
    CHECK(e.run("ST^GETFIELD(1)").i == 1);
}

TEST_CASE("STRUCT SETFIELD (0x10002392): the getField name rule, last '_' part, case sensitive") {
    Env e({"OBJECT=ST", "ST:TYPE=STRUCT", "ST:FIELDS=OBJ<STRING>,MY_X<INTEGER>"});
    e.run("ST^SETFIELD(\"X\",4)");
    CHECK(e.run("ST^GETFIELD(1)").i == 4);
    e.run("ST^SETFIELD(\"MY_X\",9)");
    e.run("ST^SETFIELD(\"obj\",\"z\")");
    CHECK(e.run("ST^GETFIELD(1)").i == 4);
    CHECK(e.run("ST^GETFIELD(0)").s == "");
    e.run("ST^SETFIELD(\"OBJ\",\"z\")");
    CHECK(e.run("ST^GETFIELD(0)").s == "z");
}

// ---- variables ------------------------------------------------------------------------

namespace {
std::vector<std::string> counted(const std::string& type, const std::string& value) {
    return {"OBJECT=N", "N:TYPE=INTEGER", "OBJECT=B", "B:TYPE=INTEGER",
            "OBJECT=V", "V:TYPE=" + type, "V:VALUE=" + value,
            "V:ONCHANGED={N^INC();}", "V:ONBRUTALCHANGED={B^INC();}"};
}
}

TEST_CASE("variable signals (0x10005457): ONBRUTALCHANGED^value first, ONCHANGED^value only when changed") {
    Env e({"OBJECT=V", "V:TYPE=INTEGER", "V:ONCHANGED^5={F^INC();}", "V:ONCHANGED={P^INC();}",
           "V:ONBRUTALCHANGED={BR^INC();}", "OBJECT=F", "F:TYPE=INTEGER", "OBJECT=P", "P:TYPE=INTEGER",
           "OBJECT=BR", "BR:TYPE=INTEGER"});
    e.run("V^SET(5)");
    CHECK(e.get("F").i == 1);
    CHECK(e.get("P").i == 0);
    e.run("V^SET(5)");
    CHECK(e.get("BR").i == 2);
    CHECK(e.get("F").i == 1);
    e.run("V^SET(6)");
    CHECK(e.get("P").i == 1);
}

TEST_CASE("TOINI (0x1000733d / init 0x10007a77 / onChange 0x10005457): read at init, written on each change; RESETINI / SETDEFAULT") {
    saves("bloomoo_test_data_toini");
    platform::vfs().put("bloomoo.ini", "[MAIN]\r\nINI=Toini.ini\r\n");
    objects::iniPut("S", "V", "17");
    Env e({"OBJECT=V", "V:TYPE=INTEGER", "V:VALUE=3", "V:TOINI=TRUE", "V:DEFAULT=8",
           "OBJECT=W", "W:TYPE=STRING", "W:VALUE=abc", "W:TOINI=TRUE", "OBJECT=Q", "Q:TYPE=INTEGER"});
    CHECK(e.get("V").i == 17);
    CHECK(objects::iniGet("S", "W") == "abc");  // missing: the current value is put
    e.run("V^SET(4)");
    CHECK(objects::iniGet("s", "v") == "4");
    e.run("V^RESETINI()");
    CHECK(e.get("V").i == 8);
    CHECK(objects::iniGet("S", "V") == "8");
    e.run("V^SETDEFAULT(1)");
    e.run("V^RESETINI()");
    CHECK(e.get("V").i == 1);
    e.run("Q^SETDEFAULT(5)");
    e.run("Q^RESETINI()");  // not TOINI: nothing
    CHECK(e.get("Q").i == 0);
    CHECK(objects::iniFile() == "toini.ini");
}

TEST_CASE("SET (0x100071a8) / GET (0x100011b8) / ADD (0x100019b0) / INC / CLEAR") {
    Env e(counted("STRING", "hello"));
    CHECK(e.run("V^GET(1)").s == "e");
    CHECK(e.run("V^GET(1,-1)").s == "ello");
    CHECK(e.run("V^GET(1,2)").s == "el");
    CHECK(e.run("V^ADD(\"!\")").s == "hello!");
    e.run("V^INC()");  // a string's inc is empty
    CHECK(e.get("B").i == 1);
    e.run("V^CLEAR()");
    CHECK(e.get("V").s == "");
    CHECK(e.get("N").i == 2);
    Env i(counted("INTEGER", "1"));
    i.run("V^INC()");
    CHECK(i.get("V").i == 2);
    i.run("V^SET(\"7\")");
    CHECK(i.get("V").i == 7);
}

TEST_CASE("SWITCH (0x100057fe): the other of two values; a string compares with case, a bool just toggles") {
    Env s({"OBJECT=V", "V:TYPE=STRING", "V:VALUE=abc"});
    s.run("V^SWITCH(\"ABC\",\"x\")");
    CHECK(s.get("V").s == "ABC");
    s.run("V^SWITCH(\"ABC\",\"x\")");
    CHECK(s.get("V").s == "x");
    Env b({"OBJECT=V", "V:TYPE=BOOL"});
    b.run("V^SWITCH()");
    CHECK(b.get("V").b);
    Env i({"OBJECT=V", "V:TYPE=INTEGER", "V:VALUE=1"});
    i.run("V^SWITCH(1,2)");
    CHECK(i.get("V").i == 2);
}

TEST_CASE("ABS / AND / OR / XOR / NOT (0x10001938 0x1000354e 0x10003292 0x10001055 0x10001faa): through CMC_Integer on any type") {
    Env e(counted("INTEGER", "12"));
    CHECK(e.run("V^ABS(-5)").i == 5);
    CHECK(e.get("V").i == 5);
    CHECK(e.run("V^AND(4)").i == 4);
    CHECK(e.run("V^OR(3)").i == 7);
    CHECK(e.run("V^XOR(1)").i == 6);
    CHECK(e.run("V^NOT()").i == ~6);
    // onChange gets the low byte: 256 has none
    int n = e.get("N").i;
    e.run("V^ABS(256)");
    CHECK(e.get("N").i == n);
    // a DOUBLE: the low dword of its 8 bytes
    Env d({"OBJECT=V", "V:TYPE=DOUBLE", "V:VALUE=1.5"});
    CHECK(d.run("V^OR(1)").i == 1);
    CHECK(d.get("V").d == std::nextafter(1.5, 2.0));
    Env s({"OBJECT=V", "V:TYPE=STRING", "V:VALUE=abc"});
    CHECK(s.run("V^NOT()").s == "cba");
}

TEST_CASE("SQRT / SGN on an INTEGER (0x100035c6 0x1000317f): its value and default read as one double") {
    Env e({"OBJECT=V", "V:TYPE=INTEGER", "V:VALUE=4", "V:DEFAULT=0"});
    double in = bitsToDouble(4);
    double r = e.run("V^SQRT()").d;
    CHECK(r == std::sqrt(in));
    uint64_t u;
    std::memcpy(&u, &r, 8);
    CHECK(e.get("V").i == (int)(uint32_t)u);
    CHECK(e.run("V^SGN()").i == 0);  // the denormal is 0 as a float
    Env d({"OBJECT=V", "V:TYPE=DOUBLE", "V:VALUE=-0.25"});
    CHECK(d.run("V^SGN()").i == -1);
}

TEST_CASE("CLAMP (0x1000769e): INTEGER and DOUBLE only") {
    Env i({"OBJECT=V", "V:TYPE=INTEGER", "V:VALUE=9"});
    CHECK(i.run("V^CLAMP(1,3)").i == 3);
    Env d({"OBJECT=V", "V:TYPE=DOUBLE", "V:VALUE=0.5"});
    CHECK(d.run("V^CLAMP(1,3)").d == 1.0);
    Env s({"OBJECT=V", "V:TYPE=STRING", "V:VALUE=9"});
    CHECK(s.run("V^CLAMP(1,3)").isNull());
}

TEST_CASE("LENGTH (0x10006cc1): float squares summed as floats; a STRING's length") {
    Env d({"OBJECT=V", "V:TYPE=DOUBLE"});
    CHECK(d.run("V^LENGTH(3,4)").d == 5.0);
    double r = d.run("V^LENGTH(0.1,0.2)").d;
    float yy = (float)(0.2 * 0.2), xx = (float)(0.1 * 0.1);
    CHECK(r == (double)(float)std::sqrt((double)(float)((double)xx + (double)yy)));
    Env s({"OBJECT=V", "V:TYPE=STRING", "V:VALUE=abcd"});
    CHECK(s.run("V^LENGTH()").i == 4);
}

TEST_CASE("ARCTAN (0x100068b1) / ARCTANEX (0x10003ef4): degrees with pi 3.141592654, 360 added below 0") {
    Env d({"OBJECT=V", "V:TYPE=DOUBLE"});
    // atan(1) * 180 / 3.141592654 at the crt's 53 bits, as a literal: a long double expectation
    // would be 80 bits on x86_64 and 64 on arm64
    CHECK(d.run("V^ARCTAN(1)").d == 0x1.67ffffff361c1p+5);  // 44.99999999412422
    CHECK(d.get("V").d == d.run("V^ARCTAN(1)").d);
    CHECK(std::fabs(d.run("V^ARCTANEX(1,-1)").d - 135.0) < 1e-6);
    CHECK(std::fabs(d.run("V^ARCTANEX(-1,0)").d - 270.0) < 1e-6);
    CHECK(d.run("V^ARCTANEX(-1,0,100)").d == 10.0);  // _ftol(370) % 360
}

TEST_CASE("POWER (0x10004ff7): INTEGER by squaring and _ftol, DOUBLE as floats, other types null") {
    Env i({"OBJECT=V", "V:TYPE=INTEGER", "V:VALUE=2"});
    CHECK(i.run("V^POWER(10)").i == 1024);
    i.run("V^SET(2)");
    CHECK(i.run("V^POWER(-1)").i == 0);
    i.run("V^SET(3)");
    CHECK(i.run("V^POWER(40)").i == (int)0x80000000u);  // out of range
    Env d({"OBJECT=V", "V:TYPE=DOUBLE", "V:VALUE=1.1"});
    CHECK(d.run("V^POWER(2)").d == (double)(float)std::pow((double)(float)1.1, 2.0));
    Env b({"OBJECT=V", "V:TYPE=BOOL"});
    CHECK(b.run("V^POWER(2)").isNull());
}

TEST_CASE("LOG (0x10001feb): DOUBLE only, float log of the float argument") {
    Env d({"OBJECT=V", "V:TYPE=DOUBLE"});
    CHECK(d.run("V^LOG(10)").d == (double)(float)std::log((double)(float)10.0));
    CHECK(d.get("V").d == d.run("V^LOG(10)").d);
    Env i({"OBJECT=V", "V:TYPE=INTEGER"});
    CHECK(i.run("V^LOG(10)").isNull());
}

TEST_CASE("ROUND (0x100074e6): DOUBLE only, +1 when _ftol(x * 100) % 100 >= 50") {
    Env d({"OBJECT=V", "V:TYPE=DOUBLE", "V:VALUE=250.7"});
    CHECK(d.run("V^ROUND()").i == 251);
    d.run("V^SET(1.9)");
    CHECK(d.run("V^ROUND()").i == 2);
    Env i({"OBJECT=V", "V:TYPE=INTEGER"});
    CHECK(i.run("V^ROUND()").isNull());
}

TEST_CASE("MAXA / MINA (0x1000583a 0x10005b14) / SINUS / COSINUS (0x10005ed9 0x1000247d)") {
    Env d({"OBJECT=V", "V:TYPE=DOUBLE"});
    CHECK(d.run("V^MAXA(1,5,3)").d == 5.0);
    CHECK(d.run("V^MINA(4,-2,3)").d == -2.0);
    CHECK(d.get("V").d == -2.0);
    CHECK(d.run("V^SINUS(90)").d == 1.0);
    CHECK(std::fabs(d.run("V^COSINUS(60)").d - 0.5) < 1e-6);
}

TEST_CASE("ISUPPERLETTER (0x10004831): A..Z and the cp1250 capitals, FALSE for other types") {
    Env s({"OBJECT=V", "V:TYPE=STRING", "V:VALUE=aB[\xa3\xb3"});
    CHECK(!s.run("V^ISUPPERLETTER(0)").b);
    CHECK(s.run("V^ISUPPERLETTER(1)").b);
    CHECK(!s.run("V^ISUPPERLETTER(2)").b);
    CHECK(s.run("V^ISUPPERLETTER(3)").b);  // capital L stroke
    CHECK(!s.run("V^ISUPPERLETTER(4)").b);
    Env i({"OBJECT=V", "V:TYPE=INTEGER"});
    CHECK(i.run("V^ISUPPERLETTER(0)").type == VType::Bool);
    CHECK(!i.run("V^ISUPPERLETTER(0)").b);
}

TEST_CASE("UPPER / LOWER / FIND / CUT / REPLACEAT / INSERTAT / REPLACE / SUB on a STRING") {
    Env s(counted("STRING", "abcabc"));
    s.run("V^UPPER()");
    CHECK(s.get("V").s == "ABCABC");
    s.run("V^LOWER()");
    CHECK(s.get("N").i == 2);
    CHECK(s.run("V^FIND(\"c\",3)").i == 5);
    s.run("V^REPLACE(\"bc\",\"X\")");
    CHECK(s.get("V").s == "aXaX");
    CHECK(s.get("N").i == 2);  // setValue on a string: onChange(false)
    s.run("V^INSERTAT(1,\"-\",2)");
    CHECK(s.get("V").s == "a--XaX");
    s.run("V^REPLACEAT(0,\"zz\")");
    CHECK(s.get("V").s == "zz-XaX");
    s.run("V^SUB(1,2)");
    CHECK(s.get("V").s == "zXaX");
    s.run("V^CUT(1,2)");
    CHECK(s.get("V").s == "Xa");
    Env i({"OBJECT=V", "V:TYPE=INTEGER"});
    CHECK(i.run("V^FIND(\"1\")").isNull());
}

TEST_CASE("RANDOM (0x10005420): an INTEGER takes the value, other types only return it") {
    Env i({"OBJECT=V", "V:TYPE=INTEGER", "V:VALUE=-1"});
    int r = i.run("V^RANDOM(3)").i;
    CHECK(r >= 0);
    CHECK(r < 3);
    CHECK(i.get("V").i == r);
    Env s({"OBJECT=V", "V:TYPE=STRING", "V:VALUE=k"});
    s.run("V^RANDOM(5,2)");
    CHECK(s.get("V").s == "k");
    CHECK(i.run("V^RANDOM()").i == 0);
}

// ---- ARRAY / MULTIARRAY parity fixes ------------------------------------------------

namespace {
uint32_t le32(const std::string& d, size_t o) {
    return (uint8_t)d[o] | (uint8_t)d[o + 1] << 8 | (uint8_t)d[o + 2] << 16 | (uint32_t)(uint8_t)d[o + 3] << 24;
}

void put32(std::string& d, uint32_t v) {
    for (int i = 0; i < 4; i++) d += (char)((v >> (8 * i)) & 0xff);
}

// runs fn in a child with strict mode on: 'a' when it aborted (strictCrash), 'h' when it still
// ran after two seconds (a dll hang), 'r' when it returned
char strictOutcome(const std::function<void()>& fn) {
    std::fflush(stdout);
    std::fflush(stderr);
    pid_t pid = fork();
    if (pid == 0) {
        std::signal(SIGABRT, SIG_DFL);
        std::signal(SIGALRM, SIG_DFL);
        std::freopen("/dev/null", "w", stderr);  // keep the FILE alive: strictCrash still prints to it
        objects::strictMode() = true;
        alarm(2);
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    if (WIFSIGNALED(st) && WTERMSIG(st) == SIGABRT) return 'a';
    if (WIFSIGNALED(st) && WTERMSIG(st) == SIGALRM) return 'h';
    return 'r';
}
}

TEST_CASE("RAND GETPLENTY into another type: its vt 0xa4 with the temp INTEGER (N 0x1007d6fd)") {
    Env e({"OBJECT=V", "V:TYPE=INTEGER", "OBJECT=T", "T:TYPE=TIMER"});
    Container* sc = &e.scene;
    sc->adopt(std::make_unique<objects::RandomObj>(sc));
    // an INTEGER's vt 0xa4 is clear(): once, then the stack is 4 bytes off and the dll crashes
    e.run("V^SET(7)");
    e.run("RANDOM^GETPLENTY(\"V\",3,0,3,TRUE)");
    CHECK(e.get("V").i == 0);
    CHECK(strictOutcome([&] { e.run("RANDOM^GETPLENTY(\"V\",3,0,3,TRUE)"); }) == 'a');
    // a TIMER's slot is 0: the call crashes
    CHECK(strictOutcome([&] { e.run("RANDOM^GETPLENTY(\"T\",1,0,3,TRUE)"); }) == 'a');
    // no round, no call; no object and a round: a call through null
    CHECK(strictOutcome([&] { e.run("RANDOM^GETPLENTY(\"V\",0,0,3,TRUE)"); }) == 'r');
    CHECK(strictOutcome([&] { e.run("RANDOM^GETPLENTY(\"NONE\",2,0,3,TRUE)"); }) == 'a');
}

TEST_CASE("ARRAY SAVE / LOAD of a DOUBLE (0x100f0600 / 0x100f03b0): i32 _ftol2(v * 10000), read back / 10000") {
    saves("bloomoo_test_data_dbl");
    Env e({"OBJECT=AR", "AR:TYPE=ARRAY", "OBJECT=B", "B:TYPE=ARRAY", "OBJECT=D", "D:TYPE=DOUBLE"});
    for (const char* v : {"1.23456789", "-1.99999", "10000000000"}) {
        e.run(std::string("D^SET(") + v + ")");
        e.run("AR^ADD(D)");
    }
    REQUIRE(e.run("AR^GET(2)").type == VType::Dbl);
    e.run("AR^SAVE(\"$t\\d.arr\")");
    auto d = platform::vfs().read("t/d.arr");
    REQUIRE(d);
    REQUIRE(d->size() == 4 + 3 * 8);
    CHECK(le32(*d, 4) == 4);
    CHECK((int32_t)le32(*d, 8) == 12345);    // truncated, not rounded
    CHECK((int32_t)le32(*d, 16) == -19999);  // toward zero
    CHECK(le32(*d, 24) == 0x80000000u);      // cvttsd2si out of range
    e.run("B^LOAD(\"$t\\d.arr\")");
    REQUIRE(e.run("B^GETSIZE()").i == 3);
    CHECK(e.run("B^GET(0)").d == 12345 / 10000.0);
    CHECK(e.run("B^GET(1)").d == -19999 / 10000.0);
    CHECK(e.run("B^GET(2)").d == -2147483648.0 / 10000.0);
}

TEST_CASE("ARRAY LOAD of bad data (VariableFactory::restore 0x1009f140, CMC_Bool::restore 0x100461e0): fread on, low bytes") {
    saves("bloomoo_test_data_bad");
    std::string f;
    put32(f, 6);  // count: one more than the file holds
    put32(f, 1), put32(f, 7);
    put32(f, 3), put32(f, 0x100);  // the bool is the low byte: false
    put32(f, 3), put32(f, 0x1ff);
    put32(f, 2), put32(f, 5), f += std::string("ab\0cd", 5);  // up to the NUL
    put32(f, 1), f += "\x34\x12";  // a short int: the low bytes
    platform::vfs().put("t/b.arr", f);
    Env e({"OBJECT=AR", "AR:TYPE=ARRAY"});
    e.run("AR^LOAD(\"$t\\b.arr\")");
    REQUIRE(e.run("AR^GETSIZE()").i == 5);  // the sixth type is never read: unknown, the load ends
    CHECK(e.run("AR^GET(0)").i == 7);
    CHECK(e.run("AR^GET(1)").type == VType::Bool);
    CHECK(e.run("AR^GET(1)").b == 0);
    CHECK(e.run("AR^GET(2)").b == 0xff);
    CHECK(e.run("AR^GET(3)").s == "ab");
    CHECK(e.run("AR^GET(4)").i == 0x1234);
    // the store writes the byte as it is
    e.run("AR^SAVE(\"$t\\c.arr\")");
    CHECK(le32(*platform::vfs().read("t/c.arr"), 4 + 8 + 8 + 4) == 0xffu);
    // an unknown type is vt 0xe4 on null in the dll
    std::string u;
    put32(u, 2), put32(u, 1), put32(u, 3), put32(u, 9), put32(u, 1);
    platform::vfs().put("t/u.arr", u);
    e.run("AR^LOAD(\"$t\\u.arr\")");
    CHECK(e.run("AR^GETSIZE()").i == 1);
    CHECK(strictOutcome([&] { e.run("AR^LOAD(\"$t\\u.arr\")"); }) == 'a');
    CHECK(strictOutcome([&] { e.run("AR^LOAD(\"$t\\c.arr\")"); }) == 'r');
}

TEST_CASE("MULTIARRAY LOAD (0x10070040): no file leaves null tables, a negative cell writes before the table") {
    saves("bloomoo_test_data_mload");
    std::vector<std::string> m = {"OBJECT=M", "M:TYPE=MULTIARRAY", "M:DIMENSIONS=2"};
    {
        Env e(m);
        e.run("M^SET(1,1,5)");
        e.run("M^LOAD(\"$t\\none.dat\")");
        CHECK(e.run("M^GET(1,1)").s == "NULL");  // guarded: the dll reads sizes[0] through null
        CHECK(e.run("M^GETSIZE(0)").i == 0);
        e.run("M^SET(1,1,5)");  // validateSize copies the null sizes: nothing here
        e.run("M^SAVE(\"$t\\o.dat\")");
        auto d = platform::vfs().read("t/o.dat");
        REQUIRE(d);
        CHECK(*d == std::string("\x02\0\0\0", 4));  // the dims, then the crash
        e.scene.removeObject(e.scene.getObject("M"));  // the destructor's removeAll: total 1, no table
    }
    for (const char* call : {"M^GET(0,0)", "M^SET(0,0,1)", "M^GETSIZE(0)", "M^COUNT(1)", "M^LOAD(\"$t\\none.dat\")"}) {
        Env e(m);
        e.run("M^LOAD(\"$t\\none.dat\")");
        CHECK(strictOutcome([&] { e.run(call); }) == 'a');
    }
    CHECK(strictOutcome([&] {
        Env e(m);
        e.run("M^LOAD(\"$t\\none.dat\")");
    }) == 'a');  // the scene goes, the destructor crashes
    std::string f;
    put32(f, 2), put32(f, 2), put32(f, 2);  // total 4
    put32(f, (uint32_t)-1), put32(f, 1), put32(f, 9);
    put32(f, 1), put32(f, 1), put32(f, 6);
    put32(f, 4);  // at the total: the end
    platform::vfs().put("t/n.dat", f);
    Env e(m);
    e.run("M^LOAD(\"$t\\n.dat\")");
    CHECK(e.run("M^GETSIZE(1)").i == 2);
    CHECK(e.run("M^GET(1,0)").i == 6);
    CHECK(e.run("M^COUNT(9)").i == 0);
    CHECK(strictOutcome([&] { e.run("M^LOAD(\"$t\\n.dat\")"); }) == 'a');
}

TEST_CASE("ARRAY NEXT / PREV on an empty array (0x1003a2e0 / 0x1003a2a0): a hang or a read outside, by the sign") {
    Env e({"OBJECT=AR", "AR:TYPE=ARRAY"});
    CHECK(e.run("AR^NEXT()").isNull());  // -1 + 1 = 0: size <= 0 for ever
    CHECK(e.run("AR^GETMARKERPOS()").i == 0);
    e.run("AR^RESETMARKER()");
    CHECK(strictOutcome([&] { e.run("AR^NEXT()"); }) == 'h');
    CHECK(strictOutcome([&] { e.run("AR^NEXT(-1)"); }) == 'a');  // -2: no loop, element -2
    CHECK(strictOutcome([&] { e.run("AR^PREV()"); }) == 'h');    // -2 < 0 for ever
    CHECK(strictOutcome([&] { e.run("AR^PREV(-1)"); }) == 'a');  // 0: element 0 of nothing
    CHECK(e.run("AR^PREV(-1)").isNull());
    CHECK(e.run("AR^GETMARKERPOS()").i == 0);
    // a step against the direction leaves the marker outside a full vector too
    e.run("AR^ADD(1,2,3)");
    e.run("AR^RESETMARKER()");
    CHECK(strictOutcome([&] { e.run("AR^NEXT(-3)"); }) == 'a');
    CHECK(strictOutcome([&] { e.run("AR^PREV(-5)"); }) == 'a');
    CHECK(e.run("AR^PREV(-2)").i == 2);  // -1 + 2 = 1
    CHECK(e.run("AR^NEXT(7)").i == 3);   // 8 - 3 - 3
}

TEST_CASE("MULTIARRAY validateSize (0x100703b0): a size of 0 doubles for ever, so does one that wraps to 0") {
    saves("bloomoo_test_data_mgrow");
    std::string f;
    put32(f, 2), put32(f, 0), put32(f, 4);  // total 0
    put32(f, 0);
    platform::vfs().put("t/z.dat", f);
    Env e({"OBJECT=M", "M:TYPE=MULTIARRAY", "M:DIMENSIONS=2", "OBJECT=W", "W:TYPE=MULTIARRAY", "W:DIMENSIONS=2"});
    e.run("M^LOAD(\"$t\\z.dat\")");
    CHECK(e.run("M^GETSIZE(0)").i == 0);
    e.run("M^SET(0,0,1)");  // guarded: nothing grows
    CHECK(e.run("M^GETSIZE(0)").i == 0);
    CHECK(strictOutcome([&] { e.run("M^SET(0,0,1)"); }) == 'h');
    CHECK(strictOutcome([&] { e.run("M^SET(0,9,1)"); }) == 'h');  // the first dimension already
    // 16 doubled past 2^30 is INT_MIN, then 0
    CHECK(strictOutcome([&] { e.run("W^SET(1073741824,0,1)"); }) == 'h');
    // 2^30 fits it, and 2^30 * 16 cells wrap to a table of 0: the set writes past it
    CHECK(strictOutcome([&] { e.run("W^SET(1073741823,0,1)"); }) == 'a');
    e.run("W^SET(1073741823,0,1)");
    CHECK(e.run("W^GETSIZE(0)").i == 1073741824);
    CHECK(e.run("W^GET(1073741823,0)").s == "NULL");
}

TEST_CASE("MULTIARRAY(container, name) (0x1006fa10): 2 dimensions, total 0, no sizes, no table") {
    saves("bloomoo_test_data_mname");
    Env e({});
    auto m = std::make_unique<objects::MultiArray>(&e.scene, nullptr);
    m->setName("M");
    CHECK(m->dimensions == 2);
    CHECK(m->totalCells == 0);
    CHECK(m->sizes.empty());
    e.scene.adopt(std::move(m));
    CHECK(e.run("M^GET(0,0)").s == "NULL");
    CHECK(e.run("M^GETSIZE(0)").i == 0);
    for (const char* call : {"M^GET(0,0)", "M^SET(0,0,1)", "M^GETSIZE(0)", "M^SAVE(\"$t\\o.dat\")"})
        CHECK(strictOutcome([&] { e.run(call); }) == 'a');
    CHECK(strictOutcome([&] { e.run("M^COUNT(1)"); }) == 'r');  // the loop runs to the total, 0
    std::string f;
    put32(f, 2), put32(f, 2), put32(f, 2), put32(f, 3), put32(f, 1), put32(f, 8), put32(f, 4);
    platform::vfs().put("t/g.dat", f);
    CHECK(strictOutcome([&] { e.run("M^LOAD(\"$t\\g.dat\")"); }) == 'r');  // removeAll over 0 cells
    e.run("M^LOAD(\"$t\\g.dat\")");
    CHECK(e.run("M^GET(1,1)").i == 8);
}

TEST_CASE("ARRAY serialize (0x1003aa90): the SENDONCHANGE byte only; MULTIARRAY serialize (0x100702f0) is empty") {
    Env e({"OBJECT=AR", "AR:TYPE=ARRAY", "AR:SENDONCHANGE=TRUE", "OBJECT=M", "M:TYPE=MULTIARRAY", "M:DIMENSIONS=2"});
    e.run("AR^ADD(1,2)");
    objects::XArchive ar;
    e.arr("AR")->serialize(ar);
    CHECK(ar.data == std::string("\x01", 1));
    auto* m = dynamic_cast<objects::MultiArray*>(e.scene.getObject("M"));
    REQUIRE(m);
    m->serialize(ar);
    CHECK(ar.data.size() == 1);
    objects::XArchive in;
    in.storing = false;
    in.data = std::string("\0", 1);
    e.arr("AR")->serialize(in);
    CHECK(!e.arr("AR")->sendOnChange);
    CHECK(e.arr("AR")->items.size() == 2);
    e.arr("AR")->serialize(in);  // past the end: the byte stays
    CHECK(!e.arr("AR")->sendOnChange);
}

TEST_CASE("ARRAY FINDALL / COPYTO to another type (0x1003bf40 / 0x1003daa0): the target's vt 0xa4") {
    auto lines = counted("INTEGER", "5");
    for (const char* l : {"OBJECT=AR", "AR:TYPE=ARRAY", "OBJECT=G", "G:TYPE=GROUP", "OBJECT=ST", "ST:TYPE=STRUCT",
                          "ST:FIELDS=A<INTEGER>,S<STRING>"})
        lines.push_back(l);
    Env e(lines);
    e.run("AR^ADD(1,2,1)");
    // an INTEGER's vt 0xa4 is clear(): once, then the stack is 4 bytes off and the dll crashes
    CHECK(e.run("AR^FINDALL(\"V\",1)").i == 2);
    CHECK(e.get("V").i == 0);
    CHECK(e.get("N").i == 1);
    CHECK(e.get("B").i == 1);
    CHECK(strictOutcome([&] { e.run("AR^FINDALL(\"V\",1)"); }) == 'a');
    CHECK(strictOutcome([&] { e.run("AR^FINDALL(\"V\",7)"); }) == 'r');  // nothing found, no call
    // COPYTO makes every call (its loop is in registers), the crash is on the way out
    e.run("V^SET(9)");
    int n = e.get("N").i, b = e.get("B").i;
    e.run("AR^COPYTO(\"V\")");
    CHECK(e.get("V").i == 0);
    CHECK(e.get("N").i == n + 1);
    CHECK(e.get("B").i == b + 3);
    CHECK(strictOutcome([&] { e.run("AR^COPYTO(\"V\")"); }) == 'a');
    // a STRUCT clears every field
    e.run("ST^SET(4,\"x\")");
    e.run("AR^COPYTO(\"ST\")");
    CHECK(e.run("ST^GETFIELD(0)").i == 0);
    CHECK(e.run("ST^GETFIELD(1)").s == "");
    // GROUP's vt 0xa4 is next(int) with the pointer as its step: not followed, strict stops
    e.run("AR^COPYTO(\"G\")");
    CHECK(e.run("G^GETMARKERPOS()").i == -1);
    CHECK(strictOutcome([&] { e.run("AR^COPYTO(\"G\")"); }) == 'a');
    CHECK(strictOutcome([&] { e.run("AR^FINDALL(\"G\",2)"); }) == 'a');
}

TEST_CASE("CNVLOADER RELEASE: the group itself is deleted without done (CMC_CNVLoader::release 0x1004eb10)") {
    saves("bloomoo_test_data_cnvrel");
    platform::vfs().put("t/y.cnv", "OBJECT=YV\nYV:TYPE=INTEGER\nYV:ONDONE={L^SET([L+\"v\"]);}\n");
    Env e({"OBJECT=L", "L:TYPE=STRING", "OBJECT=BG", "BG:TYPE=BEHAVIOUR", "BG:CODE={L^SET([L+\"g\"]);}"});
    e.scene.adopt(std::make_unique<objects::CnvLoader>(&e.scene, nullptr));
    e.run("CNVLOADER^LOAD(\"$t\\y.cnv\")");
    auto* g = dynamic_cast<objects::Group*>(e.scene.getObject("$t\\y.cnv"));
    REQUIRE(g);
    g->addHandler("ONDONE", dynamic_cast<objects::Behaviour*>(e.scene.getObject("BG")));
    REQUIRE(g->signalFlag("ONDONE"));
    e.run("CNVLOADER^RELEASE(\"$t\\y.cnv\")");
    // the group's done never runs
    CHECK(e.get("L").s.find('g') == std::string::npos);
    CHECK(!e.scene.getObject("$t\\y.cnv"));
}

// ---- CLASS teardown (Difference 2) ----------------------------------------------------

namespace {
// a scene S under an outer container O that keeps the log and the handlers (BV, BW), so they
// survive the scene's unload
struct OuterEnv {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container outer{nullptr, "O", objects::TScene};
    Container* scene = nullptr;
    script::Ctx ctx;
    explicit OuterEnv(const std::vector<std::string>& sceneLines) {
        outer.setEngine(&eng);
        eng.initObjects(eng.createObjects(
            &outer, std::make_shared<script::CnvFile>(script::parseCnvLines(
                        {"OBJECT=L", "L:TYPE=STRING", "OBJECT=BV", "BV:TYPE=BEHAVIOUR", "BV:CODE={L^SET([L+\"i\"]);}",
                         "OBJECT=BW", "BW:TYPE=BEHAVIOUR", "BW:CODE={L^SET([L+\"s\"]);}"}))));
        scene = static_cast<Container*>(outer.adopt(std::make_unique<Container>(&outer, "S", objects::TScene)));
        ctx.cont = scene;
        eng.initObjects(eng.createObjects(scene, std::make_shared<script::CnvFile>(script::parseCnvLines(sceneLines))));
    }
    script::Value run(const std::string& s) { return script::runText(s, ctx); }
    std::string log() { return outer.getObject("L")->value().s; }
};

void tdClass() {
    platform::vfs().put("common/classes/td.class",
                          "OBJECT=V\nV:TYPE=INTEGER\nV:ONDONE=BV\n");
}
}

TEST_CASE("CLASS done N 0x1004dfd0 / W 0x1004e450: an instance's contents are done in the unload's first pass") {
    saves("bloomoo_test_data_cls_done");
    tdClass();
    OuterEnv e({"OBJECT=W", "W:TYPE=INTEGER", "W:ONDONE=BW", "OBJECT=CL", "CL:TYPE=CLASS", "CL:DEF=td.class", "CL:BASE="});
    e.run("CL^NEW(\"I\")");
    REQUIRE(e.scene->getObject("I"));
    e.scene->unloadObjects();
    // the instance's V (first pass, through CMC_Class::done's unload) before the scene's W
    CHECK(e.log() == "is");
}

TEST_CASE("CLASS done: the DESTRUCTOR lookup goes through the parents, for the CLASS element too") {
    saves("bloomoo_test_data_cls_dtor");
    tdClass();
    OuterEnv e({"OBJECT=DESTRUCTOR", "DESTRUCTOR:TYPE=BEHAVIOUR", "DESTRUCTOR:CODE={L^SET([L+\"d\"]);}",
                "OBJECT=CL", "CL:TYPE=CLASS", "CL:DEF=td.class", "CL:BASE="});
    e.run("CL^NEW(\"I\")");
    e.scene->unloadObjects();
    // CL (its table empty, the scene's DESTRUCTOR found), then I: DESTRUCTOR, then its V
    CHECK(e.log() == "ddi");
}

TEST_CASE("CLASS DELETE N 0x1004e230 / W 0x1004e6b0: no done, the contents stay; a parent still listing it is a crash") {
    saves("bloomoo_test_data_cls_del");
    tdClass();
    OuterEnv e({"OBJECT=CL", "CL:TYPE=CLASS", "CL:DEF=td.class", "CL:BASE="});
    e.run("CL^NEW(\"I\")");
    auto* inst = dynamic_cast<Container*>(e.scene->getObject("I"));
    REQUIRE(inst);
    REQUIRE(inst->getObject("V"));
    e.run("CL^DELETE(\"I\")");
    CHECK(!e.scene->getObject("I"));
    // ~CMC_Class: no done, the contents are neither done nor deleted
    CHECK(e.log() == "");
    e.scene->unloadObjects();
    CHECK(e.log() == "");
    // an instance made in the scene and deleted from a child container (found through the
    // parent): the scene keeps listing the freed instance
    OuterEnv f({"OBJECT=CL", "CL:TYPE=CLASS", "CL:DEF=td.class", "CL:BASE="});
    f.run("CL^NEW(\"J\")");
    Container child(f.scene, "C", objects::TScene);
    child.setEngine(&f.eng);
    script::Ctx cc;
    cc.cont = &child;
    CHECK(strictOutcome([&] { script::runText("CL^DELETE(\"J\")", cc); }) == 'a');
    script::runText("CL^DELETE(\"J\")", cc);
    // guarded: still listed and alive in the scene
    CHECK(f.scene->getObject("J"));
}

// ---- DATABASE / STRUCT differences 3 to 9 ---------------------------------------------

TEST_CASE("DATABASE INSERTAT N 0x10051540 / W 0x100519c0: the structure is looked up by the argument variable's name on both dlls") {
    for (const char* g : {"rikn", "rikwa"}) {
        REQUIRE(engine::setGame(g));
        Env e({"OBJECT=ST", "ST:TYPE=STRUCT", "ST:FIELDS=OBJ<STRING>,N<INTEGER>", "OBJECT=DB", "DB:TYPE=DATABASE",
               "DB:MODEL=ST", "OBJECT=NM", "NM:TYPE=STRING", "NM:VALUE=ST"});
        e.run("DB^INSERTAT(0,\"ST\")");
        CHECK(e.run("DB^GETROWSNO()").i == 0);
        // NM's name finds NM, a STRING: no structure (the value ST is not used)
        e.run("DB^INSERTAT(0,NM)");
        CHECK(e.run("DB^GETROWSNO()").i == 0);
        CHECK(strictOutcome([&] { e.run("DB^INSERTAT(0,NM)"); }) == 'a');
    }
    engine::setGame("rikn");
}

TEST_CASE("STRUCT element ctor N 0x10091350 / W 0x100917e0: STRUCT_FIELD variables, no trim, Left(-1) and Mid to -1 stop") {
    Env e({"OBJECT=ST", "ST:TYPE=STRUCT", "ST:FIELDS=A<STRING>, B<INTEGER>,C<BOOL >,D<DOUBLE>x"});
    auto* st = dynamic_cast<objects::Structure*>(e.scene.getObject("ST"));
    REQUIRE(st);
    // "C<BOOL >": type "BOOL " is no type, nothing declared
    REQUIRE(st->fields.size() == 3);
    CHECK(st->fields[0].name == "ST_A");
    CHECK(st->fields[0].var->name() == "ST_A");
    CHECK(st->fields[1].name == "ST_ B");  // the space stays
    CHECK(st->fields[2].name == "ST_D");   // Mid(2, 8): the text after '>' is not read
    CHECK(st->getField("B") == nullptr);
    CHECK(st->getField(" B") == st->fields[1].var.get());
    // ST|F reads through getField: the last '_' part, case kept
    e.run("ST^SET(\"x\",4,1.5)");
    CHECK(e.run("[ST|A]").s == "x");
    CHECK(e.run("ST^GETFIELD(\"D\")").d == 1.5);
    // a piece without '<' is Left(-1), one without '>' a Mid to -1: strict stops, guarded the
    // name loses the piece and the type is empty (nothing declared)
    CHECK(strictOutcome([&] { Env f({"OBJECT=S2", "S2:TYPE=STRUCT", "S2:FIELDS=STRING"}); }) == 'a');
    CHECK(strictOutcome([&] { Env f({"OBJECT=S2", "S2:TYPE=STRUCT", "S2:FIELDS=A<STRING"}); }) == 'a');
    Env g({"OBJECT=S2", "S2:TYPE=STRUCT", "S2:FIELDS=STRING,A<STRING"});
    CHECK(dynamic_cast<objects::Structure*>(g.scene.getObject("S2"))->fields.empty());
}

TEST_CASE("DATABASE REMOVEALL N 0x10050b70: the cursor keeps the freed rows' fields until the next map") {
    saves("bloomoo_test_data_db_rmall");
    platform::vfs().put("t/r.txt", "a|1\nb|2\n");
    Env e(dbLines());
    e.run("DB^LOAD(\"$t\\r.txt\")");
    e.run("DB^REMOVEALL()");
    CHECK(e.run("DB^GETROWSNO()").i == 0);
    CHECK(e.run("DB^GETCURSORPOS()").i == 0);  // +0x5c stays
    // reading the cursor reads freed memory in the dll: strict stops, guarded the old row is kept
    CHECK(strictOutcome([&] { e.run("ST^SET(\"DB_CURSOR\")"); }) == 'a');
    CHECK(strictOutcome([&] { e.run("DB_CURSOR^GETFIELD(0)"); }) == 'a');
    CHECK(strictOutcome([&] { e.run("[DB_CURSOR|OBJ]"); }) == 'a');
    e.run("ST^SET(\"DB_CURSOR\")");
    CHECK(e.run("ST^GETFIELD(\"OBJ\")").s == "a");
    // a LOAD with rows maps row 0 again
    e.run("DB^LOAD(\"$t\\r.txt\")");
    CHECK(strictOutcome([&] { e.run("ST^SET(\"DB_CURSOR\")"); }) == 'r');
}

TEST_CASE("DATABASE LOAD N 0x10051070: fgets of 0x2800, text mode's 0x1A, a NUL ends the line, a null model") {
    saves("bloomoo_test_data_db_load7");
    // a 10239 byte read without its newline: the rest is the next row
    std::string longLine(10239, 'x');
    platform::vfs().put("t/l.txt", longLine + "|1\nb|2\n");
    {
        Env e(dbLines());
        e.run("DB^LOAD(\"$t\\l.txt\")");
        CHECK(e.run("DB^GETROWSNO()").i == 3);
        e.run("DB^SELECT(1)");
        e.run("ST^SET(\"DB_CURSOR\")");
        CHECK(e.run("ST^GETFIELD(\"OBJ\")").s == "1");
    }
    // 0x1A ends the file; a NUL ends the CXString (a line that starts with one is no row)
    platform::vfs().put("t/z.txt", std::string("a\0q|7\n\0b|2\nc|3\n\x1a" "d|4\n", 20));
    {
        Env e(dbLines());
        e.run("DB^LOAD(\"$t\\z.txt\")");
        CHECK(e.run("DB^GETROWSNO()").i == 2);
        e.run("ST^SET(\"DB_CURSOR\")");
        CHECK(e.run("ST^GETFIELD(\"OBJ\")").s == "a");
        CHECK(e.run("ST^GETFIELD(\"N\")").i == 0);
        e.run("DB^NEXT()");
        e.run("ST^SET(\"DB_CURSOR\")");
        CHECK(e.run("ST^GETFIELD(\"OBJ\")").s == "c");
    }
    // a MODEL that names nothing: the clone is a call through null
    platform::vfs().put("t/r.txt", "a|1\n");
    Env e({"OBJECT=DB", "DB:TYPE=DATABASE", "DB:MODEL=NONE"});
    CHECK(strictOutcome([&] { e.run("DB^LOAD(\"$t\\r.txt\")"); }) == 'a');
    platform::vfs().put("t/e.txt", "");
    CHECK(strictOutcome([&] { e.run("DB^LOAD(\"$t\\e.txt\")"); }) == 'r');
}

TEST_CASE("ARRAY SAVE of a padded STRING (CMC_String::store N 0x1008ffa0 / W 0x10090430): +4 bytes of a strcpy copy") {
    saves("bloomoo_test_data_arr_pad");
    Env e({"OBJECT=AR", "AR:TYPE=ARRAY", "OBJECT=S", "S:TYPE=STRING", "S:VALUE=ab"});
    e.run("AR^ADD(S^GET(0,3))");
    REQUIRE(e.arr("AR"));
    e.run("AR^SAVE(\"$t\\p.arr\")");
    auto d = platform::vfs().read("t/p.arr");
    REQUIRE(d);
    // count, then type 2, +4 = 3, "ab" and the copy's NUL
    CHECK(d->size() >= 15);
    CHECK(le32(*d, 4) == 2);
    CHECK(le32(*d, 8) == 3);
    CHECK(d->substr(12, 3) == std::string("ab\0", 3));
    // one more byte of padding is the copy's block past its NUL
    e.run("AR^REMOVEALL()");
    e.run("AR^ADD(S^GET(0,4))");
    CHECK(strictOutcome([&] { e.run("AR^SAVE(\"$t\\q.arr\")"); }) == 'a');
    e.run("AR^SAVE(\"$t\\q.arr\")");
    auto q = platform::vfs().read("t/q.arr");
    REQUIRE(q);
    CHECK(le32(*q, 8) == 4);
    CHECK(q->substr(12, 4) == std::string("ab\0\0", 4));
    // read back: the text up to the NUL
    e.run("AR^LOAD(\"$t\\q.arr\")");
    CHECK(e.run("AR^GET(0)").s == "ab");
}

TEST_CASE("STRUCT clear / equals / setDefault / resetINI / store / restore (N 0x10090b40 .. 0x10090d20)") {
    saves("bloomoo_test_data_st_misc");
    Env e({"OBJECT=ST", "ST:TYPE=STRUCT", "ST:FIELDS=S<STRING>,I<INTEGER>", "OBJECT=S2", "S2:TYPE=STRUCT",
           "S2:FIELDS=S<STRING>,I<INTEGER>", "OBJECT=S1", "S1:TYPE=STRUCT", "S1:FIELDS=S<STRING>", "OBJECT=V",
           "V:TYPE=INTEGER"});
    auto* st = dynamic_cast<objects::Structure*>(e.scene.getObject("ST"));
    auto* s2 = dynamic_cast<objects::Structure*>(e.scene.getObject("S2"));
    auto* s1 = dynamic_cast<objects::Structure*>(e.scene.getObject("S1"));
    REQUIRE((st && s2 && s1));
    e.run("ST^SET(\"Ab\",3)");
    e.run("S2^SET(\"aB\",3)");
    // equals: field by field (a STRING ignores case), another type is false
    CHECK(st->equals(*s2));
    CHECK(!st->equals(*e.scene.getObject("V")));
    e.run("S2^SET(\"aB\",4)");
    CHECK(!st->equals(*s2));
    // the other's count is not checked: past it is foreign memory
    CHECK(s1->equals(*st) == false);
    e.run("S1^SET(\"ab\",0)");
    CHECK(s1->equals(*st));
    CHECK(strictOutcome([&] { (void)st->equals(*s1); }) == 'a');
    // store: type id and value per field; restore reads values only, one id off
    std::string d;
    st->store(d);
    CHECK(d.size() == 4 + 4 + 2 + 4 + 4);
    CHECK(le32(d, 0) == 2);
    CHECK(le32(d, 4) == 2);
    CHECK(d.substr(8, 2) == "Ab");
    CHECK(le32(d, 10) == 1);
    CHECK(le32(d, 14) == 3);
    size_t off = 0;
    s2->restore(d, off);
    // S reads a length 2 and two bytes of the length word, I the "Ab" and the next bytes
    CHECK(s2->fields[0].var->value().s == std::string("\x02", 1));
    CHECK(off == 10);
    // clear: each field's clear
    st->clearFields();
    CHECK(e.run("ST^GETFIELD(0)").s == "");
    CHECK(e.run("ST^GETFIELD(1)").i == 0);
    // setDefault: each field takes the variable's value as its default (converted)
    st->setDefaultFields(script::Value::ofInt(7));
    CHECK(st->fields[1].var->def_.i == 7);
    CHECK(st->fields[0].var->def_.s == "7");
    // resetINI: only a TOINI variable goes back to its default; the field variables are not
    e.run("ST^SET(\"x\",1)");
    st->resetIniFields();
    CHECK(e.run("ST^GETFIELD(1)").i == 1);
}

TEST_CASE("variables' getBufferLen / netstore / netrestore / factory netrestore / onNetChange (N 0x100687e0 .. 0x1009f080)") {
    using objects::Variable;
    Variable i(nullptr, "I", VType::Int), b(nullptr, "B", VType::Bool), d(nullptr, "D", VType::Dbl),
        s(nullptr, "S", VType::Str);
    i.setRaw(script::Value::ofInt(-2));
    script::Value bv;
    bv.type = VType::Bool;
    bv.b = 2;  // a byte other than 1 is false on the wire
    b.setRaw(bv);
    d.setRaw(script::Value::ofDbl(1.5));
    s.setRaw(script::Value::ofStr("hey"));
    CHECK(i.bufferLen() == 8);
    CHECK(b.bufferLen() == 5);
    CHECK(d.bufferLen() == 0xc);
    CHECK(s.bufferLen() == 8);
    CHECK(i.netstore() == std::string("\x01\0\0\0\xfe\xff\xff\xff", 8));
    CHECK(b.netstore() == std::string("\x03\0\0\0\0", 5));
    CHECK(s.netstore() == std::string("\x02\0\0\0hey\0", 8));
    CHECK(d.netstore().size() == 0xc);
    // netrestore into another of the same type, no signal
    Variable i2(nullptr, "I2", VType::Int), s2(nullptr, "S2", VType::Str), d2(nullptr, "D2", VType::Dbl);
    i2.netrestore(i.netstore(), 0);
    s2.netrestore(s.netstore(), 0);
    d2.netrestore(d.netstore(), 0);
    CHECK(i2.value().i == -2);
    CHECK(s2.value().s == "hey");
    CHECK(d2.value().d == 1.5);
    // the factory by the type id; another id calls through null
    script::Value out;
    CHECK(objects::netrestoreValue(s.netstore(), 0, out));
    CHECK(out.s == "hey");
    CHECK(objects::netrestoreValue(std::string("\x03\0\0\0\x01", 5), 0, out));
    CHECK(out.b == 1);
    CHECK(!objects::netrestoreValue(std::string("\x07\0\0\0", 4), 0, out));
    CHECK(strictOutcome([&] { script::Value o; (void)objects::netrestoreValue(std::string("\x07\0\0\0", 4), 0, o); }) == 'a');
    // onNetChange: ONNETCHANGE, then set (its change signals), +0x4d put back
    Env e({"OBJECT=L", "L:TYPE=STRING", "OBJECT=V", "V:TYPE=INTEGER", "V:ONNETCHANGE={L^SET([L+\"n\"]);}",
           "V:ONCHANGED={L^SET([L+\"c\"]);}"});
    auto* v = dynamic_cast<Variable*>(e.scene.getObject("V"));
    REQUIRE(v);
    v->netNotify = true;
    v->onNetChange(script::Value::ofInt(5));
    CHECK(e.get("V").i == 5);
    CHECK(e.get("L").s == "nc");
    CHECK(v->netNotify);
}

TEST_CASE("variables' serialize (N 0x1009a7a0, 0x10068870, 0x10046200, 0x10053440, 0x10090060)") {
    using objects::Variable;
    Variable i(nullptr, "I", VType::Int), b(nullptr, "B", VType::Bool), d(nullptr, "D", VType::Dbl),
        s(nullptr, "S", VType::Str);
    i.toIni = true;
    i.netNotify = true;
    i.setRaw(script::Value::ofInt(9));
    i.setDefault(script::Value::ofInt(4));
    d.setRaw(script::Value::ofDbl(1.23456));
    d.setDefault(script::Value::ofDbl(-2.5));
    s.setRaw(script::Value::ofStr("ab"));
    s.setDefault(script::Value::ofStr("c"));
    script::Value bv;
    bv.type = VType::Bool;
    bv.b = 1;
    b.setRaw(bv);
    objects::XArchive ar;
    i.serialize(ar);
    CHECK(ar.data == std::string("\x01\x01\x09\0\0\0\x04\0\0\0", 10));
    b.serialize(ar);
    d.serialize(ar);
    s.serialize(ar);
    // read back in the same order
    ar.storing = false;
    Variable i2(nullptr, "I", VType::Int), b2(nullptr, "B", VType::Bool), d2(nullptr, "D", VType::Dbl),
        s2(nullptr, "S", VType::Str);
    i2.serialize(ar);
    CHECK(i2.toIni);
    CHECK(i2.netNotify);
    CHECK(i2.value().i == 9);
    CHECK(i2.def_.i == 4);
    // CMC_Bool wrote two bytes and reads two ints: it runs 6 bytes into what follows
    const size_t before = ar.pos;
    b2.serialize(ar);
    CHECK(ar.pos == before + 2 + 8);
    CHECK(b2.value().b == 1);
}

TEST_CASE("DATABASE SAVE of a padded field: CXString += puts the next text at +4 (N 0x100fc8e0) or at the NUL (W 0x100fd130)") {
    saves("bloomoo_test_data_db_pad");
    platform::vfs().put("t/p.txt", "x|y\n");
    auto lines = std::vector<std::string>{"OBJECT=ST", "ST:TYPE=STRUCT", "ST:FIELDS=A<STRING>,B<STRING>", "OBJECT=DB",
                                          "DB:TYPE=DATABASE", "DB:MODEL=ST", "OBJECT=S", "S:TYPE=STRING", "S:VALUE=ab"};
    {
        // RiKN: "ab" stored 4 long, then '|' at +4: the byte at 3 is the CXString("") block's own
        Env e(lines);
        e.run("DB^LOAD(\"$t\\p.txt\")");
        e.run("DB_CURSOR|A^SET(S^GET(0,4))");
        e.run("DB^SAVE(\"$t\\o.txt\")");
        CHECK(*platform::vfs().read("t/o.txt") == std::string("ab\0\0|y\r\n", 8));
        CHECK(strictOutcome([&] { e.run("DB^SAVE(\"$t\\o2.txt\")"); }) == 'a');
    }
    REQUIRE(engine::setGame("rikwa"));
    {
        // RiKWA: strcat puts "y" at the NUL after "ab"; '|' stays at 4 and +4 grows to 6
        Env e(lines);
        e.run("DB^LOAD(\"$t\\p.txt\")");
        e.run("DB_CURSOR|A^SET(S^GET(0,4))");
        e.run("DB^SAVE(\"$t\\o.txt\")");
        CHECK(*platform::vfs().read("t/o.txt") == std::string("aby\0|\0\r\n", 8));
        CHECK(strictOutcome([&] { e.run("DB^SAVE(\"$t\\o2.txt\")"); }) == 'r');
    }
    engine::setGame("rikn");
    // no padding: the plain join on both
    Env e(lines);
    e.run("DB^LOAD(\"$t\\p.txt\")");
    e.run("DB^SAVE(\"$t\\o.txt\")");
    CHECK(*platform::vfs().read("t/o.txt") == "x|y\r\n");
}
