#include "objects/dllmodule_risp.h"

#include <cstdio>

namespace bloomoo::objects {

std::string dllUnitFailedLogRisp(const std::string& name) { return "Error while loading dll " + name + ".\n"; }

std::string dllUnitLoadedLogRisp(const std::string& name, const std::string& unit) {
    return "Loading dll " + name + " => " + unit + " - successfull.\n";
}

std::unique_ptr<DllUnitRiu> makeDllUnitRisp(const std::string& name, const DllLoader& load,
                                            const std::function<std::string(void*)>& unitName) {
    // CWindow::toLog: the engine's log goes to stderr
    DllUnitLog log;
    log.failed = [](const std::string& n) { std::fputs(dllUnitFailedLogRisp(n).c_str(), stderr); };
    log.loaded = [](const std::string& n, const std::string& u) { std::fputs(dllUnitLoadedLogRisp(n, u).c_str(), stderr); };
    return std::make_unique<DllUnitRiu>(name, load, unitName, log);
}

}
