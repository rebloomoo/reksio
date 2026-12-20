#pragma once
// CWorld, World.dll's CMC_ExternObject (0xc bytes, vtable 0x10013828), and the three exports BlooMooDLL looks up with
// GetProcAddress: create, release, getModuleInterface. the dll entry and its crt start-up are here too
#include <string>
#include <vector>

#include "world/host.h"

namespace bloomoo::riwc::world {

class CMC_World;

class CWorld {
public:
    CWorld(Host& host, Container* container);  // 0x1000fab0
    CWorld(const CWorld& other);               // 0x10010000
    CWorld& operator=(const CWorld& other);    // 0x10010030
    ~CWorld();                                 // 0x1000fba0

    // the vtable 0x10013828: +0 getImplementedTypes, +4 isSupported, +8 resolve, +0xc serialize
    const std::vector<std::string>* getImplementedTypes() const;     // 0x1000fbf0
    bool isSupported(std::string type) const;                        // 0x1000fc00
    CMC_World* resolve(Container* container, Element* element);     // 0x1000fcf0
    CMC_World* serialize(int id, void* archive);                     // 0x1000fea0

private:
    Host* host_;
    std::vector<std::string>* types_ = nullptr;  // +0x4, {"WORLD", NULL}
    Container* container_ = nullptr;             // +0x8
};

// ?create@@YAXPAVCMC_ObjectsContainer@@@Z 0x1000ff20
void create(Host& host, Container* container);
// ?release@@YAXXZ 0x1000ff90
void release();
// ?getModuleInterface@@YAPAVCMC_ExternObject@@XZ 0x1000ffc0
CWorld* getModuleInterface();

// the dll entry 0x10010b3b (reason 1 attach, 0 detach), _CRT_INIT 0x10010a90 and DllMain 0x1000faa0
int dllEntry(int reason);
int crtInit(int reason);
int dllMain();

}  // namespace bloomoo::riwc::world
