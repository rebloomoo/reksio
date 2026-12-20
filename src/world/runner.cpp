// the WORLD runner of RiWC's World.dll: the shared singleton (DAT_1001e490, vtable 0x10012814), its method table
// prepareMthHashSet 0x100079b0, the dispatcher run(int id, ...) 0x10007190 and one handler per method id. rea decompiles
// of each; the argument order of the handlers whose x87 stores ghidra drops comes from the rea listings.
// handler conventions: handler(this = runner; obj, container, params), obj is the CMC_World. a float parameter is
// getParameterDouble then fstp dword: rounded to float once. an integer goes through raw (no fild). a handler reads its
// parameters without checking the count except where it says so; a missing one is BlooMoo's getParameter* business.
// reach: 33 method names are called by riwc's live scripts. the others are "unreachable in riwc": no script calls the
// name ([W2] in the doc's reach table), so the jump-table case is never taken
#include "world/world.h"
#include "world/wnum.h"

namespace bloomoo::riwc::world {

namespace {

WorldRunner* g_runner = nullptr;  // DAT_1001e490

using Handler = Result (*)(WorldRunner&, CMC_World*, Container*, Params&);

float fparam(WorldRunner& r, Params& p, int i) { return wn::f(r.host().getParameterDouble(p, i)); }
int iparam(WorldRunner& r, Params& p, int i) { return r.host().getParameterInteger(p, i); }
bool bparam(WorldRunner& r, Params& p, int i) { return r.host().getParameterBool(p, i); }

// 0x1000cfa0: SETGRAVITY(x, y, z)
Result hSetGravity(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const float x = fparam(r, p, 0), y = fparam(r, p, 1), z = fparam(r, p, 2);
    w->setGravity(x, y, z);
    return std::nullopt;
}

// 0x1000ce00: START
Result hStart(WorldRunner&, CMC_World* w, Container*, Params&) {
    w->start();
    return std::nullopt;
}

// 0x1000cf00: STOP
Result hStop(WorldRunner&, CMC_World* w, Container*, Params&) {
    w->stop();
    return std::nullopt;
}

// 0x1000cc20: ADDOBJECT(id, 9 floats). unreachable in riwc: no script calls ADDOBJECT ([W2] case id 0x4)
Result hAddObject(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    float f[9];
    for (int i = 0; i < 9; i++) f[i] = fparam(r, p, i + 1);
    w->addObject(id, f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[7], f[8]);
    return std::nullopt;
}

// 0x1000d070: SETOBJECTPROPERTIES(id, key, ...): only key "POSITION" (0x1001e470, CXString operator==) does anything,
// reading 2..4 and passing just the position pointers. unreachable in riwc: no script calls SETOBJECTPROPERTIES
// ([W2] case id 0x5)
Result hSetObjectProperties(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    const std::string key = r.host().getParameterString(p, 1);
    if (key == "POSITION") {
        float x = fparam(r, p, 2);
        float y = fparam(r, p, 3);
        float z = fparam(r, p, 4);
        w->setObjectProperties(id, 0, &x, &y, &z, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
    }
    return std::nullopt;
}

// 0x1000d210: MOVEOBJECTS, the step's dt as a Double
Result hMoveObjects(WorldRunner&, CMC_World* w, Container*, Params&) {
    return Variable::ofDouble(wn::d(w->moveObjects()));
}

// 0x1000d240: GETPOSITIONX(id), Integer
Result hGetPositionX(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    return Variable::ofInt(w->getPositionX(id));
}

// 0x1000d380: GETPOSITIONY(id)
Result hGetPositionY(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    return Variable::ofInt(w->getPositionY(id));
}

// 0x1000d460: GETPOSITIONZ(id)
Result hGetPositionZ(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    return Variable::ofInt(w->getPositionZ(id));
}

// 0x1000d500: SETOBJECTFORCE and SETFORCE(id, x, y, z). unreachable in riwc: no script calls either name
// ([W2] case id 0xa,0x31)
Result hSetForce(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    const float x = fparam(r, p, 1), y = fparam(r, p, 2), z = fparam(r, p, 3);
    w->setForce(id, x, y, z);
    return std::nullopt;
}

// 0x1000d710: GETANGLE(id), _ftol of the angle (0x1000d738)
Result hGetAngle(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    return Variable::ofInt(worldFtol(w->getAngle(id)));
}

// 0x1000d750: SETPOSITIONCOORD(id, axis, v). unreachable in riwc: no script calls it ([W2] case id 0xc)
Result hSetPositionCoord(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    const int axis = iparam(r, p, 1);
    const float v = fparam(r, p, 2);
    w->setPositionCoord(id, axis, v);
    return std::nullopt;
}

// 0x1000d920: SETANGLE(id, a). unreachable in riwc ([W2] case id 0xd)
Result hSetAngle(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    const float a = fparam(r, p, 1);
    w->setAngle(id, a);
    return std::nullopt;
}

// 0x1000da10: ROTATE(id, axis, a). unreachable in riwc ([W2] case id 0xe)
Result hRotate(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    const int axis = iparam(r, p, 1);
    const float a = fparam(r, p, 2);
    w->rotate(id, axis, a);
    return std::nullopt;
}

// 0x1000dad0: SETSPEED(id, v). unreachable in riwc ([W2] case id 0xf)
Result hSetSpeed(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    const float v = fparam(r, p, 1);
    w->setSpeed(id, v);
    return std::nullopt;
}

// 0x1000db20: GETCOLLISION(id[, other]), Bool. unreachable in riwc ([W2] case id 0x10)
Result hGetCollision(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    if (1 < p.count()) {
        const int other = iparam(r, p, 1);
        return Variable::ofBool(w->getCollision(id, other));
    }
    return Variable::ofBool(w->getCollision(id));
}

// 0x1000dba0: SETDISPERSION(id, d). unreachable in riwc ([W2] case id 0x11)
Result hSetDispersion(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    const float d = fparam(r, p, 1);
    w->setDispersion(id, d);
    return std::nullopt;
}

// 0x1000dbf0: ENABLEMESH(id[, on = true]). unreachable in riwc ([W2] case id 0x12)
Result hEnableMesh(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    const bool on = p.count() < 2 ? true : bparam(r, p, 1);
    w->enableMesh(id, on);
    return std::nullopt;
}

// 0x1000dc40: COLLIDEMESH(id[, on = true]). unreachable in riwc ([W2] case id 0x13)
Result hCollideMesh(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    const bool on = p.count() < 2 ? true : bparam(r, p, 1);
    w->collideMesh(id, on);
    return std::nullopt;
}

// 0x1000dc90: ISMESHENABLED(id), Bool. unreachable in riwc ([W2] case id 0x14)
Result hIsMeshEnabled(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    return Variable::ofBool(w->isMeshEnabled(id));
}

// 0x1000dcd0: ISMESHCOLLIDING(id), Bool. unreachable in riwc ([W2] case id 0x15)
Result hIsMeshColliding(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    return Variable::ofBool(w->isMeshColliding(id));
}

// 0x1000dd10: SETVELOCITY(id, x, y, z), the bool is always false
Result hSetVelocity(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    const float x = fparam(r, p, 1), y = fparam(r, p, 2), z = fparam(r, p, 3);
    w->setVelocity(id, x, y, z, false);
    return std::nullopt;
}

// 0x1000dda0: FOLLOW(id, 6 floats), Double. unreachable in riwc ([W2] case id 0x17)
Result hFollow(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    float f[6];
    for (int i = 0; i < 6; i++) f[i] = fparam(r, p, i + 1);
    return Variable::ofDouble(wn::d(w->follow(id, f[0], f[1], f[2], f[3], f[4], f[5])));
}

// 0x1000de90: FOLLOWPATH(id, a, b, c), Double
Result hFollowPath(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    const float a = fparam(r, p, 1), b = fparam(r, p, 2), c = fparam(r, p, 3);
    return Variable::ofDouble(wn::d(w->followPath(id, a, b, c)));
}

// 0x1000df30: GOTOPATH(id, a), Double. unreachable in riwc ([W2] case id 0x21)
Result hGotoPath(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    const float a = fparam(r, p, 1);
    return Variable::ofDouble(wn::d(w->gotoPath(id, a)));
}

// 0x1000df90: FINDPATH(id, target, x, y, z[, flag[, rel]]), both bools default 1 (0x1000dfc0, 0x1000dfc5)
Result hFindPath(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    bool flag = true, rel = true;
    const int id = iparam(r, p, 0);
    const int target = iparam(r, p, 1);
    const float x = fparam(r, p, 2), y = fparam(r, p, 3), z = fparam(r, p, 4);
    if (5 < p.count()) flag = bparam(r, p, 5);
    if (6 < p.count()) rel = bparam(r, p, 6);
    w->findPath(id, target, x, y, z, flag, rel);
    return std::nullopt;
}

// 0x1000e080: SETLIMIT(id, x1, y1, z1, x2, y2, z2)
Result hSetLimit(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    float f[6];
    for (int i = 0; i < 6; i++) f[i] = fparam(r, p, i + 1);
    w->setLimit(id, f[0], f[1], f[2], f[3], f[4], f[5]);
    return std::nullopt;
}

// 0x1000e150: GETSPEED(id), Double
Result hGetSpeed(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    return Variable::ofDouble(wn::d(w->getSpeed(id)));
}

// 0x1000e2f0: SETCOLLISIONTYPE(id, type). unreachable in riwc ([W2] case id 0x1b)
Result hSetCollisionType(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    const int type = iparam(r, p, 1);
    w->setCollisionType(id, type);
    return std::nullopt;
}

// 0x1000e410: SETMAXSPEED(id, v). unreachable in riwc ([W2] case id 0x1c)
Result hSetMaxSpeed(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    const float v = fparam(r, p, 1);
    w->setMaxSpeed(id, v);
    return std::nullopt;
}

// 0x1000e4c0: ADDMESHWAYPOINT(id[, x, y, z]). unreachable in riwc ([W2] case id 0x20)
Result hAddMeshWayPoint(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    if (1 < p.count()) {
        const float x = fparam(r, p, 1), y = fparam(r, p, 2), z = fparam(r, p, 3);
        w->addMeshWayPoint(id, x, y, z);
        return std::nullopt;
    }
    w->addMeshWayPoint(id);
    return std::nullopt;
}

// 0x1000e580: LINK(id, name[, flags]): flags only when the count is exactly 3, else 3. the gfx by
// getGraphicsObject(name), the signal target by getObject(name's buffer)
Result hLink(WorldRunner& r, CMC_World* w, Container* c, Params& p) {
    const int id = iparam(r, p, 0);
    const std::string name = r.host().getParameterString(p, 1);
    GraphicsObject* gfx = r.host().getGraphicsObject(c, name);
    SignalTarget* obj = r.host().getObject(c, name);
    int flags;
    if (p.count() == 3) {
        flags = iparam(r, p, 2);
    } else {
        flags = 3;
    }
    w->link(id, gfx, obj, flags);
    return std::nullopt;
}

// 0x1000e670: SETMASS(id, m). unreachable in riwc ([W2] case id 0x24)
Result hSetMass(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    const float m = fparam(r, p, 1);
    w->setMass(id, m);
    return std::nullopt;
}

// 0x1000e6c0: SETG(id, g), the double unrounded
Result hSetG(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    const double g = r.host().getParameterDouble(p, 1);
    w->setG(id, g);
    return std::nullopt;
}

// 0x1000e710: LOAD(file), getParameterString index 0 (0x1000e72e)
Result hLoad(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const std::string file = r.host().getParameterString(p, 0);
    w->load(file);
    return std::nullopt;
}

// 0x1000e780: REMOVEOBJECT(id)
Result hRemoveObject(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    w->removeObject(id);
    return std::nullopt;
}

// 0x1000e7b0: UNLINK(id)
Result hUnlink(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    w->unlink(id);
    return std::nullopt;
}

// 0x1000e7e0: case 0x40, reads parameter 0 and drops it. unreachable in riwc: no name maps to 0x40 ([W2] case id 0x40)
Result hCase40(WorldRunner& r, CMC_World*, Container*, Params& p) {
    iparam(r, p, 0);
    return std::nullopt;
}

// 0x1000e800: PAUSELINK(id[, any]): a second parameter (its value unread) switches to the flags toggle. unreachable in
// riwc ([W2] case id 0x2a)
Result hPauseLink(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    if (1 < p.count()) {
        w->pauseLink(id, true);
        return std::nullopt;
    }
    w->pauseLink(id, false);
    return std::nullopt;
}

// 0x1000e850: RESUMELINK(id[, any]). unreachable in riwc ([W2] case id 0x2b)
Result hResumeLink(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    if (1 < p.count()) {
        w->resumeLink(id, true);
        return std::nullopt;
    }
    w->resumeLink(id, false);
    return std::nullopt;
}

// 0x1000e8a0: SETPOSITION(id, x, y, z[, rel]), rel only when count > 4, default false (0x1000e8c2)
Result hSetPosition(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    bool rel = false;
    const int id = iparam(r, p, 0);
    const float x = fparam(r, p, 1), y = fparam(r, p, 2), z = fparam(r, p, 3);
    if (4 < p.count()) rel = bparam(r, p, 4);
    w->setPosition(id, x, y, z, rel);
    return std::nullopt;
}

// 0x1000e950: SETALWAYSACTIVE(id[, on = true]). unreachable in riwc ([W2] case id 0x1d)
Result hSetAlwaysActive(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    const bool on = p.count() < 2 ? true : bparam(r, p, 1);
    w->setAlwaysActive(id, on);
    return std::nullopt;
}

// 0x1000e9a0: SETACTIVE. count 3 with parameter 1 of type 1 (CMC_Object::getType): SetActivePath(id, int, bool);
// count 3 otherwise: SetActive(id, b1, b2); count 2: SetActive(id, b1, true); else SetActive(id, true, true)
Result hSetActive(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    bool a, b;
    if (p.count() == 3) {
        if (p.typeAt(1) == 1) {
            const int path = iparam(r, p, 1);
            const bool on = bparam(r, p, 2);
            w->setActivePath(id, path, on);
            return std::nullopt;
        }
        a = bparam(r, p, 1);
        b = bparam(r, p, 2);
    } else if (p.count() == 2) {
        a = bparam(r, p, 1);
        b = true;
    } else {
        b = true;
        a = true;
    }
    w->setActive(id, a, b);
    return std::nullopt;
}

// 0x1000ea70: SETGRAVITYCENTER(id[, on = true])
Result hSetGravityCenter(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    const bool on = p.count() < 2 ? true : bparam(r, p, 1);
    w->setGravityCenter(id, on);
    return std::nullopt;
}

// 0x1000eac0: USEFF(on). unreachable in riwc ([W2] case id 0x22)
Result hUseFF(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const bool on = bparam(r, p, 0);
    w->useFF(on);
    return std::nullopt;
}

// 0x1000eaf0: GETMOVEDISTANCE(id[, dx, dy, dz]), Double. with exactly 4 parameters, elements 1..3 are taken as
// CMC_Double* straight from the vector (no getParameter, no type check) and get the move vector via setValue
Result hGetMoveDistance(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    if (p.count() == 4) {
        float x = 0, y = 0, z = 0;
        w->getMoveVector(id, &x, &y, &z);
        p.setDoubleAt(1, wn::d(x));
        p.setDoubleAt(2, wn::d(y));
        p.setDoubleAt(3, wn::d(z));
    }
    return Variable::ofDouble(wn::d(w->getMoveDistance(id)));
}

// 0x1000ebb0: ADDFORCE(id, x, y, z[, px, py, pz]): count 4 AddForce, any other count AddForceAt
Result hAddForce(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    const float x = fparam(r, p, 1), y = fparam(r, p, 2), z = fparam(r, p, 3);
    if (p.count() == 4) {
        w->addForce(id, x, y, z);
        return std::nullopt;
    }
    const float px = fparam(r, p, 4), py = fparam(r, p, 5), pz = fparam(r, p, 6);
    w->addForceAt(id, x, y, z, px, py, pz);
    return std::nullopt;
}

// 0x1000ecc0: GETROTATIONX(id), _ftol (0x1000ece8). unreachable in riwc ([W2] case id 0x54)
Result hGetRotationX(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    return Variable::ofInt(worldFtol(w->getRotationX(id)));
}

// 0x1000ed00: GETROTATIONY(id), _ftol (0x1000ed28). unreachable in riwc ([W2] case id 0x55)
Result hGetRotationY(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    return Variable::ofInt(worldFtol(w->getRotationY(id)));
}

// 0x1000ed40: GETROTATIONZ(id), _ftol (0x1000ed68)
Result hGetRotationZ(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    return Variable::ofInt(worldFtol(w->getRotationZ(id)));
}

// 0x1000ed80: SETBODYPROPERTIES(id, 4 floats). unreachable in riwc ([W2] case id 0x2d)
Result hSetBodyProperties(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    float f[4];
    for (int i = 0; i < 4; i++) f[i] = fparam(r, p, i + 1);
    w->setBodyProperties(id, f[0], f[1], f[2], f[3]);
    return std::nullopt;
}

// 0x1000ee20: SETBODYDYNAMICS(id, 5 floats)
Result hSetBodyDynamics(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    float f[5];
    for (int i = 0; i < 5; i++) f[i] = fparam(r, p, i + 1);
    w->setBodyDynamics(id, f[0], f[1], f[2], f[3], f[4]);
    return std::nullopt;
}

// 0x1000c9a0: ADDBODY(id, 6 floats, int, int, 3 floats): indices 7 and 8 pushed as raw ints
Result hAddBody(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    float f[6];
    for (int i = 0; i < 6; i++) f[i] = fparam(r, p, i + 1);
    const int g = iparam(r, p, 7);
    const int h = iparam(r, p, 8);
    const float i9 = fparam(r, p, 9), j = fparam(r, p, 10), k = fparam(r, p, 11);
    w->addBody(id, f[0], f[1], f[2], f[3], f[4], f[5], g, h, i9, j, k);
    return std::nullopt;
}

// 0x1000eee0: JOIN(id1, id2, x, y, e, f[, ...]). indices 0..5 are read first whatever the count; count 6 adds lo -90,
// hi 90, 0, 0, 1; count 8 takes lo, hi from 6, 7 then 0, 0, 1; count 11 takes 6..10; any other count returns with no
// call
Result hJoin(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int a = iparam(r, p, 0);
    const int b = iparam(r, p, 1);
    const float x = fparam(r, p, 2), y = fparam(r, p, 3), e = fparam(r, p, 4), f = fparam(r, p, 5);
    float lo, hi, i, j, k;
    const int n = p.count();
    if (n == 6) {
        k = 1.0f;
        j = 0.0f;
        i = 0.0f;
        hi = 90.0f;
        lo = -90.0f;
    } else if (n == 8) {
        lo = fparam(r, p, 6);
        hi = fparam(r, p, 7);
        k = 1.0f;
        j = 0.0f;
        i = 0.0f;
    } else {
        if (n != 0xb) return std::nullopt;
        lo = fparam(r, p, 6);
        hi = fparam(r, p, 7);
        i = fparam(r, p, 8);
        j = fparam(r, p, 9);
        k = fparam(r, p, 10);
    }
    w->join(a, b, x, y, e, f, lo, hi, i, j, k);
    return std::nullopt;
}

// 0x1000f080: JOIN2(id1, id2, 9 floats). unreachable in riwc ([W2] case id 0x51)
Result hJoin2(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int a = iparam(r, p, 0);
    const int b = iparam(r, p, 1);
    float f[9];
    for (int i = 0; i < 9; i++) f[i] = fparam(r, p, i + 2);
    w->join2(a, b, f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[7], f[8]);
    return std::nullopt;
}

// 0x1000f1c0: JOINTSTEER(id, v). unreachable in riwc ([W2] case id 0x52)
Result hJointSteer(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    const float v = fparam(r, p, 1);
    w->jointSteer(id, v);
    return std::nullopt;
}

// 0x1000f210: JOINTSPEED(id, v). unreachable in riwc ([W2] case id 0x53)
Result hJointSpeed(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    const float v = fparam(r, p, 1);
    w->jointSpeed(id, v);
    return std::nullopt;
}

// 0x1000f260: BREAK(id). unreachable in riwc ([W2] case id 0x35)
Result hBreak(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    w->breakJoint(id);
    return std::nullopt;
}

// 0x1000f290: ZEROALL(id). unreachable in riwc ([W2] case id 0x36)
Result hZeroAll(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    w->zeroAll(id);
    return std::nullopt;
}

// 0x1000f2c0: ADDTOPATH(id, x, y, z). unreachable in riwc ([W2] case id 0x39)
Result hAddToPath(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    const float x = fparam(r, p, 1), y = fparam(r, p, 2), z = fparam(r, p, 3);
    w->addToPath(id, x, y, z);
    return std::nullopt;
}

// 0x1000f340: MOVETO(id, 5 floats), Double. unreachable in riwc ([W2] case id 0x37)
Result hMoveTo(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    float f[5];
    for (int i = 0; i < 5; i++) f[i] = fparam(r, p, i + 1);
    return Variable::ofDouble(wn::d(w->moveTo(id, f[0], f[1], f[2], f[3], f[4])));
}

// 0x1000f410: MOVETOPATH(id, a, b), Double. unreachable in riwc ([W2] case id 0x38)
Result hMoveToPath(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    const float a = fparam(r, p, 1), b = fparam(r, p, 2);
    return Variable::ofDouble(wn::d(w->moveToPath(id, a, b)));
}

// 0x1000f480: SETREFOBJECT(id)
Result hSetRefObject(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    w->setRefObject(id);
    return std::nullopt;
}

// 0x1000f4b0: SETMOVEFLAGS(bx, by): b0 | (b1 ? 2 : 0)
Result hSetMoveFlags(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const bool bx = bparam(r, p, 0);
    const bool by = bparam(r, p, 1);
    w->setMoveFlags((uint32_t)bx | ((uint32_t)(-(int32_t)by) & 2u));
    return std::nullopt;
}

// 0x1000f510: GETBKGPOSX, Double
Result hGetBkgPosX(WorldRunner&, CMC_World* w, Container*, Params&) { return Variable::ofDouble(wn::d(w->getBkgPosX())); }

// 0x1000f540: GETBKGPOSY, Double
Result hGetBkgPosY(WorldRunner&, CMC_World* w, Container*, Params&) { return Variable::ofDouble(wn::d(w->getBkgPosY())); }

// 0x1000f570: SETBKGSIZE(minX, maxX, minY, maxY)
Result hSetBkgSize(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const float a = fparam(r, p, 0), b = fparam(r, p, 1), c = fparam(r, p, 2), d = fparam(r, p, 3);
    w->setBkgSize(a, b, c, d);
    return std::nullopt;
}

// 0x1000f5f0: ADDWAYPOINT(id[, x, y, z]). with only the id it takes the current position through GETPOSITIONZ, Y, X
// (in that order, ints with the camera offsets for x and y) and turns them back into floats (fild) before the flip.
// unreachable in riwc ([W2] case id 0x46)
Result hAddWayPoint(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    if (1 < p.count()) {
        const float x = fparam(r, p, 1), y = fparam(r, p, 2), z = fparam(r, p, 3);
        w->addWayPoint(id, x, y, z);
        return std::nullopt;
    }
    const float z = (float)w->getPositionZ(id);
    const float y = (float)w->getPositionY(id);
    const float x = (float)w->getPositionX(id);
    w->addWayPoint(id, x, y, z);
    return std::nullopt;
}

// 0x1000f6e0: REMOVEWAYPOINT and REMOVEROUTE(id, n). unreachable in riwc ([W2] case id 0x47,0x48)
Result hRemoveWayPoint(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    const int n = iparam(r, p, 1);
    w->removeWayPoint(id, n);
    return std::nullopt;
}

// 0x1000f720: FOLLOWROUTE(id, a, b), Double. unreachable in riwc ([W2] case id 0x49)
Result hFollowRoute(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    const float a = fparam(r, p, 1), b = fparam(r, p, 2);
    return Variable::ofDouble(wn::d(w->followRoute(id, a, b)));
}

// 0x1000f7a0: ADDGRAVITYEX(id, other, on)
Result hAddGravityEx(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    const int other = iparam(r, p, 1);
    const bool on = bparam(r, p, 2);
    w->addGravityEx(id, other, on);
    return std::nullopt;
}

// the jump table at 0x10007850, ids 1..0x55; a null entry goes to the default (0x10007836)
Handler caseFor(int id) {
    switch (id) {
    case 0x01: return hSetGravity;
    case 0x02: return hStart;
    case 0x03: return hStop;
    case 0x04: return hAddObject;
    case 0x05: return hSetObjectProperties;
    case 0x06: return hMoveObjects;
    case 0x07: return hGetPositionX;
    case 0x08: return hGetPositionY;
    case 0x09: return hGetPositionZ;
    case 0x0a: return hSetForce;
    case 0x0b: return hGetAngle;
    case 0x0c: return hSetPositionCoord;
    case 0x0d: return hSetAngle;
    case 0x0e: return hRotate;
    case 0x0f: return hSetSpeed;
    case 0x10: return hGetCollision;
    case 0x11: return hSetDispersion;
    case 0x12: return hEnableMesh;
    case 0x13: return hCollideMesh;
    case 0x14: return hIsMeshEnabled;
    case 0x15: return hIsMeshColliding;
    case 0x16: return hSetVelocity;
    case 0x17: return hFollow;
    case 0x18: return hSetPosition;
    case 0x19: return hSetLimit;
    case 0x1a: return hGetSpeed;
    case 0x1b: return hSetCollisionType;
    case 0x1c: return hSetMaxSpeed;
    case 0x1d: return hSetAlwaysActive;
    case 0x1e: return hSetActive;
    case 0x1f: return hGetMoveDistance;
    case 0x20: return hAddMeshWayPoint;
    case 0x21: return hGotoPath;
    case 0x22: return hUseFF;
    case 0x23: return hLink;
    case 0x24: return hSetMass;
    case 0x25: return hLoad;
    case 0x26: return hRemoveObject;
    case 0x27: return hFollowPath;
    case 0x28: return hFindPath;
    case 0x29: return hUnlink;
    case 0x2a: return hPauseLink;
    case 0x2b: return hResumeLink;
    case 0x2c: return hAddForce;
    case 0x2d: return hSetBodyProperties;
    case 0x2e: return hSetBodyDynamics;
    case 0x2f: return hAddBody;
    case 0x30: return hGetRotationZ;
    case 0x31: return hSetForce;
    case 0x32: return hSetGravityCenter;
    case 0x33: return hSetG;
    case 0x34: return hJoin;
    case 0x35: return hBreak;
    case 0x36: return hZeroAll;
    case 0x37: return hMoveTo;
    case 0x38: return hMoveToPath;
    case 0x39: return hAddToPath;
    case 0x40: return hCase40;
    case 0x41: return hSetRefObject;
    case 0x42: return hGetBkgPosX;
    case 0x43: return hGetBkgPosY;
    case 0x44: return hSetMoveFlags;
    case 0x45: return hSetBkgSize;
    case 0x46: return hAddWayPoint;
    case 0x47: return hRemoveWayPoint;
    case 0x48: return hRemoveWayPoint;
    case 0x49: return hFollowRoute;
    case 0x50: return hAddGravityEx;
    case 0x51: return hJoin2;
    case 0x52: return hJointSteer;
    case 0x53: return hJointSpeed;
    case 0x54: return hGetRotationX;
    case 0x55: return hGetRotationY;
    default: return nullptr;  // 0x3a..0x3f, 0x4a..0x4f, 0 and above 0x55
    }
}

// riwc's puts of 0x100079b0 in order. CHashtable::put appends (RiWC 0x10032920), so SETPOSITION's second put (0x2b)
// is never returned
const std::pair<const char*, int> kPutsRiwc[] = {
    {"SETGRAVITY", 0x01},       {"START", 0x02},          {"STOP", 0x03},           {"ADDOBJECT", 0x04},
    {"SETOBJECTPROPERTIES", 0x05}, {"MOVEOBJECTS", 0x06}, {"GETPOSITIONX", 0x07},   {"GETPOSITIONY", 0x08},
    {"GETPOSITIONZ", 0x09},     {"SETOBJECTFORCE", 0x0a}, {"GETANGLE", 0x0b},       {"SETPOSITIONCOORD", 0x0c},
    {"SETPOSITION", 0x18},      {"SETANGLE", 0x0d},       {"ROTATE", 0x0e},         {"SETSPEED", 0x0f},
    {"GETCOLLISION", 0x10},     {"SETDISPERSION", 0x11},  {"ENABLEMESH", 0x12},     {"COLLIDEMESH", 0x13},
    {"ISMESHENABLED", 0x14},    {"ISMESHCOLLIDING", 0x15}, {"SETVELOCITY", 0x16},   {"FOLLOW", 0x17},
    {"SETLIMIT", 0x19},         {"GETSPEED", 0x1a},       {"SETCOLLISIONTYPE", 0x1b}, {"SETMAXSPEED", 0x1c},
    {"ADDMESHWAYPOINT", 0x20},  {"LINK", 0x23},           {"SETMASS", 0x24},        {"LOAD", 0x25},
    {"REMOVEOBJECT", 0x26},     {"FOLLOWPATH", 0x27},     {"FINDPATH", 0x28},       {"UNLINK", 0x29},
    {"PAUSELINK", 0x2a},        {"RESUMELINK", 0x2b},     {"SETPOSITION", 0x2b},    {"SETALWAYSACTIVE", 0x1d},
    {"SETACTIVE", 0x1e},        {"GETMOVEDISTANCE", 0x1f}, {"GOTOPATH", 0x21},      {"USEFF", 0x22},
    {"ADDFORCE", 0x2c},         {"SETBODYPROPERTIES", 0x2d}, {"SETBODYDYNAMICS", 0x2e}, {"ADDBODY", 0x2f},
    {"GETROTATIONX", 0x54},     {"GETROTATIONY", 0x55},   {"GETROTATIONZ", 0x30},   {"SETFORCE", 0x31},
    {"SETGRAVITYCENTER", 0x32}, {"SETG", 0x33},           {"JOIN", 0x34},           {"BREAK", 0x35},
    {"ZEROALL", 0x36},          {"MOVETO", 0x37},         {"MOVETOPATH", 0x38},     {"ADDTOPATH", 0x39},
    {"SETREFOBJECT", 0x41},     {"SETMOVEFLAGS", 0x44},   {"GETBKGPOSX", 0x42},     {"GETBKGPOSY", 0x43},
    {"SETBKGSIZE", 0x45},       {"ADDWAYPOINT", 0x46},    {"REMOVEWAYPOINT", 0x47}, {"REMOVEROUTE", 0x48},
    {"FOLLOWROUTE", 0x49},      {"ADDGRAVITYEX", 0x50},   {"JOIN2", 0x51},          {"JOINTSTEER", 0x52},
    {"JOINTSPEED", 0x53},
};

}  // namespace

Handler caseRiwc(int id) { return caseFor(id); }

const Variant*& variant() {
    static const Variant* v = nullptr;
    return v;
}

WorldRunner::WorldRunner(Host& host) : host_(host) { host_.runnerCtor(); }

// 0x100038e0, slot 0 of 0x10012814: the World copy of ~CMC_Scene_Runner 0x100045e0, then ~CMC_Runner
WorldRunner::~WorldRunner() { host_.runnerDtor(); }

WorldRunner* WorldRunner::instance() { return g_runner; }

// 0x100014f0: on first use new 0x18, CMC_Runner ctor, vptr 0x10012814, then vcall +0x28 (prepareMthHashSet)
WorldRunner* WorldRunner::getOrCreate(Host& host) {
    if (g_runner == nullptr) {
        g_runner = new WorldRunner(host);
        g_runner->prepareMthHashSet();
    }
    return g_runner;
}

// part of 0x10001210: (*runner->vtbl[0])(1), DAT_1001e490 = 0
void WorldRunner::destroyInstance() {
    if (g_runner != nullptr) {
        delete g_runner;
        g_runner = nullptr;
    }
}

// 0x100079b0: CMC_Runner::prepareMthHashSet, then 73 puts of new CStringHashCode(name) -> new CInteger(id) in this
// order. CHashtable::put appends (RiWC 0x10032920), so SETPOSITION's second put (0x2b) is never returned
void WorldRunner::prepareMthHashSet() {
    host_.runnerPrepareBase();
    // another build's table (ric 0x10007710) where the variant gives one
    if (const Variant* v = variant()) {
        for (int i = 0; i < v->methodCount; i++) methods_.emplace_back(v->methods[i].first, v->methods[i].second);
        return;
    }
    for (const auto& [name, id] : kPutsRiwc) methods_.emplace_back(name, id);
}

// CHashtable::get (RiWC 0x10032a70) returns the first match; -1 for a name World does not know (BlooMoo's resolveMethod
// decides what that does)
int WorldRunner::methodId(const std::string& name) const {
    for (const auto& [n, id] : methods_) {
        if (n == name) return id;
    }
    return -1;
}

// 0x10007190: cmp id-1, 0x54; ja default; jmp [0x10007850 + (id-1)*4]. every case stub passes (obj, container, params)
// on and returns the handler's value. the default (0x10007836) calls CMC_Runner::run(int, ...) 0x10099130, the base
// another build's range and table where the variant gives them (ric 0x10006fb0: cmp id-1, 0x48, table 0x100075e4,
// default 0x100075cc to CMC_Runner::run)
Result WorldRunner::run(int id, CMC_World* obj, Container* container, Params& params) {
    const Variant* v = variant();
    const unsigned last = v ? (unsigned)v->lastCase : 0x55u;
    if ((unsigned)(id - 1) <= last - 1) {
        if (Handler h = v ? v->caseFor(id) : caseFor(id)) return h(*this, obj, container, params);
    }
    return host_.runnerBaseRun(id, obj, container, params);
}

}  // namespace bloomoo::riwc::world
