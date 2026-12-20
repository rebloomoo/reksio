#pragma once
// runs a recording of Inertia's calls (BLOOMOO_TRACEOPS) against the physics alone, and checks its float
// digests, which tools/winetrace/opsdigest.py took from the original's trace under wine. without the engine,
// so that the native tests and the wasm build run the same thing
#include "objects/newton_rikwa.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace bloomoo::objects::newton {

struct ReplayOp {
    char c = 0;
    int cb = -1;
    int id = -1;
    std::vector<float> v;
};

struct ReplayResult {
    uint64_t lines = 0;
    uint64_t checked = 0;
    uint64_t firstBad = 0;  // the digest count where it first differed, 0 for none
};

inline ReplayResult replayOps(const std::string& ops, const std::string& digests) {
    std::vector<ReplayOp> list;
    {
        std::istringstream in(ops);
        std::string line;
        while (std::getline(in, line)) {
            if (line.empty()) continue;
            std::istringstream l(line);
            ReplayOp o;
            std::string h;
            l >> o.c >> o.cb >> o.id;
            while (l >> h) {
                uint32_t u = (uint32_t)std::strtoul(h.c_str(), nullptr, 16);
                float f;
                std::memcpy(&f, &u, 4);
                o.v.push_back(f);
            }
            list.push_back(std::move(o));
        }
    }
    std::vector<std::pair<uint64_t, uint64_t>> want;
    {
        std::istringstream in(digests);
        unsigned long long n, d;
        std::string a, b;
        while (in >> a >> b) {
            n = std::strtoull(a.c_str(), nullptr, 10);
            d = std::strtoull(b.c_str(), nullptr, 16);
            want.push_back({n, d});
        }
    }
    ReplayResult res;
    size_t wi = 0;
    std::unique_ptr<World> w;
    std::vector<Body*> byRid;
    size_t next = 0;
    uint64_t digest = 0xcbf29ce484222325ull, count = 0;

    auto exec = [&](const ReplayOp& o) {
        Body* b = o.id >= 0 && o.id < (int)byRid.size() ? byRid[(size_t)o.id] : nullptr;
        switch (o.c) {
        case 'S': byRid.push_back(w->createSphere(o.v[0])); break;
        case 'B': byRid.push_back(w->createBox(o.v[0], o.v[1], o.v[2])); break;
        case 'T': byRid.push_back(w->createTree(o.v)); break;
        case 'M': w->setMass(b, o.v[0], o.v[1], o.v[2], o.v[3]); break;
        case 'J': w->addJoint2D(b); break;
        case 'P': w->setPosition(b, o.v[0], o.v[1], o.v[2]); break;
        case 'O': w->setRotation(b, o.v[0], o.v[1]); break;
        case 'L': w->setLinearDamping(b, o.v[0]); break;
        case 'F': w->addForce(b, o.v[0], o.v[1]); break;
        case 'V': w->setVelocity(b, o.v[0], o.v[1]); break;
        case 'G': w->setGroup(b, (int)o.v[0]); break;
        case 'A': break;  // older recordings: Inertia's own mass, the step reads Newton's now
        case 'N': w->forget(b); break;
        case 'D': w->destroy(b); break;
        case 'E': w->setGravity(o.v[0], o.v[1]); break;
        case 'C': w->setClearForces(o.v[0] != 0.0f); break;
        default: break;
        }
    };
    auto inStep = [&]() {
        while (next < list.size() && list[next].cb >= 0 && list[next].cb == w->callbacks) exec(list[next++]);
    };
    auto check = [&]() {
        if (wi < want.size() && w->digestCount == want[wi].first) {
            res.checked++;
            if (w->digest != want[wi].second && !res.firstBad) res.firstBad = want[wi].first;
            wi++;
        }
    };
    while (next < list.size()) {
        const ReplayOp o = list[next++];
        if (o.c == 'W') {
            if (w) {
                digest = w->digest;
                count = w->digestCount;
            }
            w = std::make_unique<World>();
            w->digest = digest;
            w->digestCount = count;
            w->onTransform = [&](Body*) {
                check();
                inStep();
            };
            w->onTrigger = [&](Body*, Body*) { inStep(); };
            w->onCollision = [&](Body*, Body*) { inStep(); };
            byRid.clear();
        } else if (o.c == 'U') {
            w->update();
        } else {
            exec(o);
        }
    }
    if (w) res.lines = w->digestCount;
    if (wi < want.size() && !res.firstBad) res.firstBad = want[wi].first;
    return res;
}

}
