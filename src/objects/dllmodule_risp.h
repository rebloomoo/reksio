#pragma once
// risp's CDLLUnitInterface (RiSP-piklib61/PIKLib61.dll, read with rea ghidra, decompile and listing): riu's holder
// (dllmodule_riu.h: LoadLibraryA, the three GetProcAddress entries, create(window), getUnitInterface, the unit's name)
// with 6.1's two log lines. made by core's CUnitContainer6 0x1005f050 for each r*.dll it finds; RiSP-piklib61 ships
// none, and the port loads no foreign dll
#include "objects/dllmodule_riu_risp.h"

#include <memory>
#include <string>

namespace bloomoo::objects {

// CDLLUnitInterface(CWindow*, CXString) 0x10017260 (0x70 bytes): +0x18 the window, +0x1c the name, +0x3c LoadLibraryA,
// +0x40 the unit's name. failed: toLog("Error while loading dll " + name + ".\n"); loaded: create (+0x64), release
// (+0x68), getUnitInterface (+0x6c), create(window), +0x60 = getUnitInterface(), +0x40 = CUnit6::getUnitName of it,
// toLog("Loading dll " + name + " => " + unit name + " - successfull.\n"). ~CDLLUnitInterface 0x10017500 is riu's
// (release through +0x68 as it is, the entries 0, FreeLibrary), the copy 0x10017590 and operator= 0x10017640 are
// memberwise (riu's), the deleting dtor 0x100176b0 the vector / scalar delete of it
std::unique_ptr<DllUnitRiu> makeDllUnitRisp(const std::string& name, const DllLoader& load,
                                            const std::function<std::string(void*)>& unitName = {});
// the two lines as 6.1 makes them (0x100a13e0 + name + 0x100a13dc; 0x100a1410 + name + 0x100a1420 + unit + 0x100a13fc)
std::string dllUnitFailedLogRisp(const std::string& name);
std::string dllUnitLoadedLogRisp(const std::string& name, const std::string& unit);

}
