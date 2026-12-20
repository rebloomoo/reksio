#include "objects/dllmodule_riu_risp.h"

#include "objects/object.h"

#include <cstdio>

namespace bloomoo::objects {

namespace {
// CWindow::toLog of "Error while loading dll " + the name (0x100f22c8); the log goes to stderr as the engine's others
void logLoadError(const std::string& name) { std::fprintf(stderr, "Error while loading dll %s\n", name.c_str()); }

// a field the ctor never wrote, read: what the heap left there
void readUnset(bool set, const char* fn) {
    if (!set && strictMode()) strictCrash(fn);
}
}

DllExModuleRiu::DllExModuleRiu(const std::string& name, const DllLoader& load) : name_(name) {
    loaded_ = load && load(name, fns_);
    if (!loaded_) {
        logLoadError(name);
        return;
    }
    if (fns_.create) fns_.create();
    iface_ = fns_.getInterface ? fns_.getInterface() : nullptr;
    ifaceSet_ = true;
}

DllExModuleRiu::~DllExModuleRiu() {
    // release (+0x24) through null when the load failed
    if (!fns_.release) {
        if (strictMode()) strictCrash("~CMC_DLLExModuleInterface 0x10048480 (release through null: the dll did not load)");
        return;
    }
    fns_.release();
}

void* DllExModuleRiu::getModuleInterface() const {
    readUnset(ifaceSet_, "CMC_DLLExModuleInterface::getModuleInterface 0x1005e6f0 (+0x18 unset: the dll did not load)");
    return iface_;
}

DllUnitRiu::DllUnitRiu(const std::string& name, const DllLoader& load, const std::function<std::string(void*)>& unitName,
                       const DllUnitLog& log)
    : name_(name) {
    loaded_ = load && load(name, fns_);
    if (!loaded_) {
        if (log.failed) log.failed(name);
        else logLoadError(name);
        return;
    }
    if (fns_.create) fns_.create();
    unit_ = fns_.getInterface ? fns_.getInterface() : nullptr;
    unitSet_ = true;
    if (unitName) unitName_ = unitName(unit_);
    if (log.loaded) log.loaded(name, unitName_);
}

DllUnitRiu::~DllUnitRiu() {
    if (!fns_.release) {
        if (strictMode()) strictCrash("~CDLLUnitInterface 0x100188b0 (release through null: the dll did not load)");
        return;
    }
    fns_.release();
}

void* DllUnitRiu::getUnitInterface() const {
    readUnset(unitSet_, "CDLLUnitInterface::getUnitInterface 0x10018930 (+0x2c unset: the dll did not load)");
    return unit_;
}

}
