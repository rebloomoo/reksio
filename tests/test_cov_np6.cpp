// the not ported sweep, part 6: VECTOR, PATH, FIFO / LIFO and the other classes no element of either
// game makes, each checked against its decompile and listing
#include <doctest.h>

#include <sys/wait.h>
#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <functional>

#include "engine/engine.h"
#include "gfx/databuffer.h"
#include "gfx/psd.h"
#include "objects/archive.h"
#include "objects/container.h"
#include "objects/filter.h"
#include "objects/image.h"
#include "objects/movie.h"
#include "objects/path.h"
#include "objects/queue.h"
#include "objects/variable.h"
#include "objects/vector.h"
#include "script/cnv.h"
#include "script/interp.h"

using namespace bloomoo;
using objects::Container;

namespace {

// runs fn in a child with strict mode on; true when it aborted (strictCrash)
bool strictStops(const std::function<void()>& fn) {
    std::fflush(nullptr);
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
    template <class T>
    T* get(const std::string& n) {
        return dynamic_cast<T*>(scene.getObject(n));
    }
};

std::vector<std::string> vecs() {
    return {"OBJECT=V", "V:TYPE=VECTOR", "V:SIZE=3", "V:VALUE=1,2,3", "OBJECT=W", "W:TYPE=VECTOR", "W:SIZE=3",
            "W:VALUE=4, 5, 6", "OBJECT=E", "E:TYPE=VECTOR", "E:SIZE=2", "OBJECT=I", "I:TYPE=INTEGER", "OBJECT=D",
            "D:TYPE=DOUBLE"};
}

}

TEST_CASE("VECTOR: the ctor (N 0x1009f440) reads SIZE doubles of VALUE, 0 without one") {
    Env e(vecs());
    auto* v = e.get<objects::Vector>("V");
    REQUIRE(v);
    CHECK(v->v == std::vector<double>{1, 2, 3});
    CHECK(e.get<objects::Vector>("W")->v == std::vector<double>{4, 5, 6});
    CHECK(e.get<objects::Vector>("E")->v == std::vector<double>{0, 0});
    // fewer items than SIZE: the list is read past its count
    CHECK(strictStops([] { Env x({"OBJECT=V", "V:TYPE=VECTOR", "V:SIZE=3", "V:VALUE=1"}); }));
    CHECK(strictStops([] { Env x({"OBJECT=V", "V:TYPE=VECTOR", "V:SIZE=-1"}); }));
}

TEST_CASE("VECTOR runner (N 0x100a0220): ADD, SUB, NEG, MUL, SMUL, LEN, NORMALIZE, GET, GETSIZE, SET, ASSIGN") {
    Env e(vecs());
    auto* v = e.get<objects::Vector>("V");
    e.run("V^ADD(W)");
    CHECK(v->v == std::vector<double>{5, 7, 9});
    e.run("V^SUB(W,W)");
    CHECK(v->v == std::vector<double>{-3, -3, -3});
    e.run("V^NEG()");
    e.run("V^MUL(2)");
    CHECK(v->v == std::vector<double>{6, 6, 6});
    // add / sub with another count do nothing
    e.run("V^ADD(E)");
    CHECK(v->v == std::vector<double>{6, 6, 6});
    CHECK(e.run("V^SMUL(W)").d == 6.0 * 15);
    CHECK(e.run("V^SMUL(E)").d == 0.0);
    CHECK(e.run("W^LEN()").d == std::sqrt(77.0));
    e.run("V^ASSIGN(3,0,4)");
    e.run("V^NORMALIZE()");
    CHECK(v->v == std::vector<double>{0.6, 0.0, 0.8});
    CHECK(e.run("W^GET(1)").d == 5.0);
    // GETSIZE writes the count into its INTEGER argument too
    CHECK(e.run("W^GETSIZE(I)").i == 3);
    CHECK(e.get<objects::Variable>("I")->value().i == 3);
    e.run("V^SET(2,7.5)");
    CHECK(v->v[2] == 7.5);
    e.run("V^SET(W)");
    CHECK(v->v == std::vector<double>{4, 5, 6});
    e.run("E^SET(W)");  // the first min of both counts
    CHECK(e.get<objects::Vector>("E")->v == std::vector<double>{4, 5});
    CHECK(strictStops([] { Env x(vecs()); x.run("V^GET(3)"); }));
    CHECK(strictStops([] { Env x(vecs()); x.run("V^ADD(\"X\")"); }));
    CHECK(strictStops([] { Env x(vecs()); x.run("V^ASSIGN(1,2,3,4)"); }));
    CHECK(strictStops([] { Env x(vecs()); x.run("V^GET()"); }));
}

TEST_CASE("VECTOR: REFLECT (N 0x1009fc00), EXPAND (N 0x1009fc50) right aligns, toString (N 0x1009f750)") {
    Env e(vecs());
    auto* v = e.get<objects::Vector>("V");
    auto* w = e.get<objects::Vector>("W");
    // out[i] = n[i] * 2 dot(this, n) - this[i]
    e.run("V^REFLECT(V,W)");
    CHECK(w->v == std::vector<double>{27, 54, 81});
    e.run("V^EXPAND(5)");
    CHECK(v->v == std::vector<double>{0, 0, 1, 2, 3});
    CHECK(strictStops([] { Env x(vecs()); x.run("V^EXPAND(2)"); }));
    // v[0] < 1.0 puts "0." before every element, also the ones not below 1
    CHECK(v->toString() == "0.0,0.0,0.1.00000,0.2.00000,0.3.00000");
    CHECK(w->toString() == "27.00000,54.00000,81.00000");
    auto* ev = e.get<objects::Vector>("E");
    ev->v.clear();
    CHECK(strictStops([&] { (void)ev->toString(); }));
}

TEST_CASE("VECTOR: serialize (N 0x1009fd00) in fixed point, clone (N 0x1009f6c0) keeps the doubles") {
    Env e(vecs());
    auto* v = e.get<objects::Vector>("V");
    v->v = {1.23456789, -2.5};
    objects::XArchive ar;
    v->archive(ar);
    objects::XArchive in;
    in.storing = false;
    in.data = ar.data;
    objects::Vector back(&e.scene, nullptr);
    back.archive(in);
    CHECK(back.v == std::vector<double>{12345 / 10000.0, -2.5});
    e.run("W^CLONE(1)");
    auto* c = e.get<objects::Vector>("W_1");
    REQUIRE(c);
    CHECK(c->v == std::vector<double>{4, 5, 6});
}

TEST_CASE("PATH (N 0x1007bd00): NODES looked up, ADD in the calling container, GETNODE, GETSIZE, DENSITY") {
    Env e({"OBJECT=A", "A:TYPE=VECTOR", "A:SIZE=2", "A:VALUE=3,4", "OBJECT=B", "B:TYPE=VECTOR", "B:SIZE=2",
           "B:VALUE=0,2", "OBJECT=P", "P:TYPE=PATH", "P:NODES=A,MISSING"});
    auto* p = e.get<objects::Path>("P");
    REQUIRE(p);
    REQUIRE(p->nodes.size() == 2);
    CHECK(p->nodes[1].p == nullptr);
    CHECK(e.run("P^GETSIZE()").i == 2);
    CHECK(e.run("P^GETNODE(0)").s == "A");
    // a null node's name is read through null
    CHECK(strictStops([] {
        Env x({"OBJECT=P", "P:TYPE=PATH", "P:NODES=MISSING"});
        x.run("P^GETNODE(0)");
    }));
    e.run("P^ADD(\"B\")");
    CHECK(e.run("P^GETNODE(2)").s == "B");
    CHECK(e.run("P^GETPROPERTY(\"DENSITY\")").d == 1.0);
    e.run("P^SETPROPERTY(\"DENSITY\",2.5)");
    CHECK(p->density == 2.5);
    CHECK(e.run("P^GETPROPERTY(\"OTHER\")").isNull());
    CHECK(strictStops([] { Env x({"OBJECT=P", "P:TYPE=PATH"}); }));
}

TEST_CASE("PATH: toString (N 0x1007bef0) brackets each node's vt 0x1c, serialize (N 0x1007c000) the names") {
    Env e({"OBJECT=A", "A:TYPE=VECTOR", "A:SIZE=2", "A:VALUE=3,4", "OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=5",
           "OBJECT=P", "P:TYPE=PATH", "P:NODES=A,I"});
    auto* p = e.get<objects::Path>("P");
    CHECK(p->toString() == "[3.00000,4.00000][5]");
    objects::XArchive ar;
    p->archive(ar);
    objects::XArchive in;
    in.storing = false;
    in.data = ar.data;
    objects::Path back(&e.scene, nullptr);
    back.archive(in);
    REQUIRE(back.nodes.size() == 2);
    CHECK(back.nodes[0].p == e.scene.getObject("A"));
    CHECK(back.nodes[1].p == e.scene.getObject("I"));
}

TEST_CASE("PATH filter kernel (N 0x100b6f40): steps of len / DENSITY along each node, LOOPED") {
    auto scene = [](bool looped) {
        std::vector<std::string> l = {"OBJECT=IM", "IM:TYPE=IMAGE", "OBJECT=A", "A:TYPE=VECTOR", "A:SIZE=2",
                                      "A:VALUE=3,4", "OBJECT=B", "B:TYPE=VECTOR", "B:SIZE=2", "B:VALUE=-2,0",
                                      "OBJECT=P", "P:TYPE=PATH", "P:NODES=A,B", "OBJECT=F", "F:TYPE=FILTER",
                                      "F:ACTION=PATH"};
        auto e = std::make_unique<Env>(l);
        e->run("P^SETPROPERTY(\"DENSITY\",5)");
        e->run("F^SETPROPERTY(\"PATHDEF\",\"P\")");
        if (looped) e->run("F^SETPROPERTY(\"LOOPED\",\"TRUE\")");
        e->run("F^LINK(\"IM\")");
        e->run("F^START(\"IM\")");
        return e;
    };
    auto e = scene(false);
    auto* f = e->get<objects::Filter>("F");
    auto* im = e->get<objects::Image>("IM");
    auto* r = f->filter()->records()[0].get();
    // node A: len 5 / DENSITY 5 is one step, (3, 4) at once, then the next node from there
    f->filter()->tick();
    CHECK(im->x == 3);
    CHECK(im->y == 4);
    CHECK(r->seg == 1);
    CHECK(r->px == 3);
    // node B: len 2 / 5, 0.4 steps: -2 / 0.4 = -5 a tick, past the node at once; the last node
    // returns 1: vt 0x30 0x1005baa0 stops the record's graphics object, the run is over
    f->filter()->tick();
    CHECK(im->x == -2);
    CHECK(!r->running);
    f->filter()->tick();
    CHECK(im->x == -2);
    // DENSITY 0.5: B is 4 steps of -0.5, a move only where the truncated fraction changes (the
    // record put back on by hand, along B again)
    e->run("P^SETPROPERTY(\"DENSITY\",0.5)");
    r->running = true;
    r->fx = 0;
    r->px = 3;
    im->x = 3;
    f->filter()->tick();
    CHECK(im->x == 3);
    f->filter()->tick();
    CHECK(im->x == 2);
    f->filter()->tick();
    CHECK(im->x == 2);
    f->filter()->tick();
    CHECK(im->x == 1);
    auto l = scene(true);
    auto* lr = l->get<objects::Filter>("F")->filter()->records()[0].get();
    l->get<objects::Filter>("F")->filter()->tick();
    l->get<objects::Filter>("F")->filter()->tick();
    // LOOPED: the last node done starts over at the first, from where the object is
    CHECK(lr->running);
    CHECK(lr->seg == 0);
    CHECK(lr->px == -2);
    CHECK(strictStops([&] {
        auto x = scene(false);
        x->run("P^ADD(\"IM\")");
        auto* xf = x->get<objects::Filter>("F")->filter();
        xf->tick();
        xf->tick();
        xf->tick();
    }));
}

TEST_CASE("FIFO / LIFO (N 0x1007d0e0): PUSH copies, POP first / last, ONEMPTY and \"NULL\", GETSIZE, ISEMPTY") {
    Env e({"OBJECT=Q", "Q:TYPE=FIFO", "Q:ONEMPTY={LOG^SET(\"empty\");}", "OBJECT=L", "L:TYPE=LIFO",
           "OBJECT=LOG", "LOG:TYPE=STRING", "OBJECT=I", "I:TYPE=INTEGER", "I:VALUE=7", "OBJECT=B", "B:TYPE=BEHAVIOUR",
           "B:CODE={}"});
    CHECK(e.run("Q^ISEMPTY()").b == 1);
    e.run("Q^PUSH(I,\"a\",2.5)");
    // the pushed INTEGER is a copy: changing I later does not reach it
    e.run("I^SET(8)");
    CHECK(e.run("Q^GETSIZE()").i == 3);
    script::Value v = e.run("Q^POP()");
    CHECK(v.type == script::VType::Int);
    CHECK(v.i == 7);
    CHECK(e.run("Q^POP()").s == "a");
    CHECK(e.run("Q^POP()").d == 2.5);
    CHECK(e.run("Q^POP()").s == "NULL");
    CHECK(e.get<objects::Variable>("LOG")->value().s == "empty");
    e.run("L^PUSH(1,2)");
    CHECK(e.run("L^POP()").i == 2);
    CHECK(e.run("L^ISEMPTY()").b == 0);
    // copyVariable of a non-variable is null: a null goes in and comes out
    e.run("L^PUSH(B)");
    CHECK(e.run("L^POP()").isNull());
    // the plain ctors (the binary scene's) both make a CXFifoQuene
    objects::Queue plain(&e.scene, nullptr, true);
    CHECK(plain.type() == objects::TLifo);
    plain.push(script::Value::ofInt(1));
    plain.push(script::Value::ofInt(2));
    CHECK(plain.pop().i == 1);
}

TEST_CASE("CDataBuffer2Dim (N 0x1002a610): the copy, at / nextLine / prevLine move the cursor, clone writes past") {
    const uint8_t px[12] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
    gfx::DataBuffer2Dim b(px, 3, 2, 2);
    CHECK(b.count == 6);
    CHECK(b.size == 2);
    CHECK(b.getWidth() == 3);
    CHECK(b.getHeight() == 2);
    CHECK(b.data[11] == 12);
    CHECK(b.cursor == 0);
    b.at(1, 1);
    CHECK(b.cursor == 8);
    b.prevLine();
    CHECK(b.cursor == 2);
    b.nextLine();
    CHECK(b.cursor == 8);
    gfx::DataBuffer d(px, 6, 2);
    d.cursor = 4;
    auto c = d.clone();
    CHECK(c->cursor == 4);
    CHECK(c->data == d.data);
    CHECK(strictStops([&] { (void)b.clone(); }));
}

namespace {
// a PSD as CPSD::Load(CFile*) N 0x100c86b0 reads it: one layer w x h at (left, top), three raw
// channels (red, green, blue) or the ids given, the name "abc"
std::string psdOf(int left, int top, int w, int h, std::vector<int16_t> ids, std::vector<uint16_t> comps,
                  const std::vector<std::vector<uint8_t>>& data) {
    std::string s;
    auto u8 = [&](int v) { s += (char)(v & 0xff); };
    auto be16 = [&](int v) { u8(v >> 8), u8(v); };
    auto be32 = [&](int v) { be16(v >> 16), be16(v); };
    s += "8BPS";
    s.append(22, '\0');
    be32(0);  // the colour mode length, read and not skipped
    be32(0);  // the resources length, skipped
    be32(0);
    be32(0);
    be16(1);
    be32(top), be32(left), be32(top + h), be32(left + w);
    be16((int)ids.size());
    for (int16_t id : ids) be16(id), be32(0);
    s += "8BIMnorm";
    s.append(8, '\0');
    be32(0);  // no mask
    be32(0);  // no blending ranges
    u8(3);
    s += "abc";
    // the channel data follows: its first four bytes are no 8BIM block and are put back
    for (size_t j = 0; j < ids.size(); j++) {
        be16(comps[j]);
        for (uint8_t b : data[j]) u8(b);
    }
    return s;
}
}

TEST_CASE("CPSD::Load (N 0x100c86b0): a raw layer's channels joined blue, green, red; the layer API") {
    gfx::Psd p;
    p.load(psdOf(5, 7, 2, 1, {0, 1, 2, -1}, {0, 0, 0, 0}, {{10, 11}, {20, 21}, {30, 31}, {0xff, 0x80}}));
    REQUIRE(p.layerNo() == 1);
    REQUIRE(p.currentLayer());
    const gfx::Psd::Layer& L = *p.currentLayer();
    CHECK(L.w == 2);
    CHECK(L.h == 1);
    CHECK(L.x == 5);
    CHECK(L.y == 7);
    CHECK(L.name == "abc");
    CHECK(L.bgr == std::vector<uint8_t>{30, 20, 10, 31, 21, 11});
    REQUIRE(L.alpha);
    CHECK(*L.alpha == std::vector<uint8_t>{0xff, 0x80});
    CHECK(p.visible);
    CHECK(p.layerName(-1) == "abc");
    int l, t, r, b;
    p.layerRect(l, t, r, b);
    CHECK(l == 5);
    CHECK(r == 7);
    // SetPosition: right = left + x, then left = x
    p.setPosition(1, 2);
    p.layerRect(l, t, r, b);
    CHECK(l == 1);
    CHECK(r == 6);
    CHECK(t == 2);
    CHECK(b == 9);
    // a compression other than 0 and 1 gives a null channel: red stays 0
    gfx::Psd q;
    q.load(psdOf(0, 0, 1, 1, {0, 1, 2}, {2, 0, 0}, {{}, {5}, {6}}));
    CHECK(q.currentLayer()->bgr == std::vector<uint8_t>{6, 5, 0});
    CHECK(strictStops([] {
        gfx::Psd x;
        x.load(psdOf(0, 0, 1, 1, {0}, {1}, {{0, 1, 0, 9}}));
    }));
    CHECK(strictStops([] {
        gfx::Psd x;
        x.load(std::string("8BPS"));
    }));
    gfx::Psd none;
    CHECK(none.load(std::nullopt) == 0);
    CHECK(!none.visible);
}

TEST_CASE("MOVIE (N 0x1006eb00): the logic up to the first DirectShow call, PLAY with no stream stops") {
    Env e({"OBJECT=M", "M:TYPE=MOVIE", "M:POSITION=3,4", "M:ONFINISHED={LOG^SET(\"fin\");}", "OBJECT=LOG",
           "LOG:TYPE=STRING"});
    auto* m = e.get<objects::Movie>("M");
    REQUIRE(m);
    CHECK(m->type() == objects::TMovie);
    CHECK(m->x == 3);
    CHECK(m->y == 4);
    // no stream: play is stop(true), notify(3), ONFINISHED
    e.run("M^PLAY()");
    CHECK(e.get<objects::Variable>("LOG")->value().s == "fin");
    e.run("M^SETLOOP(2,5)");
    CHECK(m->loopStart == 20000);
    CHECK(m->loopEnd == 50000);
    e.run("M^SETLOOP()");
    CHECK(m->loopEnd == -10000);
    e.run("M^SETPOSITION(7,8)");
    CHECK(m->x == 7);
    e.run("M^PAUSE()");
    e.run("M^RESUME()");
    // LOAD reaches CoCreateInstance; isPlaying and seek read the null stream
    CHECK(!e.run("M^LOAD(\"A.AVI\")").b);
    CHECK(strictStops([] {
        Env x({"OBJECT=M", "M:TYPE=MOVIE"});
        x.run("M^LOAD(\"A.AVI\")");
    }));
    CHECK(strictStops([] { Env x({"OBJECT=M", "M:TYPE=MOVIE", "M:FILENAME=A.AVI"}); }));
    CHECK(strictStops([] {
        Env x({"OBJECT=M", "M:TYPE=MOVIE"});
        x.run("M^ISPLAYING()");
    }));
    CHECK(strictStops([] {
        Env x({"OBJECT=M", "M:TYPE=MOVIE"});
        x.run("M^SEEK(1)");
    }));
}
