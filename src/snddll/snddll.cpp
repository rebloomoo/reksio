#include "snddll/snddll.h"
#include "engine/game.h"
#include "engine/rvecstatics.h"

#include <cstdlib>

namespace bloomoo::riwc::snddll {

void* CrtHost::malloc(size_t n) { return std::malloc(n); }
void CrtHost::free(void* p) { std::free(p); }
void CrtHost::initterm(Pvfv* begin, Pvfv* end) {
    for (Pvfv* p = begin; p < end; p++)
        if (*p) (*p)();
}

void initterm(Module& m, Pvfv* begin, Pvfv* end) { m.host->initterm(begin, end); }

int crtInit(Module& m, Hmodule h, int reason) {
    if (reason == kProcessDetach) {
        // a detach with no attach left fails
        if (m.attachCount <= 0) return 0;
        m.attachCount--;
    }
    m.adjustFdiv = m.host->adjustFdiv();
    if (reason == kProcessAttach) {
        m.atexitBegin = static_cast<Pvfv*>(m.host->malloc(0x80));
        if (!m.atexitBegin) return 0;
        *m.atexitBegin = nullptr;
        m.atexitEnd = m.atexitBegin;
        initterm(m, m.initTable, m.initTable + 1);
        m.attachCount++;
    } else if (reason == kProcessDetach && m.atexitBegin) {
        // backwards from the end read once; the start is read again after every call
        Pvfv* mem = m.atexitBegin;
        Pvfv* p = m.atexitEnd;
        while (--p, mem <= p) {
            if (*p) {
                (*p)();
                mem = m.atexitBegin;
            }
        }
        m.host->free(mem);
        m.atexitBegin = nullptr;
    }
    return 1;
}

int dllMain(Module& m, Hmodule h, int reason) {
    if (reason == kProcessAttach && !m.rawDllMain) m.host->disableThreadLibraryCalls(h);
    return 1;
}

int entry(Module& m, Hmodule h, int reason, void* reserved) {
    int r = m.attachCount;
    if (reason != kProcessDetach) {
        if (reason != kProcessAttach && reason != kThreadAttach) goto call_main;
        if (m.rawDllMain && (r = m.rawDllMain(h, reason, reserved)) == 0) return 0;
        r = crtInit(m, h, reason);
    }
    if (r == 0) return 0;
call_main:
    r = dllMain(m, h, reason);
    if (reason == kProcessAttach) {
        if (r != 0) return r;
        crtInit(m, h, kProcessDetach);
    }
    if (reason != kProcessDetach && reason != kThreadDetach) return r;
    int ok = r;
    if (crtInit(m, h, reason) == 0) ok = 0;
    if (ok == 0) return 0;
    if (m.rawDllMain) return m.rawDllMain(h, reason, reserved);
    return ok;
}

SndDllLoader::SndDllLoader(std::function<bool(const std::string&)> exists_, CrtHost* host)
    : exists(std::move(exists_)) {
    module.host = host ? host : &defaultHost;
}

engine::Hmodule SndDllLoader::loadLibrary(const std::string& path) {
    if (!exists || !exists(path)) return nullptr;
    if (refs > 0) {
        refs++;
        return &module;
    }
    if (entry(module, &module, kProcessAttach, nullptr) == 0) {
        entry(module, &module, kProcessDetach, nullptr);
        return nullptr;
    }
    refs = 1;
    return &module;
}

void* SndDllLoader::getProcAddress(engine::Hmodule h, int ordinal) {
    if (h != &module || refs == 0) return nullptr;
    switch (ordinal) {
        case 1: return reinterpret_cast<void*>(&engine::refusedSfClose);
        case 2: return reinterpret_cast<void*>(&engine::refusedSfOpen);
        case 3: return reinterpret_cast<void*>(&engine::refusedSfReadfShort);
        default: return nullptr;
    }
}

int SndDllLoader::freeLibrary(engine::Hmodule h) {
    if (h != &module || refs == 0) return 0;
    if (--refs == 0) entry(module, &module, kProcessDetach, nullptr);
    return 1;
}

void initialize(engine::AdpcmGlue& glue, const std::string& exePath, engine::AdpcmHost& host) {
    // operator+ (CXString, char*) of CWindow::exePath and "sndDLL.dll" (0x1016c418). random_vector's writes over
    // exePath (engine/rvecstatics.h): a length below 1 copies "", which LoadLibraryA finds in the exe's folder too
    const bool empty = engine::rvec::cxCopy(engine::game().randomVectorSlots.adpcmPath,
                                            "CSoundCodec_ADPCM::initialize WC 0x100d9c10 (the copy of exePath "
                                            "random_vector wrote)") == engine::rvec::Cx::Empty;
    glue.hModule = host.loadLibrary((empty ? std::string() : exePath) + "sndDLL.dll");
    if (glue.hModule) {
        glue.sfOpen = reinterpret_cast<engine::SfOpen>(host.getProcAddress(glue.hModule, 2));
        glue.sfReadfShort = reinterpret_cast<engine::SfReadfShort>(host.getProcAddress(glue.hModule, 3));
        glue.sfClose = reinterpret_cast<engine::SfClose>(host.getProcAddress(glue.hModule, 1));
    }
}

}
