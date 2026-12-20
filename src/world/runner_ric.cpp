// ric's World.dll runner where it differs from riwc's (runner.cpp): the method table prepareMthHashSet 0x10007710,
// the dispatcher 0x10006fb0, SETACTIVE 0x1000dfb0 and JOIN 0x1000e500. read with rea ghidra
// (decompiles and listings). every other case of ric's jump table 0x100075e4 is a handler
// whose body equals riwc's (pairs_rwo_wwo.tsv; the census paired SETMAXSPEED 0x1000d7e0 and SETMASS 0x1000dc10 with
// each other's riwc twin, the bodies are riwc's 0x1000e410 and 0x1000e670 with the same helper calls, 0x10002880 and
// 0x10002cb0), so they are riwc's handlers through caseRiwc
#include "world/world_ric.h"
#include "world/wnum.h"

namespace bloomoo::riwc::world {

namespace {

float fparam(WorldRunner& r, Params& p, int i) { return wn::f(r.host().getParameterDouble(p, i)); }
int iparam(WorldRunner& r, Params& p, int i) { return r.host().getParameterInteger(p, i); }
bool bparam(WorldRunner& r, Params& p, int i) { return r.host().getParameterBool(p, i); }

// 0x1000dfb0: SETACTIVE. the id first (vt 0x3c). count 3: parameter 1 of type 1 (CMC_Object::getType) gives
// SetActivePath(id, int, bool) (0x10002ff0), any other SetActive(id, b1, b2) (0x10002fc0); then, unlike riwc's
// 0x1000e9a0, it does not return: the listing jumps from 0x1000e017 / falls from 0x1000e046 to 0x1000e04b, where a count
// of 2 gives SetActive(id, b1, true) and every other count, 3 included, SetActive(id, true, true) (0x1000e067 push 1;
// push 1). reached in ric: 27 three-argument WPATH^SETACTIVE(9000, n, b) calls (Arcade, Bialo, Jaga, Olbrzym, Piwnica,
// Podwieczorek3, Trol) and the two-argument ones of Cat and Miotly
Result hSetActiveRic(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int id = iparam(r, p, 0);
    if (p.count() == 3) {
        if (p.typeAt(1) == 1) {
            const int path = iparam(r, p, 1);
            const bool on = bparam(r, p, 2);
            w->setActivePath(id, path, on);
        } else {
            const bool a = bparam(r, p, 1);
            const bool b = bparam(r, p, 2);
            w->setActive(id, a, b);
        }
    }
    bool a;
    if (p.count() == 2) {
        a = bparam(r, p, 1);
    } else {
        a = true;
    }
    w->setActive(id, a, true);
    return std::nullopt;
}

// 0x1000e500: JOIN(id1, id2, x, y, e, f[, lo, hi]). parameters 0..5 read first whatever the count (0, 1 vt 0x3c; 2..5
// vt 0x38); a count of 6 gives lo -90.0f and hi 90.0f (0xc2b40000, 0x42b40000), any other count reads 6 and 7 (no
// 11-argument form, no return for odd counts as riwc's 0x1000eee0 has). then the link helper 0x100033e0 with
// (id1, id2, p2, p3, p4, p5, lo, hi). reached in ric: Miotly's WORLD^JOIN x8, all with 8 arguments
Result hJoinRic(WorldRunner& r, CMC_World* w, Container*, Params& p) {
    const int a = iparam(r, p, 0);
    const int b = iparam(r, p, 1);
    const float x = fparam(r, p, 2), y = fparam(r, p, 3), e = fparam(r, p, 4), f = fparam(r, p, 5);
    float lo, hi;
    if (p.count() == 6) {
        hi = 90.0f;
        lo = -90.0f;
    } else {
        lo = fparam(r, p, 6);
        hi = fparam(r, p, 7);
    }
    w->joinRic(a, b, x, y, e, f, lo, hi);
    return std::nullopt;
}

// 0x10006fb0's jump table 0x100075e4, ids 1..0x49: riwc's cases but SETACTIVE and JOIN; ids 0x3a..0x3f go to the
// default as in riwc. no cases 0x50..0x55 (ric's table ends at 0x49)
Handler caseRic(int id) {
    switch (id) {
    case 0x1e: return hSetActiveRic;
    case 0x34: return hJoinRic;
    default: return id <= 0x49 ? caseRiwc(id) : nullptr;
    }
}

// 0x10007710: CMC_Runner::prepareMthHashSet, then 67 puts in this order: riwc's 73 without GETROTATIONX (0x54),
// GETROTATIONY (0x55), ADDGRAVITYEX (0x50), JOIN2 (0x51), JOINTSTEER (0x52) and JOINTSPEED (0x53). ids from the
// listing (the push before each CInteger ctor call 0x1000f984), names from the decompile, in the same order
const std::pair<const char*, int> kPutsRic[] = {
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
    {"GETROTATIONZ", 0x30},     {"SETFORCE", 0x31},       {"SETGRAVITYCENTER", 0x32}, {"SETG", 0x33},
    {"JOIN", 0x34},             {"BREAK", 0x35},          {"ZEROALL", 0x36},        {"MOVETO", 0x37},
    {"MOVETOPATH", 0x38},       {"ADDTOPATH", 0x39},      {"SETREFOBJECT", 0x41},   {"SETMOVEFLAGS", 0x44},
    {"GETBKGPOSX", 0x42},       {"GETBKGPOSY", 0x43},     {"SETBKGSIZE", 0x45},     {"ADDWAYPOINT", 0x46},
    {"REMOVEWAYPOINT", 0x47},   {"REMOVEROUTE", 0x48},    {"FOLLOWROUTE", 0x49},
};

}  // namespace

const Variant& variantRic() {
    static const Variant v{kPutsRic, (int)(sizeof(kPutsRic) / sizeof(kPutsRic[0])), 0x49, caseRic};
    return v;
}

}  // namespace bloomoo::riwc::world
