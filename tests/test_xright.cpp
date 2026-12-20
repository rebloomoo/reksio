// xright: reads past a CXString's NUL. every runner works on a CMC_String::getValue copy (N 0x1008fb60, W 0x1008fff0,
// WC 0x10080c50, RC 0x1007b360: malloc of the source's +8, strcpy of the text), so past the NUL the block holds the
// heap's bytes, taken as 0. inside the block the dll goes on; before the buffer or from +8 on it is a strict stop
#include <doctest.h>

#include "engine/game.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/net_ric_riu.h"
#include "objects/variable.h"
#include "script/interp.h"
#include "script/xstring.h"

#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <functional>
#include <string>

using namespace bloomoo;
using namespace bloomoo::script;
using objects::Container;
using objects::Variable;

namespace {
struct Env {
    Container c{nullptr, "S", objects::TScene};
    Ctx ctx;
    Env() { ctx.cont = &c; }
    Variable* var(const std::string& n, Value v) {
        auto p = std::make_unique<Variable>(&c, n, v.type);
        p->setRaw(v);
        return static_cast<Variable*>(c.adopt(std::move(p)));
    }
    Value run(const std::string& s) { return runText(s, ctx); }
};

bool stops(const std::function<void()>& fn) {
    pid_t pid = fork();
    if (pid == 0) {
        std::freopen("/dev/null", "w", stderr);
        std::freopen("/dev/null", "w", stdout);
        objects::strictMode() = true;
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFSIGNALED(st);
}

const char* const kGames[] = {"rikn", "rikwa", "riwc", "ric"};

struct Back {
    std::string key = engine::game().key;
    ~Back() { engine::setGame(key); }
};
}

TEST_CASE("xright: CXString::Right past the NUL inside the block reads 0, from the block's end it stops") {
    const XStr s{"NULL", 4, 0x20};
    CHECK(xRight(s, 4).text == "");
    CHECK(xRight(s, 7).text == "");
    CHECK(xRight(s, 7).len == 0);
    CHECK(xRight(s, 7).cap == 0x20);
    CHECK(xRight(s, 0x1f).text == "");
    CHECK(xRight(s, 2).text == "LL");
    CHECK_FALSE(stops([&] { xRight(s, 7); }));
    CHECK_FALSE(stops([&] { xRight(s, 0x1f); }));
    CHECK(stops([&] { xRight(s, 0x20); }));
    CHECK(stops([&] { xRight(s, -1); }));
    // a long string's block: +8 is strlen + 0x20
    const XStr l = xOf(std::string(40, 'A'));
    CHECK(l.cap == 40 + 0x20);
    CHECK_FALSE(stops([&] { xRight(l, 50); }));
    CHECK(stops([&] { xRight(l, 72); }));
}

TEST_CASE("xright: CXString::Mid from past the NUL pads to the count inside the block") {
    const XStr s = xOf(std::string("ABC"));
    const XStr m = xMid(s, 9, 12);
    CHECK(m.text == "");
    CHECK(m.len == 3);
    CHECK_FALSE(stops([&] { xMid(s, 9, 12); }));
    CHECK(stops([&] { xMid(s, 0x20, 0x21); }));
    CHECK(stops([&] { xMid(s, -1, 2); }));
    // dest[n] = 0 past a block of 0x20
    CHECK(stops([&] { xMid(s, 9, 9 + 0x20); }));
}

TEST_CASE("xright: HILLS BEHENTERREKS VARSTEMP5^SUB(0,7) on NULL, every game") {
    Back back;
    for (const char* g : kGames) {
        const std::string game = g;
        CAPTURE(game);
        REQUIRE(engine::setGame(g));
        Env e;
        auto* v = e.var("VARSTEMP5", Value::ofStr("ANNHILL5"));
        auto* it = e.var("VARIITER", Value::ofInt(9));
        // a hill: Right(7) is the digit
        e.run("VARSTEMP5^SUB(0,7)");
        CHECK(v->value().s == "5");
        // the empty canvas: GETGRAPHICSAT gives NULL. the copy holds only "NULL": Right(7) is 0 bytes, not the
        // block's old "ANNHILL5"
        e.run("VARSTEMP5^SET(\"NULL\")");
        CHECK(v->value().xcap == 0x20);
        CHECK_FALSE(stops([&] { e.run("VARSTEMP5^SUB(0,7)"); }));
        e.run("VARSTEMP5^SUB(0,7)");
        CHECK(v->value().s == "");
        CHECK(e.run("VARSTEMP5^LENGTH()").i == 0);
        e.run("VARIITER^SET(VARSTEMP5)");
        CHECK(it->value().i == 0);
        // Right(i + n) from +8 on leaves the block
        e.run("VARSTEMP5^SET(\"NULL\")");
        CHECK(stops([&] { e.run("VARSTEMP5^SUB(0,32)"); }));
        CHECK(stops([&] { e.run("VARSTEMP5^SUB(-1,1)"); }));
    }
}

TEST_CASE("xright: GET, FIND, ISUPPERLETTER, CUT, INSERTAT, REPLACE, NOT past the NUL, every game") {
    Back back;
    for (const char* g : kGames) {
        const std::string game = g;
        CAPTURE(game);
        REQUIRE(engine::setGame(g));
        Env e;
        auto* s = e.var("S", Value::ofStr("ABC"));
        // GET(i): operator=(char) of a 0 byte, one long
        const Value b = e.run("S^GET(9)");
        CHECK(b.s == std::string(1, '\0'));
        CHECK_FALSE(stops([&] { e.run("S^GET(9)"); }));
        CHECK_FALSE(stops([&] { e.run("S^GET(31)"); }));
        CHECK(stops([&] { e.run("S^GET(32)"); }));
        CHECK(stops([&] { e.run("S^GET(-1)"); }));
        // GET(i, n): Mid
        const Value m = e.run("S^GET(9,2)");
        CHECK(m.s == "");
        CHECK(m.padLen == 2);
        CHECK_FALSE(stops([&] { e.run("S^GET(9,2)"); }));
        // FIND: strstr on 0 bytes
        CHECK(e.run("S^FIND(\"A\",9)").i == -1);
        CHECK_FALSE(stops([&] { e.run("S^FIND(\"A\",9)"); }));
        CHECK(stops([&] { e.run("S^FIND(\"A\",32)"); }));
        // ISUPPERLETTER: a 0 byte is no capital
        CHECK(e.run("S^ISUPPERLETTER(9)").b == 0);
        CHECK_FALSE(stops([&] { e.run("S^ISUPPERLETTER(9)"); }));
        CHECK(stops([&] { e.run("S^ISUPPERLETTER(32)"); }));
        // CUT(1, 99): the end held at +4, inside the text
        CHECK_FALSE(stops([&] { e.run("S^CUT(1,99)"); }));
        // INSERTAT past the NUL: Right(9) is 0 bytes, Left(9) pads
        s->set(Value::ofStr("ABC"));
        CHECK_FALSE(stops([&] { e.run("S^INSERTAT(9,\"X\")"); }));
        CHECK(stops([&] { e.run("S^INSERTAT(32,\"X\")"); }));
        // a padded string: Right(2) of SUB(5,-3) goes behind the NUL, +4 is 6
        s->set(Value::ofStr("ABC"));
        e.run("S^SUB(5,-3)");
        CHECK(e.run("S^LENGTH()").i == 6);
        CHECK_FALSE(stops([&] { e.run("S^REPLACE(\"A\",\"Z\")"); }));
        CHECK(stops([&] { e.run("S^REPLACE(\"\",\"Z\")"); }));
        // NOT from +4 - 1 down: the first byte is a 0, the text sits behind it, +4 is kept
        CHECK_FALSE(stops([&] { e.run("S^NOT()"); }));
        const Value r = e.run("S^NOT()");
        CHECK(r.s == "");
        CHECK(r.padLen == 6);
        CHECK(s->value().s == "");
        CHECK(e.run("S^LENGTH()").i == 6);
        // unpadded NOT is the reversal
        s->set(Value::ofStr("ABC"));
        CHECK(e.run("S^NOT()").s == "CBA");
    }
}

TEST_CASE("xright: ric CNetworkClient::getHostName Right(8) of a short url reads 0 inside the block") {
    namespace nr = objects::netric;
    CHECK(nr::NetworkClient::getHostName("") == "");
    CHECK(nr::NetworkClient::getHostName("abc") == "");
    CHECK_FALSE(stops([] { nr::NetworkClient::getHostName("abc"); }));
    CHECK_FALSE(stops([] { nr::NetworkClient::getHostName(nullptr); }));
    CHECK(nr::NetworkClient::getHostName("hostname=srv") == "srv");
}
