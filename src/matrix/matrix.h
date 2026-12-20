#pragma once
// RiU's Matrix.dll (RiU-piklib71, 2003-04-08, 69632 bytes): the MATRIX script type of s44_511_Podkop (the mole game).
// a VC6 plugin of PIKLIB71: the module CMatrix (matrix.cpp), the object CMC_Matrix (object.cpp), its grid (field.cpp)
// and the runner (runner.cpp). addresses are Matrix.dll's, every function read with rea ghidra; the rows with their
// reach are in coverage_table.inc. the engine's side is src/objects/matrix_riu.cpp.
// RiU-piklib8's Matrix.dll (2004) differs and is not a target.
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "matrix/field.h"
#include "matrix/host.h"

namespace bloomoo::matrix {

// the dll entry 0x100085a7 (VC6 _DllMainCRTStartup: 0x100084fc's attach, DllMain 0x10001000 returning 1) on the
// first load; later LoadLibraryA calls of the same process only count (nothing frees it: PIKLIB71's
// ~CMC_DLLExModuleInterface 0x10048480 is unreachable in RiU). true when the attach ran now
bool loadMatrixDll();
bool matrixDllLoaded();
// the process detach / a fresh process, for the tests: the module, the runner and the loaded state go
void resetMatrixDll();

// the module (0xc bytes, vtable 0x100093a0: getImplementedTypes, isSupported, resolve)
class CMatrix {
public:
    CMatrix(Host& host, Scene* scene);  // 0x10001010
    ~CMatrix();                         // 0x10001100
    // the export-only header inlines (no xref): copy ctor 0x100019b0, operator= 0x100019e0. both copy the vtable,
    // +4 and +8 (the type list pointer is shared, not copied)
    CMatrix(const CMatrix& o);
    CMatrix& operator=(const CMatrix& o);

    const std::vector<std::string>& getImplementedTypes() const { return *types_; }  // vt 0, 0x10001160
    bool isSupported(const std::string& type) const;                                // vt 4, 0x10001170
    CMC_Matrix* resolve(Scene* scene, Element* element);                            // vt 8, 0x10001260
    Scene* scene() const { return scene_; }

private:
    Host* host_;
    // +4, a null-terminated array of one CXString* ("MATRIX"), shared by a copy
    std::shared_ptr<const std::vector<std::string>> types_;
    Scene* scene_;                    // +8
};

// export create(CMC_Scene*) 0x10001400: the singleton DAT_1000f160 once
void create(Host& host, Scene* scene);
// export release() 0x10001470 (unreachable in RiU: no PIKLIB71 caller in RiU, see matrix.cpp)
void release();
// export getModuleInterface() 0x100014a0
CMatrix* getModuleInterface();

class Runner;

// the MATRIX object (0x3c bytes, vtable 0x10009870): CMC_Object(scene, element, 0x2712) is the engine object's base
class CMC_Matrix {
public:
    static constexpr int kTypeId = 0x2712;  // 10002, PUSH 0x2712 at 0x10004904
    CMC_Matrix(Host& host, Scene* scene, Element* element);  // 0x100048e0
    ~CMC_Matrix();                                           // 0x10004c30
    static void deletingDtor(CMC_Matrix* self, uint8_t flags);  // vt 0, 0x10004c10

    // vt +0x48 0x10004cc0: a new null-terminated array each call
    static std::vector<std::string> getBehavioursList();
    // vt +0x4c 0x10005030 (thunk of 0x10004fc0)
    Runner* getRunner();
    // vt +0x60 0x10005040 (folded with CMC_Variable::getId): +0x38
    Field* getField() const { return field_.get(); }

    // the engine object this one is the base of (set by the glue)
    void* owner = nullptr;

private:
    Host& host_;
    std::unique_ptr<Field> field_;  // +0x38
};

// the runner (0x10 bytes, vtable 0x100099d0), one per process: DAT_1000f168
class Runner {
public:
    Runner(Host& host);  // 0x10005eb0 (CMC_Runner::CMC_Runner, then the vtable)
    // vt 0 0x10005ed0, reached from ~CMC_Matrix 0x10004c30 (the census row said unreachable; it is called through
    // DAT_1000f168's vt 0)
    static void deletingDtor(Runner* self, uint8_t flags);
    // vt +0x20 0x10006120: CMC_Runner::prepareMthHashSet, then the 19 names
    void prepareMthHashSet();
    // CMC_Runner::resolveMethod through the hash set: -1 for a name it has not (the base's own names are the
    // engine's, matrix_riu.cpp)
    int methodId(const std::string& name) const;
    // vt +0x3c 0x10005ef0: ids 1..19 to the handlers, any other to CMC_Runner::run
    Result run(int id, CMC_Matrix* obj, Scene* scene, Params& p);

    // the handlers, by id
    Result tick(CMC_Matrix* o);                         // 1 0x10005610
    Result next(CMC_Matrix* o);                         // 2 0x10005630
    Result move(CMC_Matrix* o, Params& p);              // 3 0x10005660
    Result set(CMC_Matrix* o, Params& p);               // 4 0x10005770
    Result load(CMC_Matrix* o, Params& p);              // 5 0x100055a0
    Result getOffset(CMC_Matrix* o, Params& p);         // 6 0x10005850
    Result isGateEmpty(CMC_Matrix* o);                  // 7 0x10005930
    Result setGate(CMC_Matrix* o, Params& p);           // 8 0x100058b0
    Result isInGate(CMC_Matrix* o, Params& p);          // 9 0x10005960
    Result getFieldPosX(CMC_Matrix* o, Params& p);      // 10 0x10005a00
    Result getFieldPosY(CMC_Matrix* o, Params& p);      // 11 0x10005aa0
    Result getCellsNo(CMC_Matrix* o, Params& p);        // 12 0x10005b40
    Result get(CMC_Matrix* o, Params& p);               // 13 0x10005bb0
    Result setRow(CMC_Matrix* o, Params& p);            // 14 0x10005c50
    Result canHeroGoTo(CMC_Matrix* o, Params& p);       // 15 0x10005cf0
    Result getWidth(CMC_Matrix* o);                     // 16 0x10005d90
    Result getHeight(CMC_Matrix* o);                    // 17 0x10005dc0
    Result calcEnemyMoveDir(CMC_Matrix* o, Params& p);  // 18 0x10005df0
    Result calcEnemyMoveDest(CMC_Matrix* o, Params& p); // 19 0x10005e50

    // how often prepareMthHashSet ran on this process's runners (tests)
    static int prepares();

private:
    Field* field(CMC_Matrix* o, const char* where);
    int pi(Params& p, int i) { return host_.getParameterInteger(p, i); }
    Host& host_;
    std::map<std::string, int> ids_;
};

// the runner singleton's slot, for the tests (null when none)
Runner* runnerSingleton();

// one row per Matrix.dll 71 function (coverage_table.inc): 79 own, 134 header inlines (2 of them CMatrix's), 23
// deleting dtors, 11 CRT
struct CoverageRow {
    enum Status { Reached, Unreachable };
    uint32_t addr;
    const char* name;
    const char* kind;  // matrix, hdr, vdtor, crt
    Status status;
    const char* proof;
    const char* port;  // the port file, or the shared engine code a header inline stands for
};
const CoverageRow* coverageRows(size_t& count);

}  // namespace bloomoo::matrix
