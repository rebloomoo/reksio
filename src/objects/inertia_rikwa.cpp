#include "objects/inertia_rikwa.h"

#include "objects/newton_rikwa.h"

#include "engine/engine.h"
#include "engine/paths.h"
#include "objects/canvasobserver.h"
#include "objects/container.h"
#include "objects/gfxref.h"
#include "objects/inertia_math.h"
#include "objects/object.h"
#include "objects/msvcr80_sincos.h"
#include "objects/x87_math.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "script/xstring.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

// addresses below are Inertia.dll's unless they say Newton. the physics are in newton_rikwa.cpp

namespace bloomoo::objects {
namespace {

#ifdef __clang__
#pragma clang fp contract(off)
#endif

// 0x10018660: the double holding 0.01f, not 0.01
constexpr double kScale = 0.009999999776482582;

using Body = InertiaBody;

class Inertia : public Object {
public:
    // CMC_Inertia vt 0x64 (Inertia.dll 0x1000a760): its own runner
    bool ownRunner() const override { return true; }
    Inertia(Container* c, const script::CnvElement* e, engine::Engine& eng) : Object(c, e->name, 0x271d), eng_(eng) {
        initHandlers(c, e);
        // FUN_10014610: the clock starts with the world
        last_ = eng_.clock().now();
        table_.assign(2000, nullptr);
        world_.trace = std::getenv("BLOOMOO_TRACEPHYS") != nullptr;
        if (const char* f = std::getenv("BLOOMOO_TRACEOPS")) {
            world_.record = std::fopen(f, "ab");
            if (world_.record) std::fprintf(world_.record, "W -1 -1\n");
        }
        // SETGRAVITY's default, FUN_10012040
        world_.setGravity(0.0f, -9.81f);
        world_.onTransform = [this](newton::Body* n) {
            if (Body* b = (Body*)n->user) transform(*b);
        };
        // FUN_10013ba0, FUN_10013a90
        auto signal = [](newton::Body* n, const char* what) {
            Body* b = (Body*)n->user;
            if (b && (b->linkFlags & 2) && b->obj) b->obj->onSignal(what);
        };
        world_.onTrigger = [signal](newton::Body* a, newton::Body* b) {
            signal(a, "ONSIGNAL^TRIGGER");
            signal(b, "ONSIGNAL^TRIGGER");
        };
        world_.onCollision = [signal](newton::Body* a, newton::Body* b) {
            signal(a, "ONSIGNAL^COLLISION");
            signal(b, "ONSIGNAL^COLLISION");
        };
    }

    std::vector<std::string> signalNames() const override { return {"ONINIT", "ONDONE", "ONSIGNAL"}; }

    Value call(script::Ctx& ctx, const std::string& m, script::Args& a) override {
        if (m == "SETGRAVITY") {
            // FUN_1000e7c0: (x, -y, 0)
            if (a.size() > 1) {
                // getParameterDouble 0, then 1 (0x1000e7ed / 0x1000e803)
                const double gx = a[0].toDbl();
                const double gy = a[1].toDbl();
                world_.setGravity((float)gx, -(float)gy);
            }
            return {};
        }
        if (m == "TICK") return Value::ofBool(tick());
        if (m == "RESETTIMER") {
            // FUN_100146c0: the elapsed time is cleared, the world's remainder (+0x34) is not
            elapsed_ = 0;
            last_ = eng_.clock().now();
            return {};
        }
        if (m == "CREATESPHERE" || m == "CREATEBOX") {
            // FUN_1000e8e0, FUN_1000ea20: mass, then sizes that a step here does not read
            if (a.size() < 4) return {};
            // getParameterDouble 0, 1, 2, 3, in order (0x1000e918..0x1000e95a / 0x1000ea58..0x1000ea9a)
            const double mass = a[0].toDbl();
            const double sx = a[1].toDbl(), sy = a[2].toDbl(), sz = a[3].toDbl();
            float x = (float)x87::fmul((double)(float)sx, kScale);
            float y = (float)x87::fmul((double)(float)sy, kScale);
            float z = (float)x87::fmul((double)(float)sz, kScale);
            Body* b = m == "CREATESPHERE" ? createSphere((float)mass, x, y, z) : createBox((float)mass, x, y, z);
            return Value::ofInt(add(b));
        }
        if (m == "LOAD") {
            if (!a.empty()) load(a[0].toStr());
            return {};
        }
        if (m == "DELETEBODY") {
            // FUN_1000f140: 0..2000 only; the CBody goes now, Newton's body at the step's end
            if (a.empty()) return {};
            int id = a[0].toInt();
            if (id >= 0 && id <= 2000) {
                if (Body* b = body(id)) remove(b);
            }
            return {};
        }
        if (m == "GETPOSITIONX" || m == "GETPOSITIONY") {
            // FUN_1000f1d0, FUN_1000f250: _ftol of the copy times 100
            if (a.empty()) return {};
            Body* b = body(a[0].toInt());
            if (!b) return {};
            return Value::ofInt(m == "GETPOSITIONX" ? (int)((uint32_t)toPixels(b->posX) + 400u) : (int)(300u - (uint32_t)toPixels(b->posY)));
        }
        if (m == "LINK") {
            // FUN_1000f360: only when the name is a graphics object and an object
            if (a.size() < 4 || !ctx.cont) return {};
            // getParameterInteger 0, getParameterString 1, getParameterBool 2, 3, all first (0x1000f3b0..0x1000f3f2)
            const int id = a[0].toInt();
            const std::string name = a[1].toStr();
            const bool f2 = a[2].toBool(), f3 = a[3].toBool();
            auto* g = graphicsObject(ctx.cont, name);
            auto* o = ctx.cont->getObject(name);
            if (!g || !o) return {};
            if (Body* b = body(id)) {
                b->gfx = g;
                b->obj = o;
                b->linkFlags = (f2 ? 1 : 0) | (f3 ? 2 : 0);
            }
            return {};
        }
        if (m == "UNLINK") {
            // FUN_1000f4e0
            if (a.empty()) return {};
            if (Body* b = body(a[0].toInt())) {
                b->gfx = nullptr;
                b->obj = nullptr;
                b->linkFlags = 0;
            }
            return {};
        }
        if (m == "SETPOSITION") {
            // FUN_1000f550 -> FUN_100069a0
            if (a.size() < 3) return {};
            // getParameterInteger 0, getParameterDouble 1, 2, before the body is looked up (0x1000f580..0x1000f5ac)
            const int id = a[0].toInt();
            const double px = a[1].toDbl(), py = a[2].toDbl();
            if (Body* b = body(id)) {
                // 0x1000f5e9 to 0x1000f619, at 24 bits when an animo's handler runs this from a step
                float y = (float)x87::fmul(x87::fsub(300.0, (double)(float)py), kScale);
                float x = (float)x87::fmul(x87::fsub((double)(float)px, 400.0), kScale);
                world_.setPosition(b->n, x, y, 0.0f);
                transform(*b);
            }
            return {};
        }
        if (m == "ADDFORCE") {
            // FUN_1000f840 -> FUN_10006e30: only on a pass whose TICK stepped, wakes the body
            if (a.size() < 3) return {};
            // getParameterInteger 0, getParameterDouble 1, 2, before the body is looked up (0x1000f870..0x1000f89c)
            const int id = a[0].toInt();
            const double fx = a[1].toDbl(), fy = a[2].toDbl();
            if (Body* b = body(id)) {
                if (stepped_) {
                    world_.addForce(b->n, (float)fx, -(float)fy);
                }
            }
            return {};
        }
        if (m == "SETVELOCITY") {
            // FUN_1000fe00 -> FUN_10006ce0: NewtonBodySetVelocity does not wake a frozen body
            if (a.size() < 3) return {};
            // getParameterInteger 0, getParameterDouble 1, 2, before the body is looked up (0x1000fe30..0x1000fe5c)
            const int id = a[0].toInt();
            const double vx = a[1].toDbl(), vy = a[2].toDbl();
            if (Body* b = body(id)) {
                world_.setVelocity(b->n, (float)vx, -(float)vy);
            }
            return {};
        }
        if (m == "GETSPEED") {
            // FUN_1000fd50
            if (a.empty()) return {};
            Body* b = body(a[0].toInt());
            if (!b) return {};
            // 0x1000fdbf: the products and their sum at the x87's default precision, stored to a float, and
            // 0x10009fd0's root is a float again
            // ANNSZCZUREK's ONSIGNAL^TRANSFORM calls this inside a step, where they are at 24 bits
            const float l2 = (float)x87::fadd(x87::fmul(b->n->v[0], b->n->v[0]), x87::fmul(b->n->v[1], b->n->v[1]));
            return Value::ofDbl((double)(float)std::sqrt((double)l2));
        }
        if (m == "SETLINEARDAMPING") {
            // FUN_1000fab0 -> Newton 0x100048b0
            if (a.size() < 2) return {};
            if (Body* b = body(a[0].toInt())) {
                world_.setLinearDamping(b->n, (float)a[1].toDbl());
            }
            return {};
        }
        if (m == "SETMATERIAL") {
            // FUN_1000ffc0, the names of 0x10012170's groups
            if (a.size() < 2) return {};
            if (Body* b = body(a[0].toInt())) {
                std::string s = script::upper(a[1].toStr());
                if (s == "DEFAULT") world_.setGroup(b->n, 0);
                else if (s == "SOFT") world_.setGroup(b->n, 2);
                else if (s == "BOUNCY") world_.setGroup(b->n, 1);
                else if (s == "STATIC") world_.setGroup(b->n, 3);
                else if (s == "NOCOLL") world_.setGroup(b->n, 4);
                else if (s == "TRIGGER") world_.setGroup(b->n, 5);
            }
            return {};
        }
        // 0x1000c7c0 lists these too.
        for (const char* no : {"CREATECONE", "CREATECYLINDER", "CREATECCYLINDER", "CREATEHULL", "CREATETREE", "GETCONTACTDATA", "CREATEJOINTBALL",
                               "ENABLECUSTOMUPDATE", "GETPOSITIONZ", "SETROTATION", "GETROTATION", "SETFORCE", "SETTORQUE", "ADDTORQUE",
                               "SETANGULARDAMPING", "GETVELOCITYX", "GETVELOCITYY", "SETOMEGA", "SETGRAVITYFACTOR"})
            if (m == no) notPorted(m.c_str());
        return Object::call(ctx, m, a);
    }

private:
    [[noreturn]] static void notPorted(const char* what) {
        std::fprintf(stderr, "inertia: %s is not ported, no script of the game reaches it\n", what);
        std::abort();
    }

    Body* body(int id) { return id >= 0 && id < (int)table_.size() ? table_[id] : nullptr; }

    Body* wrap(newton::Body* n) {
        auto b = std::make_unique<Body>();
        b->n = n;
        n->user = b.get();
        Body* p = b.get();
        bodies_.push_back(std::move(b));
        return p;
    }

    // FUN_10009070: the mass matrix's 0.2 is 0.2f (0x100183e0), the joint is FUN_10006540's
    Body* createSphere(float mass, float x, float y, float z) {
        if (mass < 0.0f) mass = 0.0f;
        // Newton 0x10001320: unequal radii make the scaled sphere 0x1000a7d0. every script passes 10,10,10 and
        // WORLD.INE 20,20,20
        const double ax = std::fabs((double)x);
        if (!(std::fabs(ax - std::fabs((double)y)) < 1e-05) || !(std::fabs(ax - std::fabs((double)z)) < 1e-05)) notPorted("a sphere with unequal radii");
        newton::Body* n = world_.createSphere(std::fabs(x));
        world_.setGroup(n, !(0.0f < mass) ? 3 : 0);  // fcomp, test ah 0x41: nan is static too
        world_.setMass(n, mass, inertiaSphereRow(mass, y, z), inertiaSphereRow(mass, x, z), inertiaSphereRow(mass, x, y));
        if (0.0f < mass) world_.addJoint2D(n);
        return wrap(n);
    }

    // FUN_10007e80
    Body* createBox(float mass, float x, float y, float z) {
        if (mass < 0.0f) mass = 0.0f;
        newton::Body* n = world_.createBox(x, y, z);
        world_.setGroup(n, !(0.0f < mass) ? 3 : 0);  // fcomp, test ah 0x41: nan is static too
        world_.setMass(n, mass, inertiaBoxRow(mass, y, z), inertiaBoxRow(mass, x, z), inertiaBoxRow(mass, x, y));
        if (0.0f < mass) world_.addJoint2D(n);
        return wrap(n);
    }

    // FUN_1000a810: the first free id
    int add(Body* b) {
        for (int i = 0; i < 2000; i++)
            if (!table_[i]) {
                table_[i] = b;
                b->id = i;
                return i;
            }
        return -1;
    }

    void remove(Body* b) {
        if (b->id >= 0) table_[b->id] = nullptr;
        world_.forget(b->n);
        world_.destroy(b->n);
        for (size_t i = 0; i < bodies_.size(); i++)
            if (bodies_[i].get() == b) {
                bodies_.erase(bodies_.begin() + (long)i);
                break;
            }
    }

    // FUN_10006720 under Newton's integrate or under SETPOSITION
    // FMUL by the double 100 (0x100182f8), then _ftol: rounded to 24 bits first when it runs inside a step
    int toPixels(float v) const {
        // 0x10015410, crt ftol: cvttsd2si gives 0x80000000 for nan and out of range, where a c cast is undefined
        const double d = x87::inStep ? (double)(v * 100.0f) : (double)v * 100.0;
        if (!(d > -2147483649.0 && d < 2147483648.0)) return (int)0x80000000u;
        return (int)d;
    }

    void transform(Body& b) {
        const float mx = b.n->m[12], my = b.n->m[13];
        b.posX = mx;
        b.posY = my;
        // vtable +0x108 around +0x58: CGraphicsObject::Invalidate 0x100078a1 twice, only the dirty rect, and the screen is
        // drawn whole each frame here. +0x58 on a CAnimo is 0x10001ff5, SetGlobalPosition
        if ((b.linkFlags & 1) && b.gfx)
            gfxSetPosition(b.gfx, (int)((uint32_t)toPixels(mx) + 400u), (int)(300u - (uint32_t)toPixels(my)));
        if ((b.linkFlags & 2) && b.obj) b.obj->onSignal("ONSIGNAL^TRANSFORM");
    }

    // FUN_1000a910: WORLD.INE, item 0x10013590 being the static wall
    void load(const std::string& name) {
        auto data = platform::vfs().read(engine::resolveFile(name, container() ? container()->fileDir() : ""));
        if (!data || data->size() < 8 || data->compare(0, 4, "INE1") != 0) return;
        size_t p = 4;
        // fread of one item of 4 bytes: what the file still has goes to the low bytes, the rest of the target stays
        auto rd = [&](void* to) {
            const size_t have = p < data->size() ? std::min<size_t>(4, data->size() - p) : 0;
            if (have) std::memcpy(to, data->data() + p, have);
            p += have;
        };
        auto u32 = [&]() {
            uint32_t v = 0;
            rd(&v);
            return v;
        };
        auto f32 = [&]() {
            float f = 0.0f;
            rd(&f);
            return f;
        };
        // a file of 4 to 7 bytes leaves 0x1000a96f's count as the stack had it, which has no value to port
        uint32_t count = u32();
        // 0x1000a95e sets the position up once and 0x1000a9c8 to 0x1000aa46 read over the same locals, so a short file
        // repeats the record before it and works the position out again from its own result. the other locals start
        // as the stack has them, here 0
        int id = 0, type = 0, skipped = 0, material = 0;
        float x = 0.0f, y = 0.0f, rotation = 0.0f;
        for (uint32_t i = 0; i < count; i++) {
            rd(&id);
            rd(&type);
            rd(&skipped);
            rd(&material);
            rd(&x);
            rd(&y);
            rd(&rotation);
            // 0x1000aa4f to 0x1000aa70, at the precision control
            x = (float)x87::fmul(x87::fsub((double)x, 400.0), kScale);
            y = (float)x87::fmul(x87::fsub(300.0, (double)y), kScale);
            if (id < 0 || id > 1999 || table_[id]) id = -1;
            Body* b = nullptr;
            if (type == 1 || type == 2) {
                float mass = f32();
                float sx = (float)x87::fmul((double)f32(), kScale);
                float sy = (float)x87::fmul((double)f32(), kScale);
                float sz = (float)x87::fmul((double)f32(), kScale);
                b = type == 2 ? createSphere(mass, sx, sy, sz) : createBox(mass, sx, sy, sz);
            } else if (type == 7) {
                // FUN_1000b100: a polyline, its count and two floats a point
                uint32_t n = u32();
                // createTree holds the built result of WORLD.INE's five points, the builder is not ported
                if (n >= 2 && n != 5) notPorted("a wall of other than five points");
                // 0x10013590 and 0x1000b100 fail without a segment: no body, and the file goes on
                std::vector<float> xy, seen;
                for (uint32_t k = 0; k < n; k++) {
                    float px = f32();
                    float py = f32();
                    seen.push_back(px);
                    seen.push_back(py);
                    xy.push_back((float)x87::fmul(x87::fsub((double)px, 400.0), kScale));
                    xy.push_back((float)x87::fmul(x87::fsub(300.0, (double)py), kScale));
                }
                if (n < 2) continue;
                b = wrap(world_.createTree(xy));
                walls.push_back(std::move(seen));
            } else if (type >= 3 && type <= 6) {
                // 0x1000ae30, 0x1000af70, 0x1000aed0, 0x1000b010: cylinder, cone, chamfer cylinder, hull
                notPorted("a cone, cylinder or hull in a .ine file");
            } else {
                continue;  // the switch of 0x1000a910 has no other case and reads nothing more
            }
            if (id < 0) add(b);
            else {
                table_[id] = b;
                b->id = id;
            }
            if (type != 7) {
                // 0x10013c70 reads an unset slot for 3 and 4 and runs off the table past 7. WORLD.INE only has 0
                if (material < 0 || material == 3 || material == 4 || material > 7) notPorted("a .ine material outside the table");
                world_.setGroup(b->n, material == 1 ? 1 : material == 2 ? 2 : material == 7 ? 3 : material == 6 ? 4 : material == 5 ? 5 : 0);
                world_.setPosition(b->n, x, y, 0.0f);
                transform(*b);
                // 0x10006ab0: the file's rotation replaces the matrix's three rows, 0x10007850's sin and cos
                // 0x10007920 and 0x10007940: msvcr80's cos and sin of the float as a double, an fstp to a float at 0x10007935
                world_.setRotation(b->n, x87::toFloat(msvcr80::cosEntry((double)rotation, x87::nowMxcsr(), x87::nowCw())),
                                   x87::toFloat(msvcr80::sinEntry((double)rotation, x87::nowMxcsr(), x87::nowCw())));
                transform(*b);
            }
        }
    }

    // FUN_1000e850 -> FUN_10013d70: fixed steps of 1/60 while the elapsed time has one; only the last
    // two of a pass have the flag that lets ADDFORCE and the force reset through
    bool tick() {
        uint32_t now = eng_.clock().now();
        // FUN_10014660: QueryPerformanceCounter's difference over its frequency, as a float
        elapsed_ = (float)((double)(now - last_) * 1000000.0 / 1000000000.0);
        last_ = now;
        remainder_ = remainder_ + elapsed_;
        stepped_ = false;
        world_.setClearForces(false);
        // 0x10013dd2: fcompp of 1/60 with the remainder, test ah 0x41, jp leaves: a nan leaves too
        while (inertiaStepDue(remainder_)) {
            if (remainder_ < 0.033333335f) stepped_ = true;
            world_.setClearForces(stepped_);
            world_.update();
            remainder_ = remainder_ - 0.016666668f;
        }
        return stepped_;
    }

public:
    std::vector<std::vector<float>> walls;  // as the file has them, for the debug overlay
    // for a save state (inertia_state_rikwa.cpp)
    InertiaParts parts() { return {&bodies_, &table_, &last_, &elapsed_, &remainder_, &world_, &walls}; }
    static bool& stepped() { return stepped_; }
    std::vector<const gfx::Drawable*> bodyGraphics() const {
        std::vector<const gfx::Drawable*> out;
        for (auto& b : bodies_)
            if (b->gfx) out.push_back(b->gfx);
        return out;
    }

private:
    engine::Engine& eng_;
    std::vector<std::unique_ptr<Body>> bodies_;
    std::vector<Body*> table_;
        uint32_t last_ = 0;
    float elapsed_ = 0, remainder_ = 0;
    // DAT_1002877c: a global no constructor resets, so it outlives the scene. only TICK clears it
    static inline bool stepped_ = false;
    newton::World world_;
};

}

bool inertiaParts(Object* o, InertiaParts& out) {
    auto* in = dynamic_cast<Inertia*>(o);
    if (!in) return false;
    out = in->parts();
    return true;
}

bool& inertiaStepped() {
    return Inertia::stepped();
}

const std::type_info& inertiaClass() {
    return typeid(Inertia);
}

bool inertiaShapes(const Object* o, InertiaShapes& out) {
    auto* in = dynamic_cast<const Inertia*>(o);
    if (!in) return false;
    out.walls = in->walls;
    out.bodies = in->bodyGraphics();
    return true;
}

void registerInertiaRikwa(engine::Engine& eng) {
    eng.registerType("INERTIA", 5, [&eng](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        return std::make_unique<Inertia>(c, e, eng);
    });
    // CInertia::resolve 0x100096f0: Inertia.dll's module answers TYPE=INERTIA only
    eng.registerModuleType("INERTIA", "INERTIA");
}

}
