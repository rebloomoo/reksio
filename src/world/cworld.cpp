// CWorld and the plugin exports of RiWC's World.dll, rea decompiles. BlooMooDLL loads the dll per scene from DLLS=WORLD
// (CMC_DLLExModuleInterface 0x10066e00), calls create, then reaches CWorld::resolve through CMC_Scene::resolveEx
// 0x1009e7f0 for every TYPE it does not know
#include "world/cworld.h"

#include "world/world.h"

namespace bloomoo::riwc::world {

namespace {
CWorld* g_world = nullptr;  // DAT_1001e498
int g_attached = 0;         // DAT_1001e49c, _CRT_INIT's process attach count
}  // namespace

// 0x1000fab0: the type list is a new 8-byte array {new CXString("WORLD") 0x1001e47c, NULL}. with a failed new of the
// CXString the array is {NULL, NULL}; the crt's new does not fail here
CWorld::CWorld(Host& host, Container* container) : host_(&host), container_(container) {
    types_ = new std::vector<std::string>{"WORLD"};
}

// 0x10010000: copy ctor, shares the list. unreachable in riwc: an export nothing references ([W1] export only)
CWorld::CWorld(const CWorld& other) : host_(other.host_), types_(other.types_), container_(other.container_) {}

// 0x10010030: operator=, shares the list. unreachable in riwc: an export nothing references ([W1] export only)
CWorld& CWorld::operator=(const CWorld& other) {
    types_ = other.types_;
    container_ = other.container_;
    host_ = other.host_;
    return *this;
}

// 0x1000fba0: each listed CXString through its deleting dtor, then the array
CWorld::~CWorld() {
    if (types_ != nullptr) {
        delete types_;
        types_ = nullptr;
    }
}

// 0x1000fbf0: +4. unreachable in riwc ([W-und], doc 8.4): slot +0 of 0x10013828. the only holder of a plugin
// interface is scene+0x108, and every reader of it calls only vt+8 (resolveEx) or vt+0xc (serializeEx)
const std::vector<std::string>* CWorld::getImplementedTypes() const { return types_; }

// 0x1000fc00: walks the list until a NULL entry, CXString::equals against a copy of the argument for each, true on the
// first equal one. unreachable in riwc ([W-und], doc 8.4): slot +4 of 0x10013828, and no reader of scene+0x108
// calls vt+4
bool CWorld::isSupported(std::string type) const {
    for (const std::string& t : *types_) {
        const std::string copy = type;
        if (t == copy) return true;
    }
    return false;
}

// 0x1000fcf0: property TYPE (0x1001e484) equal to WORLD (0x1001e47c, CXString::equals) builds a CMC_World (new 0x110,
// ctor 0x10001000), else NULL. ghidra removed blocks 0x1000fd84 and 0x1000fe1d: the null char* branches of the two
// inline CXString(const char*) ctors on constants
CMC_World* CWorld::resolve(Container* container, Element* element) {
    const std::string type = host_->getPropertyValue(element, "TYPE");
    if (type == std::string("WORLD")) {
        return new CMC_World(*host_, container, element);
    }
    return nullptr;
}

// 0x1000fea0: id 0x2713 builds a CMC_World from the archive ctor 0x10001190 with CWorld's own container (+8); any
// other id NULL. the archive itself is not read. unreachable in riwc ([W-ser], doc 8.4): CMC_Scene::serializeEx
// 0x1009e850 runs only on a binary scene load from application.bin; riwc ships no .bin and no script calls
// APPLICATION^STOREBINARY
CMC_World* CWorld::serialize(int id, void*) {
    if (id == 0x2713) return new CMC_World(*host_, container_, CMC_World::FromArchive{});
    return nullptr;
}

// 0x1000ff20: one CWorld per process; a second create keeps the first
void create(Host& host, Container* container) {
    if (g_world == nullptr) g_world = new CWorld(host, container);
}

// 0x1000ff90
void release() {
    if (g_world != nullptr) {
        delete g_world;
        g_world = nullptr;
    }
}

// 0x1000ffc0: mov eax,[0x1001e498]; ret
CWorld* getModuleInterface() { return g_world; }

// 0x1000faa0: DllMain, mov eax,1
int dllMain() { return 1; }

// 0x10010a90: _CRT_INIT. attach (1) counts up and runs the initializer table 0x1001e000..0x1001e004 (empty: World has
// no static ctors), detach (0) counts down and runs the atexit list (empty: nothing registers). DAT_1001e4a0 takes
// _adjust_fdiv, which World never reads. the 0x80-byte atexit buffer and its malloc failure are the crt's
int crtInit(int reason) {
    if (reason == 0) {
        if (g_attached <= 0) return 0;
        g_attached--;
    }
    if (reason == 1) g_attached++;
    return 1;
}

// 0x10010b3b: the dll entry. no user _pRawDllMain (DAT_1001e4ac is never set). attach and thread reasons run _CRT_INIT
// first, then DllMain; a failed attach calls _CRT_INIT(0) back; detach runs DllMain then _CRT_INIT
int dllEntry(int reason) {
    int r = g_attached;
    if (reason == 1 || reason == 2) r = crtInit(reason);
    if ((reason == 0 || reason == 1 || reason == 2) && r == 0) return 0;
    r = dllMain();  // 0x10010b83, where reason 3 jumps straight to
    if (reason == 1) {
        if (r != 0) return r;
        crtInit(0);
    }
    if (reason != 0 && reason != 3) return r;
    const int c = crtInit(reason);
    return (c != 0 && r != 0) ? r : 0;
}

}  // namespace bloomoo::riwc::world
