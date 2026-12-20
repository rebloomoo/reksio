#pragma once
// PIKLIB71's two dll holders (riu, RiU-piklib71/PIKLIB71.dll, read with rea ghidra): CMC_DLLExModuleInterface (a DLLS
// module of a scene, 0x2c bytes) and CDLLUnitInterface (a unit dll the unit container finds, 0x3c bytes). the port
// loads no foreign dll: a holder's "LoadLibraryA" is the load function it is given (Matrix.dll's, matrix_riu.cpp), and
// a name nothing answers fails as LoadLibraryA does
#include <functional>
#include <string>

namespace bloomoo::objects {

// what a loaded dll gives through its three GetProcAddress entries
struct DllExports {
    std::function<void()> create;          // create(CMC_Scene*) / create(CWindow*)
    std::function<void()> release;         // release()
    std::function<void*()> getInterface;   // getModuleInterface() / getUnitInterface()
};
// LoadLibraryA of the name: the exports, or false
using DllLoader = std::function<bool(const std::string& name, DllExports& out)>;
// the CWindow::toLog lines of a unit holder where a game's differ from riu's (risp's CDLLUnitInterface 0x10017260 logs
// a load too: objects/dllmodule_risp.cpp); empty members keep riu's
struct DllUnitLog {
    std::function<void(const std::string& name)> failed;
    std::function<void(const std::string& name, const std::string& unit)> loaded;
};

class DllExModuleRiu {
public:
    // CMC_DLLExModuleInterface(CXString, CMC_Scene*) 0x10048300: the name (+0xc), LoadLibraryA (+0x1c); failed:
    // "Error while loading dll " + the name to the log (CWindow::toLog), +0x18 never written; loaded: create (+0x20),
    // release (+0x24), getModuleInterface (+0x28) from GetProcAddress, create(scene), +0x18 = getModuleInterface()
    DllExModuleRiu(const std::string& name, const DllLoader& load);
    // ~CMC_DLLExModuleInterface 0x10048480: release (+0x24) called as it is (null when the load failed), the three
    // entries 0, FreeLibrary(+0x1c), the name freed. unreachable in riu: only the deleting dtor 0x100485e0 calls it,
    // which only the vtable holds; CMC_Scene keeps its modules (+0xc4) to the process end
    ~DllExModuleRiu();
    // the copy 0x100484f0 and operator= 0x10048590: memberwise (the dll handle and the entries shared)
    DllExModuleRiu(const DllExModuleRiu&) = default;
    DllExModuleRiu& operator=(const DllExModuleRiu&) = default;
    // getModuleInterface 0x1005e6f0 (folded body): +0x18, unset after a failed load
    void* getModuleInterface() const;
    bool loaded() const { return loaded_; }
    const std::string& name() const { return name_; }

private:
    std::string name_;
    bool loaded_ = false;
    DllExports fns_;
    void* iface_ = nullptr;
    bool ifaceSet_ = false;
};

class DllUnitRiu {
public:
    // CDLLUnitInterface(CWindow*, CXString) 0x100186f0: the window (+0xc), the name (+0x10), +0x1c / +0x24 / +0x28 0,
    // LoadLibraryA; failed: "Error while loading dll " + the name to the log, +0x2c never written; loaded: create
    // (+0x30), release (+0x34), getUnitInterface (+0x38), create(window), +0x2c = getUnitInterface(), the unit's
    // getName (CPlayable::getName, the folded getter) into +0x20
    DllUnitRiu(const std::string& name, const DllLoader& load, const std::function<std::string(void*)>& unitName = {},
               const DllUnitLog& log = {});
    // ~CDLLUnitInterface 0x100188b0: as the module's (release through +0x34 as it is, FreeLibrary, both names
    // freed). unreachable in riu: the deleting dtor 0x10018aa0 only
    ~DllUnitRiu();
    DllUnitRiu(const DllUnitRiu&) = default;             // the copy 0x10018940: memberwise, both names copied
    DllUnitRiu& operator=(const DllUnitRiu&) = default;  // operator= 0x10018a40
    // getUnitInterface 0x10018930 (folded with CRandomPlayableEntry::getSeqTime): +0x2c, unset after a failed load
    void* getUnitInterface() const;
    const std::string& unitName() const { return unitName_; }

private:
    std::string name_, unitName_;
    bool loaded_ = false;
    DllExports fns_;
    void* unit_ = nullptr;
    bool unitSet_ = false;
};

}
