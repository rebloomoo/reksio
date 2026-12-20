// the module side of RiU's Matrix.dll (RiU-piklib71): the dll entry, CMatrix and the three exports. see matrix.h.
// PIKLIB71 (RiU-piklib71/PIKLIB71.dll, read with rea ghidra) reaches it this way: CMC_Scene::resolveDLLs 0x100675a0
// splits DLLS on "," and makes a CMC_DLLExModuleInterface 0x10048300 per name (CWindow::getEXEPath() + the name, no
// ".dll" added): LoadLibraryA, GetProcAddress of create / release / getModuleInterface, create(the scene). then
// CMC_Scene::resolveEx 0x100677b0 calls each module interface's vt 8 (CMatrix::resolve) on an element the scene's
// resolve has no type for, the first object one makes. nothing in PIKLIB71 calls the interface's vt 0
// (getImplementedTypes) or vt 4 (isSupported): their only references are CMatrix's vtable 0x100093a0 and the export
// table (xrefs 0x100093a0 / 0x1000ca2c and 0x100093a4 / 0x1000ca50), so both are unreachable in RiU.
#include "matrix/matrix.h"

namespace bloomoo::matrix {

namespace {

// 0x1000f16c the attach count, 0x1000f178 / 0x1000f174 the atexit table (0x80 bytes) and its end
int g_attach = 0;
bool g_loaded = false;
std::vector<void (*)()> g_atexit;

// 0x100084fc (CRT init / term by reason): attach copies _adjust_fdiv, makes the 0x80-byte atexit table (a failed
// malloc fails the attach), runs _initterm over 0x1000f000..0x1000f004 (one null slot: Matrix has no static
// constructors) and counts; detach with a count above 0 counts down, runs the table backwards and frees it
int crtInit(int reason) {
    if (reason == 0) {
        if (g_attach <= 0) return 0;
        g_attach--;
    }
    if (reason == 1) {
        g_atexit.clear();
        g_atexit.reserve(0x80 / 4);
        g_attach++;
        return 1;
    }
    if (reason == 0) {
        for (auto it = g_atexit.rbegin(); it != g_atexit.rend(); ++it)
            if (*it) (*it)();
        g_atexit.clear();
    }
    return 1;
}

// 0x10001000 DllMain: 1
int dllMain(int) { return 1; }

// 0x100085a7 entry: the VC6 _DllMainCRTStartup shape; the user hook 0x1000f17c is null in this binary
int entry(int reason) {
    if (reason == 0 && g_attach == 0) return 0;
    if (reason == 1 || reason == 2) {
        if (!crtInit(reason)) return 0;
    }
    int r = dllMain(reason);
    if (reason == 1 && r == 0) crtInit(0);
    if (reason == 0 || reason == 3) {
        if (!crtInit(reason)) r = 0;
    }
    return r;
}

Host* g_host = nullptr;
CMatrix* g_module = nullptr;  // DAT_1000f160

}  // namespace

bool loadMatrixDll() {
    if (g_loaded) return false;
    g_loaded = entry(1) != 0;
    return g_loaded;
}

bool matrixDllLoaded() { return g_loaded; }

void resetMatrixDll() {
    delete g_module;
    g_module = nullptr;
    if (Runner* r = runnerSingleton()) Runner::deletingDtor(r, 1);
    if (g_loaded) entry(0);
    g_loaded = false;
    g_attach = 0;
    g_host = nullptr;
}

// 0x10001010: +8 the scene, +4 new(8): { new CXString("MATRIX") (or null when that new fails), 0 }
CMatrix::CMatrix(Host& host, Scene* scene)
    : host_(&host), types_(std::make_shared<const std::vector<std::string>>(std::vector<std::string>{"MATRIX"})),
      scene_(scene) {}

// 0x10001100: each CXString of the list freed, then the list
CMatrix::~CMatrix() = default;

CMatrix::CMatrix(const CMatrix& o) : host_(o.host_), types_(o.types_), scene_(o.scene_) {}

CMatrix& CMatrix::operator=(const CMatrix& o) {
    types_ = o.types_;
    scene_ = o.scene_;
    return *this;
}

// 0x10001170: the argument against each type of the list with CXString::equals (PIKLIB71 0x10094fb0: operator==,
// case sensitive), a copy of it made per try; true at the first equal one
bool CMatrix::isSupported(const std::string& type) const {
    for (const std::string& t : *types_)
        if (t == type) return true;
    return false;
}

// 0x10001260, from the listing: the element's TYPE (CMElement::getPropertyValue) CXString::equals "MATRIX": a new
// 0x3c-byte CMC_Matrix(scene, element); anything else null
CMC_Matrix* CMatrix::resolve(Scene* scene, Element* element) {
    if (host_->getPropertyValue(element, "TYPE") != "MATRIX") return nullptr;
    return new CMC_Matrix(*host_, scene, element);
}

// 0x10001400: the singleton once (later calls keep the first scene)
void create(Host& host, Scene* scene) {
    g_host = &host;
    if (!g_module) g_module = new CMatrix(host, scene);
}

// 0x10001470: ~CMatrix and delete, then the slot 0. PIKLIB71 calls it only from ~CMC_DLLExModuleInterface
// 0x10048480, which is unreachable in RiU, so the module lives to the process end
void release() {
    delete g_module;
    g_module = nullptr;
}

CMatrix* getModuleInterface() { return g_module; }

namespace {
const CoverageRow kRows[] = {
#include "matrix/coverage_table.inc"
};
}  // namespace

const CoverageRow* coverageRows(size_t& count) {
    count = sizeof(kRows) / sizeof(kRows[0]);
    return kRows;
}

}  // namespace bloomoo::matrix
