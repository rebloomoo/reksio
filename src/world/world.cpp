// CMC_World of RiWC's World.dll: construction, the wrappers over ISekai, the link records and MOVEOBJECTS.
// every function was decompiled with rea (ghidra 12.1.4) on RiWC-Patched/World.dll; x87 details come from rea listings.
// floats: World stores every script number with fstp dword, so it is rounded to float once; a sum it
// keeps on the x87 stack is worked at the precision control (objects/x87_math.h, 53 bits in riwc) and rounded where the
// dll stores it.
#include "world/world.h"
#include "world/wnum.h"

#include "objects/x87_math.h"
#include "sekai/sekai.h"
#include "crt/msvcrt_xp.h"

#include <cstdint>

namespace bloomoo::riwc::world {


// 0x10012864 400.0f and 0x10012868 300.0f: sekai x = sx - 400, sekai y = 300 - sy. fld, fsub, then fstp dword as the
// argument
float flipX(float x) { return wn::f(wn::fsub(x, 400.0)); }
float flipY(float y) { return wn::f(wn::fsub(300.0, y)); }

namespace {

const char* const kSignalAtGoal = "ONSIGNAL^ATGOAL";        // 0x1001e0c8
const char* const kSignalNoPath = "ONSIGNAL^NOPATH";        // 0x1001e0b8
const char* const kSignalNoColl = "ONSIGNAL^NOCOLL";        // 0x1001e08c
const char* const kSignalPrefix = "ONSIGNAL^";              // 0x1001e0ac
const char* const kSignalAny = "ONSIGNAL^ANY";              // 0x1001e09c
const char* const kSignalFinished = "ONSIGNAL^ONFINISHED";  // 0x1001e078
const char* const kSignalStarted = "ONSIGNAL^ONSTARTED";    // 0x1001e064

}  // namespace

// _ftol, World's import from MSVCRT.dll (iat 0x10012630, stub 0x10010990): xp's msvcrt _ftol 0x77c4fa30, truncation to
// 64 bits and the low half (crt/msvcrt_xp.h)
int worldFtol(double v) { return crt::ftol(v); }

// 0x10001000: CMC_Object base (type 0x2713), the link array (+0x4c vtable 0x10012810, cap/count/items 0), the camera
// (0x1000f800), the vtable 0x10012780, then FILENAME (0x1001e010, the only property read), new ISekai, Create(file) with
// its hresult dropped, initializeBehaviours. ghidra removed block 0x100010d8: the null char* branch of the inline
// CXString(const char*) for the constant "FILENAME", which a constant never takes
CMC_World::CMC_World(Host& host, Container* container, Element* element) : host_(host) {
    host_.objectCtor(this, container, element, 0x2713);
    const std::string file = host_.getPropertyValue(element, "FILENAME");
    sekai_ = host_.newSekai();
    sekai_->Create(file.c_str());
    host_.initializeBehaviours(this, container, element);
}

// 0x10001190: unreachable in riwc ([W-ser], doc 8.4), with its unwind funclets 0x10010c38 and 0x10010c3e: only
// CWorld::serialize 0x1000fea0 builds it, and CMC_Scene::serializeEx 0x1009e850 runs only on a binary scene load
// (application.bin, which riwc does not ship and no riwc script writes). no element and +0x48 never
// written: the first method call goes through an unset ISekai*. here sekai_ stays null, so that call faults
CMC_World::CMC_World(Host& host, Container* container, FromArchive) : host_(host) {
    host_.objectCtor(this, container, nullptr, 0x2713);
    host_.messageBox("CMC_World::CMC_World( CMS_Scene )", "Test");  // 0x1001e01c, 0x1001e040
}

// 0x10001210: every World's destruction drops the shared runner (vcall 0 with 1, then DAT_1001e490 = 0), then the
// ISekai, every record still in the array (unlinked ones leaked earlier), the camera, the link array, the base
CMC_World::~CMC_World() {
    WorldRunner::destroyInstance();
    if (sekai_ != nullptr) {
        delete sekai_;
    }
    for (int i = 0; i < linkCount_; i++) {
        if (links_[i] != nullptr) delete links_[i];
    }
    linkCount_ = 0;
    // cam_'s dtor 0x1000f8b0 runs as a member; the link array's part of 0x10003860 inlined here
    if (linkCap_ != 0 && links_ != nullptr) delete[] links_;
    links_ = nullptr;
    host_.objectDtor(this);
}

// 0x10001170: the scalar deleting dtor, vtable slot 0
CMC_World* CMC_World::deletingDtor(CMC_World* self, uint8_t flags) {
    if ((flags & 1) != 0) {
        delete self;
        return self;
    }
    self->~CMC_World();
    return self;
}

// 0x100012f0, vtable +0x5c: a new 0x10 array {ONINIT 0x1001e05c, ONDONE 0x1001e054, ONSIGNAL 0x1001e048, NULL}. the
// null-new branches are dead with the CRT's new; the list is what the engine's behaviour lookup gets
std::vector<std::string> CMC_World::getBehavioursList() { return {"ONINIT", "ONDONE", "ONSIGNAL"}; }

// 0x100038d0, vtable +0x60: jmp 0x100014f0
WorldRunner* CMC_World::getRunner() { return WorldRunner::getOrCreate(host_); }

// 0x10002730, vtable +0x2c: xor al,al; ret. BlooMoo's own slot is its doneFirst 0x100040c0
bool CMC_World::doneFirst() const { return false; }

// 0x10001570: ADDOBJECT. unreachable in riwc: only called from case 4 0x1000cc20, which no script name reaches
// ([W3] only from 1000cc20(X))
void CMC_World::addObject(ulong id, float x, float y, float z, float r1, float r2, float r3, float mass, float rigid,
                          float maxSpeed) {
    sekai_->AddObject(id, 0xf0000);
    sekai_->SetPosition(id, flipX(x), flipY(y), z);
    sekai_->SetRadius(id, r1, r2, r3);
    sekai_->SetMass(id, mass);
    sekai_->SetRigid(id, rigid);
    sekai_->SetMaxSpeed(id, maxSpeed);
}

// 0x10001eb0: SETOBJECTPROPERTIES. unreachable in riwc: only from case 5 0x1000d070 ([W3] only from 1000d070(X)).
// it flips the caller's position floats in place before the call
void CMC_World::setObjectProperties(ulong id, uint32_t, float* x, float* y, float* z, float* r1, float* r2, float* r3,
                                    float* mass, float* rigid, float* maxSpeed) {
    if (x != nullptr && y != nullptr && z != nullptr) {
        *y = flipY(*y);
        const float sx = *x;
        *x = flipX(sx);
        sekai_->SetPosition(id, flipX(sx), *y, *z);
    }
    if (r1 != nullptr && r2 != nullptr && r3 != nullptr) sekai_->SetRadius(id, *r1, *r2, *r3);
    if (mass != nullptr) sekai_->SetMass(id, *mass);
    if (rigid != nullptr) sekai_->SetRigid(id, *rigid);
    if (maxSpeed != nullptr) sekai_->SetMaxSpeed(id, *maxSpeed);
}

// 0x10001600: MOVEOBJECTS, the only physics step and the only place World raises signals. the locals mirror the dll's
// stack slots, which carry over from one record to the next: x is also GetSpeed's out (0x10001afd), so a GetSpeed that
// fails without writing compares that record's x (already moved to screen space when flags bit0 is set); the IsAtGoal
// state and the collision byte keep the last record's value when Sekai does not write them. World leaves them unset
// before the first write; here they start at 0
float CMC_World::moveObjects() {
    // [esp+0x34] (local_34) is World's own stack slot, never set before the call: ISekai::MoveObjects 0x1000acc0
    // writes it only when the timer's seconds are neither 0 nor unordered, so before START and after STOP the dt
    // handed back (to MOVEOBJECTS' Double and the return) is whatever the stack held. that read does not crash, so
    // it is no strict stop (riwc's ARCADE reaches it on its first pass, before WPATH^START). the port cannot give the
    // stack's leftover: the slot starts at 0, so an unwritten dt is 0
    float dt = 0;
    sekai_->MoveObjects(&dt);
    if (linkCount_ == 0) return dt;  // 0x10001637: no links, the camera is not updated
    std::string sig;                 // the CXString at [esp+0x3c], reused by the collision loop
    float x = 0, y = 0, z = 0;
    ulong goal = 0;
    bool hit = false;
    // 0x1000169a: the ref object, hresult unchecked; the third argument pushed is the dt slot, never read
    sekai_->GetPosition(cam_.refId, &x, &y, &z);
    cam_.update(x, y, dt);
    for (int i = 0; i < linkCount_; i++) {  // count reread every pass (0x10001c7d)
        LinkRecord* rec = links_[i];
        if (rec->paused != 0) continue;                       // 0x100016d2
        if (sekai_->GetPosition(rec->id, &x, &y, &z) < 0) continue;  // 0x100016f3
        GraphicsObject* gfx = rec->gfx;
        if ((rec->flags & 1) == 1) {
            // 0x1000170e..0x10001728: both stored as floats, then _ftol of y first (0x1000173a), x (0x10001744)
            x = wn::f(wn::fadd(cam_.offX, x));
            y = wn::f(wn::fsub(cam_.offY, y));
            gfx->invalidate();
            const int iy = worldFtol(y);
            const int ix = worldFtol(x);
            gfx->setPosition(ix, iy);
            gfx->invalidate();
        }
        if ((rec->flags & 2) == 0) continue;  // 0x1000175d
        sekai_->IsAtGoal(rec->id, &goal);     // 0x10001773, hresult unchecked
        if (goal == 1) {
            recordTarget(rec)->onSignal(kSignalAtGoal);
        } else if (goal == 2) {
            recordTarget(rec)->onSignal(kSignalNoPath);
        }
        if (sekai_->GetCollision(rec->id, &hit) < 0) continue;  // 0x100018ce: skips the speed step too
        if (!hit) {
            recordTarget(rec)->onSignal(kSignalNoColl);
        } else {
            IVectorUL* all = nullptr;
            sekai_->GetAllCollisions(rec->id, &all);  // 0x100018ec, its hresult unchecked
            // the count read once (0x100018f6); the vector's array pointer read again for each element (0x10001910 /
            // 0x10001914): a handler below that runs MOVEOBJECTS again (riwc TUNEL's BEH_SOFAHIT -> BEH_SOFARESTART ->
            // BEH_ELAPSE) leaves this object's new collisions in it
            for (int k = all->count - 1; k >= 0; k--) {
                sig = kSignalPrefix;                     // CXString::operator= 0x10010152
                sig += std::to_string((int)all->data[k]);  // CXString::operator+=(int) 0x1001014c
                recordTarget(rec)->onSignal(sig);
            }
            recordTarget(rec)->onSignal(kSignalAny);
        }
        sekai_->GetSpeed(rec->id, &x);  // 0x10001b06, hresult unchecked, out into the x slot
        // 0x10001b10: fcomp, test ah 0x40: equal or unordered skips all of it, the store too
        if (x == rec->lastSpeed || x != x || rec->lastSpeed != rec->lastSpeed) continue;
        if (x == 0.0f) {  // 0x10001b22, -0.0 is 0.0
            recordTarget(rec)->onSignal(kSignalFinished);
        } else if (rec->lastSpeed == 0.0f) {  // 0x10001bc3
            recordTarget(rec)->onSignal(kSignalStarted);
        }
        rec->lastSpeed = x;  // 0x10001c72
    }
    return dt;
}

// 0x10001fc0: SETGRAVITY
void CMC_World::setGravity(float x, float y, float z) { sekai_->SetGravity(x, y, z); }

// 0x10002010: START (a tail jmp through the iat)
void CMC_World::start() { sekai_->Start(); }

// 0x10002020: STOP
void CMC_World::stop() { sekai_->Stop(); }

// 0x10002050: GETPOSITIONX. the out x lands in the id's own slot; on failure 0, else _ftol(+0xe8 + x) unrounded
// (0x10002080 fld, fadd, 0x1000208a _ftol)
int CMC_World::getPositionX(ulong id) {
    float x, y, z;
    if (sekai_->GetPosition(id, &x, &y, &z) < 0) return 0;
    return worldFtol(wn::fadd(cam_.offX, x));
}

// 0x100020d0: GETPOSITIONY, _ftol(+0xec - y) (0x10002100, 0x1000210a)
int CMC_World::getPositionY(ulong id) {
    float x, y, z;
    if (sekai_->GetPosition(id, &x, &y, &z) < 0) return 0;
    return worldFtol(wn::fsub(cam_.offY, y));
}

// 0x10002140: GETPOSITIONZ, _ftol(z) (0x10002170)
int CMC_World::getPositionZ(ulong id) {
    float x, y, z;
    if (sekai_->GetPosition(id, &x, &y, &z) < 0) return 0;
    return worldFtol(z);
}

// 0x100021a0: SETOBJECTFORCE and SETFORCE. unreachable in riwc: only from 0x1000d500 ([W3] only from 1000d500(X))
void CMC_World::setForce(ulong id, float x, float y, float z) { sekai_->SetForce(id, x, y, z); }

// 0x100021e0: GETANGLE, 0.0 (0x1001286c) on failure. the body ends at 0x10002205 (rea listing)
float CMC_World::getAngle(ulong id) {
    float a;
    if (sekai_->GetAngle(id, &a) < 0) return 0.0f;
    return a;
}

// 0x10002270: SETPOSITIONCOORD. unreachable in riwc: only from case 0xc 0x1000d750 ([W3] only from 1000d750(X)).
// axis 0 sets x = v - 400, axis 1 y = 300 - v, any other axis writes the position back unchanged
void CMC_World::setPositionCoord(ulong id, int axis, float v) {
    float x, y, z;
    if (sekai_->GetPosition(id, &x, &y, &z) < 0) return;
    if (axis == 0) {
        x = flipX(v);
    } else if (axis == 1) {
        y = flipY(v);
    }
    sekai_->SetPosition(id, x, y, z);
}

// 0x10002330: SETANGLE. unreachable in riwc: only from 0x1000d920 ([W3] only from 1000d920(X))
void CMC_World::setAngle(ulong id, float a) { sekai_->SetAngle(id, a); }

// 0x10002380: ROTATE. unreachable in riwc: only from 0x1000da10 ([W3] only from 1000da10(X))
void CMC_World::rotate(ulong id, int axis, float a) { sekai_->Rotate(id, axis, a); }

// 0x10002430: SETSPEED. unreachable in riwc: only from 0x1000dad0 ([W3] only from 1000dad0(X))
void CMC_World::setSpeed(ulong id, float v) { sekai_->SetSpeed(id, v); }

// 0x10002450: GETCOLLISION(id). unreachable in riwc: only from 0x1000db20 ([W3] only from 1000db20(X)).
// the out bool is the id slot's low byte, so a failing call that writes nothing returns false anyway (the mask)
bool CMC_World::getCollision(ulong id) {
    bool hit = (id & 0xff) != 0;
    const HRESULT r = sekai_->GetCollision(id, &hit);
    return r < 0 ? false : hit;
}

// 0x10002480: GETCOLLISION(id, other). unreachable in riwc: only from 0x1000db20 ([W3] only from 1000db20(X))
bool CMC_World::getCollision(ulong id, ulong other) {
    bool hit = (other & 0xff) != 0;
    const HRESULT r = sekai_->GetCollision(id, other, &hit);
    return r < 0 ? false : hit;
}

// 0x10002520: SETDISPERSION. unreachable in riwc: only from 0x1000dba0 ([W3] only from 1000dba0(X))
void CMC_World::setDispersion(ulong id, float d) { sekai_->SetDispersion(id, d); }

// 0x10002540: ENABLEMESH. unreachable in riwc: only from 0x1000dbf0 ([W3] only from 1000dbf0(X))
void CMC_World::enableMesh(ulong id, bool on) { sekai_->EnableMesh(id, on); }

// 0x10002560: COLLIDEMESH. unreachable in riwc: only from 0x1000dc40 ([W3] only from 1000dc40(X))
void CMC_World::collideMesh(ulong id, bool on) { sekai_->CollideMesh(id, on); }

// 0x100025b0: ISMESHENABLED, hresult ignored, the out byte starts 0. unreachable in riwc: only from 0x1000dc90
// ([W3] only from 1000dc90(X))
bool CMC_World::isMeshEnabled(ulong id) {
    bool on = false;
    sekai_->IsMeshEnabled(id, &on);
    return on;
}

// 0x100025f0: ISMESHCOLLIDING, the same. unreachable in riwc: only from 0x1000dcd0 ([W3] only from 1000dcd0(X))
bool CMC_World::isMeshColliding(ulong id) {
    bool on = false;
    sekai_->IsMeshColliding(id, &on);
    return on;
}

// 0x10002680: SETVELOCITY
void CMC_World::setVelocity(ulong id, float x, float y, float z, bool flag) { sekai_->SetVelocity(id, x, y, z, flag); }

// 0x100026b0: FOLLOW with the camera offsets: x - [+0xe8], [+0xec] - y. unreachable in riwc: only from 0x1000dda0
// ([W3] only from 1000dda0(X)). the out float is returned unset when Sekai does not write it
float CMC_World::follow(ulong id, float x, float y, float a, float b, float c, float d) {
    float out = 0;
    sekai_->Follow(id, wn::f(wn::fsub(x, cam_.offX)), wn::f(wn::fsub(cam_.offY, y)), a, b, c, d, &out);
    return out;
}

// 0x10002790: SETLIMIT(x1,y1,z1,x2,y2,z2) -> SetLimit(x1-400, 300-y2, z1, x2-400, 300-y1, z2): the y bounds swap
void CMC_World::setLimit(ulong id, float x1, float y1, float z1, float x2, float y2, float z2) {
    sekai_->SetLimit(id, flipX(x1), flipY(y2), z1, flipX(x2), flipY(y1), z2);
}

// 0x10002810: GETSPEED, hresult ignored; the out float is unset on a failing call that does not write it
float CMC_World::getSpeed(ulong id) {
    float v = 0;
    sekai_->GetSpeed(id, &v);
    return v;
}

// 0x10002850: SETCOLLISIONTYPE. unreachable in riwc: only from 0x1000e2f0 ([W3] only from 1000e2f0(X))
void CMC_World::setCollisionType(ulong id, ulong type) { sekai_->SetCollisionType(id, type); }

// 0x10002880: SETMAXSPEED. unreachable in riwc: only from 0x1000e410 ([W3] only from 1000e410(X))
void CMC_World::setMaxSpeed(ulong id, float v) { sekai_->SetMaxSpeed(id, v); }

// 0x10002970: ADDMESHWAYPOINT(id, x, y, z), flipped. unreachable in riwc: only from 0x1000e4c0
// ([W3] only from 1000e4c0(X))
void CMC_World::addMeshWayPoint(ulong id, float x, float y, float z) {
    sekai_->AddMeshWayPoint(id, flipX(x), flipY(y), z);
}

// 0x100029b0: ADDMESHWAYPOINT(id). unreachable in riwc: only from 0x1000e4c0 ([W3] only from 1000e4c0(X))
void CMC_World::addMeshWayPoint(ulong id) { sekai_->AddMeshWayPoint(id); }

// 0x100029d0: LINK appends {gfx, id, flags, obj, lastSpeed 0, paused 0}. the array starts at 10 and doubles when full
// (cap == count) or one short of full (cap == count + 1); the copy moves count pointers
void CMC_World::link(ulong id, GraphicsObject* gfx, SignalTarget* obj, uint32_t flags) {
    LinkRecord* rec = new LinkRecord;
    rec->id = id;
    rec->gfx = gfx;
    rec->lastSpeed = 0;
    rec->paused = 0;
    rec->obj = obj;
    rec->flags = flags;
    const int32_t cap = linkCap_;
    if (cap == linkCount_ || cap == linkCount_ + 1) {
        if (cap == 0) {
            links_ = new LinkRecord*[10];
            linkCap_ = 10;
        } else if (cap <= cap * 2) {
            LinkRecord** grown = new LinkRecord*[cap * 2];
            for (int i = 0; i < linkCount_; i++) grown[i] = links_[i];
            delete[] links_;
            links_ = grown;
            linkCap_ = cap * 2;
        }
    }
    links_[linkCount_] = rec;
    linkCount_++;
}

// 0x10002b10: UNLINK drops the first record with the id from the array and never frees it (a leak)
void CMC_World::unlink(int id) {
    int i = 0;
    if (linkCount_ <= 0) return;
    while ((int)links_[i]->id != id) {
        i++;
        if (linkCount_ <= i) return;
    }
    if (i <= linkCount_) {
        for (int k = i; k < linkCount_ - 1; k++) links_[k] = links_[k + 1];
        linkCount_--;
    }
}

// 0x10002b70: PAUSELINK on the first record with the id: with a second parameter flags ^= 2 (signals toggled, not
// paused), else paused = 1. unreachable in riwc: only from 0x1000e800 ([W3] only from 1000e800(X))
void CMC_World::pauseLink(int id, bool flagsMode) {
    int i = 0;
    if (linkCount_ <= 0) return;
    while ((int)links_[i]->id != id) {
        i++;
        if (linkCount_ <= i) return;
    }
    LinkRecord* rec = links_[i];
    if (flagsMode) {
        rec->flags ^= 2;
        return;
    }
    rec->paused = 1;
}

// 0x10002c20: RESUMELINK: flags |= 2 with a second parameter, else paused = 0. unreachable in riwc: only from
// 0x1000e850 ([W3] only from 1000e850(X))
void CMC_World::resumeLink(int id, bool flagsMode) {
    int i = 0;
    if (linkCount_ <= 0) return;
    while ((int)links_[i]->id != id) {
        i++;
        if (linkCount_ <= i) return;
    }
    LinkRecord* rec = links_[i];
    if (flagsMode) {
        rec->flags |= 2;
        return;
    }
    rec->paused = 0;
}

// 0x10002cb0: SETMASS. unreachable in riwc: only from 0x1000e670 ([W3] only from 1000e670(X))
void CMC_World::setMass(ulong id, float m) { sekai_->SetMass(id, m); }

// 0x10002cd0: LOAD(file), the CXString's buffer (+0xc)
void CMC_World::load(const std::string& file) { sekai_->Load(file.c_str()); }

// 0x10002d50: REMOVEOBJECT drops the first record with the id (not freed, like UNLINK), then RemoveObject either way
void CMC_World::removeObject(ulong id) {
    int i = 0;
    if (linkCount_ > 0) {
        while (links_[i]->id != id) {
            i++;
            if (linkCount_ <= i) {
                sekai_->RemoveObject(id);
                return;
            }
        }
        if (i <= linkCount_) {
            for (int k = i; k < linkCount_ - 1; k++) links_[k] = links_[k + 1];
            linkCount_--;
        }
    }
    sekai_->RemoveObject(id);
}

// 0x10002dc0: FOLLOWPATH, the out float returned (unset if Sekai does not write it)
float CMC_World::followPath(ulong id, float a, float b, float c) {
    float out = 0;
    sekai_->FollowPath(id, a, b, c, &out);
    return out;
}

// 0x10002e40: GOTOPATH. unreachable in riwc: only from 0x1000df30 ([W3] only from 1000df30(X))
float CMC_World::gotoPath(ulong id, float a) {
    float out = 0;
    sekai_->GotoPath(id, a, &out);
    return out;
}

// 0x10002ea0: FINDPATH, rel takes the camera offsets, else the plain flip
void CMC_World::findPath(ulong id, ulong target, float x, float y, float z, bool flag, bool rel) {
    float sx, sy;
    if (!rel) {
        sy = flipY(y);
        sx = flipX(x);
    } else {
        sy = wn::f(wn::fsub(cam_.offY, y));
        sx = wn::f(wn::fsub(x, cam_.offX));
    }
    sekai_->FindPath(id, target, sx, sy, z, flag);
}

// 0x10002f70: USEFF. unreachable in riwc: only from 0x1000eac0 ([W3] only from 1000eac0(X))
void CMC_World::useFF(bool on) { sekai_->UseFF(on); }

// 0x10002f90: SETALWAYSACTIVE. unreachable in riwc: only from 0x1000e950 ([W3] only from 1000e950(X))
void CMC_World::setAlwaysActive(ulong id, bool on) { sekai_->SetAlwaysActive(id, on); }

// 0x10002fc0: SETACTIVE(id, a, b)
void CMC_World::setActive(ulong id, bool a, bool b) { sekai_->SetActive(id, a, b); }

// 0x10002ff0: SETACTIVE(id, path, on)
void CMC_World::setActivePath(ulong id, ulong path, bool on) { sekai_->SetActivePath(id, path, on); }

// 0x10003020: SETPOSITION, rel takes the camera offsets, else the plain flip
void CMC_World::setPosition(ulong id, float x, float y, float z, bool rel) {
    float sx, sy;
    if (!rel) {
        sy = flipY(y);
        sx = flipX(x);
    } else {
        sy = wn::f(wn::fsub(cam_.offY, y));
        sx = wn::f(wn::fsub(x, cam_.offX));
    }
    sekai_->SetPosition(id, sx, sy, z);
}

// 0x10003090: GETMOVEDISTANCE
float CMC_World::getMoveDistance(ulong id) {
    float d = 0;
    sekai_->GetMoveDistance(id, &d);
    return d;
}

// 0x100030d0: SETBODYPROPERTIES. unreachable in riwc: only from 0x1000ed80 ([W3] only from 1000ed80(X))
void CMC_World::setBodyProperties(ulong id, float a, float b, float c, float d) {
    sekai_->SetBodyProperties(id, a, b, c, d);
}

// 0x10003110: SETBODYDYNAMICS
void CMC_World::setBodyDynamics(ulong id, float a, float b, float c, float d, float e) {
    sekai_->SetBodyDynamics(id, a, b, c, d, e);
}

// 0x10003150: ADDFORCE(id, x, y, z), no transform
void CMC_World::addForce(ulong id, float x, float y, float z) { sekai_->AddForce(id, x, y, z); }

// 0x10003170: ADDFORCE with a point, no transform
void CMC_World::addForceAt(ulong id, float fx, float fy, float fz, float px, float py, float pz) {
    sekai_->AddForceAt(id, fx, fy, fz, px, py, pz);
}

// 0x100031c0: ADDBODY, no transform
void CMC_World::addBody(ulong id, float a, float b, float c, float d, float e, float f, int g, int h, float i, float j,
                        float k) {
    sekai_->AddBody(id, a, b, c, d, e, f, g, h, i, j, k);
}

// 0x10003370: GETROTATIONZ, 0.0 on failure
float CMC_World::getRotationZ(ulong id) {
    float r;
    if (sekai_->GetRotationZ(id, &r) < 0) return 0.0f;
    return r;
}

// 0x100033a0: SETGRAVITYCENTER
void CMC_World::setGravityCenter(ulong id, bool on) { sekai_->SetGravityCenter(id, on); }

// 0x100033c0: SETG, the double goes through untouched
void CMC_World::setG(ulong id, double g) { sekai_->SetG(id, g); }

// 0x100033e0: JOIN: the anchor flipped, the two limits times 0.017453292f (0x10012abc, fmul then fstp dword)
void CMC_World::join(ulong a, ulong b, float x, float y, float e, float f, float lo, float hi, float i, float j,
                     float k) {
    const double rad = 0.017453292f;
    sekai_->Join(a, b, flipX(x), flipY(y), e, f, wn::f(wn::fmul(lo, rad)), wn::f(wn::fmul(hi, rad)), i, j, k);
}

// 0x10003510: GETMOVEDISTANCE's vector
void CMC_World::getMoveVector(ulong id, float* x, float* y, float* z) { sekai_->GetMoveVector(id, x, y, z); }

// 0x10003530: BREAK. unreachable in riwc: only from 0x1000f260 ([W3] only from 1000f260(X))
void CMC_World::breakJoint(ulong id) { sekai_->Break(id); }

// 0x10003550: ZEROALL. unreachable in riwc: only from 0x1000f290 ([W3] only from 1000f290(X))
void CMC_World::zeroAll(ulong id) { sekai_->ZeroAll(id); }

// 0x10003570: MOVETO, no transform. unreachable in riwc: only from 0x1000f340 ([W3] only from 1000f340(X))
float CMC_World::moveTo(ulong id, float a, float b, float c, float d, float e) {
    float out = 0;
    sekai_->MoveTo(id, a, b, c, d, e, &out);
    return out;
}

// 0x10003610: MOVETOPATH. unreachable in riwc: only from 0x1000f410 ([W3] only from 1000f410(X))
float CMC_World::moveToPath(ulong id, float a, float b) {
    float out = 0;
    sekai_->MoveToPath(id, a, b, &out);
    return out;
}

// 0x10003640: ADDTOPATH, no transform. unreachable in riwc: only from 0x1000f2c0 ([W3] only from 1000f2c0(X))
void CMC_World::addToPath(ulong id, float x, float y, float z) { sekai_->AddToPath(id, x, y, z); }

// 0x10003660: SETREFOBJECT, +0x10c
void CMC_World::setRefObject(uint32_t id) { cam_.refId = id; }

// 0x10003670: GETBKGPOSX, +0xf8
float CMC_World::getBkgPosX() const { return cam_.bkgX; }

// 0x10003680: GETBKGPOSY, +0xfc
float CMC_World::getBkgPosY() const { return cam_.bkgY; }

// 0x10003690: SETMOVEFLAGS -> the camera's 0x1000fa50
void CMC_World::setMoveFlags(uint32_t flags) { cam_.setFlags(flags); }

// 0x100036a0: SETBKGSIZE -> the camera's 0x1000fa60
void CMC_World::setBkgSize(float minX, float maxX, float minY, float maxY) { cam_.setBkgSize(minX, maxX, minY, maxY); }

// 0x100036c0: ADDWAYPOINT, flipped. unreachable in riwc: only from 0x1000f5f0 ([W3] only from 1000f5f0(X))
void CMC_World::addWayPoint(ulong id, float x, float y, float z) { sekai_->AddWayPoint(id, flipX(x), flipY(y), z); }

// 0x10003700: REMOVEWAYPOINT and REMOVEROUTE. unreachable in riwc: only from 0x1000f6e0 ([W3] only from 1000f6e0(X))
void CMC_World::removeWayPoint(ulong id, ulong n) { sekai_->RemoveWayPoint(id, n); }

// 0x10003720: FOLLOWROUTE. unreachable in riwc: only from 0x1000f720 ([W3] only from 1000f720(X))
float CMC_World::followRoute(ulong id, float a, float b) {
    float out = 0;
    sekai_->FollowRoute(id, a, b, &out);
    return out;
}

// 0x10003750: ADDGRAVITYEX
void CMC_World::addGravityEx(ulong id, ulong other, bool on) { sekai_->AddGravityEx(id, other, on); }

// 0x10003770: JOIN2, no transform. unreachable in riwc: only from 0x1000f080 ([W3] only from 1000f080(X))
void CMC_World::join2(ulong a, ulong b, float c, float d, float e, float f, float g, float h, float i, float j,
                      float k) {
    sekai_->Join2(a, b, c, d, e, f, g, h, i, j, k);
}

// 0x100037c0: JOINTSTEER. unreachable in riwc: only from 0x1000f1c0 ([W3] only from 1000f1c0(X))
void CMC_World::jointSteer(ulong id, float v) { sekai_->JointSteer(id, v); }

// 0x100037e0: JOINTSPEED. unreachable in riwc: only from 0x1000f210 ([W3] only from 1000f210(X))
void CMC_World::jointSpeed(ulong id, float v) { sekai_->JointSpeed(id, v); }

// 0x10003800: GETROTATIONY, 0.0 on failure. unreachable in riwc: only from 0x1000ed00 ([W3] only from 1000ed00(X))
float CMC_World::getRotationY(ulong id) {
    float r;
    if (sekai_->GetRotationY(id, &r) < 0) return 0.0f;
    return r;
}

// 0x10003830: GETROTATIONX, 0.0 on failure. unreachable in riwc: only from 0x1000ecc0 ([W3] only from 1000ecc0(X))
float CMC_World::getRotationX(ulong id) {
    float r;
    if (sekai_->GetRotationX(id, &r) < 0) return 0.0f;
    return r;
}

// 0x10003860: the link array's dtor, vptr 0x10012810, frees the items when cap != 0. reached (eh only) in riwc: only
// from the unwind funclet 0x10010c58 of the inline CMC_World copy ([W-eh] 10003860<10010c58<vt:10013900<...); the
// real dtor 0x10001210 inlines it. crash path only (doc 8.4): no c++ exception can cross those frames (no throwers
// imported, xp's operator new returns NULL), so it runs only while a hardware fault unwinds a crashing process
void CMC_World::LinkArray::dtor(int32_t cap, LinkRecord**& items) {
    if (cap != 0 && items != nullptr) {
        delete[] items;
        items = nullptr;
    }
}

// 0x10003880: the link array's deleting dtor, slot 0 of 0x10012810. the object is part of CMC_World, so only the items
// go; `del` is the flag that would free the 0x10 object itself
void CMC_World::LinkArray::deletingDtor(int32_t cap, LinkRecord**& items, bool) { dtor(cap, items); }

// 0x100038c0: a record's signal target, rec + 0xc
SignalTarget* CMC_World::recordTarget(const LinkRecord* rec) { return rec->obj; }

}  // namespace bloomoo::riwc::world
