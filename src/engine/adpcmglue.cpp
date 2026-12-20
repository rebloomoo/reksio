#include "engine/adpcmglue.h"
#include "engine/game.h"
#include "engine/rvecstatics.h"

#include "objects/behaviour.h"
#include "platform/vfs.h"

namespace bloomoo::engine {

namespace {
void refuse(const char* what) {
    if (objects::strictMode()) objects::strictCrash(what);
}

struct NoSndDll : AdpcmHost {
    Hmodule loadLibrary(const std::string&) override { return nullptr; }
    void* getProcAddress(Hmodule, int) override { return nullptr; }
    int freeLibrary(Hmodule) override { return 0; }
};

struct SndDllStandIn : AdpcmHost {
    int refs = 0;
    Hmodule loadLibrary(const std::string& path) override {
        // a name the dll tries, not one a script asks about: no file log
        if (!platform::vfs().has(path)) return nullptr;
        refs++;
        return this;
    }
    void* getProcAddress(Hmodule h, int ordinal) override {
        if (h != this || refs == 0) return nullptr;
        switch (ordinal) {
            case 1: return reinterpret_cast<void*>(&refusedSfClose);
            case 2: return reinterpret_cast<void*>(&refusedSfOpen);
            case 3: return reinterpret_cast<void*>(&refusedSfReadfShort);
            default: return nullptr;
        }
    }
    int freeLibrary(Hmodule h) override {
        if (h != this || refs == 0) return 0;
        refs--;
        return 1;
    }
};
}

AdpcmHost& noSndDll() {
    static NoSndDll h;
    return h;
}

AdpcmHost& sndDllStandIn() {
    static SndDllStandIn h;
    return h;
}

AdpcmGlue& adpcmGlue() {
    static AdpcmGlue g;
    return g;
}

Sndfile* refusedSfOpen(const char*, int, SfInfo*) {
    refuse("sf_open (sndDLL.dll ordinal 2, libsndfile, not ported)");
    return nullptr;
}
int64_t refusedSfReadfShort(Sndfile*, short*, int64_t) {
    refuse("sf_readf_short (sndDLL.dll ordinal 3, libsndfile, not ported)");
    return 0;
}
int refusedSfClose(Sndfile*) {
    refuse("sf_close (sndDLL.dll ordinal 1, libsndfile, not ported)");
    return 0;
}

void AdpcmGlue::initializeDllPath(const std::string& dllPath, AdpcmHost& host) {
    // operator+ (CWindow::dllPath, "sndDLL.dll"); the directory before is kept and put back. random_vector's writes
    // over dllPath (rvecstatics.h): a length below 1 copies "" (LoadLibraryA then searches the exe's folder first,
    // the same file here), SetCurrentDirectoryA reads the buffer itself
    const bool empty = rvec::cxCopy(game().randomVectorSlots.adpcmPath,
                                    "CSoundCodec_ADPCM::initialize (the copy of dllPath random_vector wrote)") ==
                       rvec::Cx::Empty;
    std::string name = (empty ? std::string() : dllPath) + "sndDLL.dll";
    std::string before = host.getCurrentDirectory();
    if (game().randomVectorSlots.adpcmChdir)
        rvec::cxBuffer(game().randomVectorSlots.adpcmPath,
                       "CSoundCodec_ADPCM::initialize (SetCurrentDirectoryA on the dllPath buffer random_vector wrote)");
    host.setCurrentDirectory(dllPath);
    hModule = host.loadLibrary(name);
    host.setCurrentDirectory(before);
    if (hModule) {
        sfOpen = reinterpret_cast<SfOpen>(host.getProcAddress(hModule, 2));
        sfReadfShort = reinterpret_cast<SfReadfShort>(host.getProcAddress(hModule, 3));
        sfClose = reinterpret_cast<SfClose>(host.getProcAddress(hModule, 1));
    }
}

void AdpcmGlue::done(AdpcmHost& host) {
    if (hModule) host.freeLibrary(hModule);
}

void AdpcmCodec::decode(const std::string& path, AdpcmGlue& glue, const std::function<void()>& initialize) {
    // riwc 0x100d9cb0: hModule and the three function pointers as random_vector may have left them (rvecstatics.h)
    const rvec::AdpcmModule m = rvec::adpcmModule();
    const bool loaded = m == rvec::AdpcmModule::Garbage || (m == rvec::AdpcmModule::Original && glue.hModule);
    if (!loaded) {
        initialize();
        rvec::adpcmInitialized();
        if (!glue.hModule) return;
    } else if (m == rvec::AdpcmModule::Garbage) {
        // the written handle skips initialize; sf_open is called through its static, null when the library never loaded
        rvec::adpcmCall("CSoundCodec_ADPCM::decode 0x100d9cb0 (sf_open through a pointer random_vector wrote)");
        if (!glue.sfOpen && !objects::guardsOn())
            objects::strictCrash("CSoundCodec_ADPCM::decode 0x100d9cb0 (sf_open null: a module handle random_vector wrote)");
        if (!glue.sfOpen) return;
    }
    SfInfo info;
    Sndfile* f = glue.sfOpen(path.c_str(), 0x10, &info);
    desc.channels = (uint16_t)(short)info.channels;
    short blockAlign = (short)((short)info.channels * 2);
    desc.formatTag = 1;
    desc.samplesPerSec = (uint32_t)info.samplerate;
    desc.bitsPerSample = 0x10;
    desc.blockAlign = (uint16_t)blockAlign;
    desc.avgBytesPerSec = (uint32_t)((int)blockAlign * info.samplerate);
    desc.cbSize = 0;
    // the frames' low half; the old +4 is overwritten, not deleted
    int count = (int)((uint32_t)info.frames * (uint32_t)info.channels * 2u);
    (void)buffer.release();
    buffer = std::make_unique<gfx::DataBuffer>(count, 1);
    glue.sfReadfShort(f, reinterpret_cast<short*>(buffer->data.data() + buffer->cursor), info.frames);
    glue.sfClose(f);
}

}
