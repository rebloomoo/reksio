// riwc's sndDLL.dll in the game: CSoundCodec_ADPCM::initialize WC 0x100d9c10 from the CMC_Application ctor 0x10043c80
// and done 0x100d9c90 from ~CMC_Application 0x100441a0, on the loader that runs the dll's crt start
// (src/snddll). CWindow::exePath is Wehikul.exe's folder, the game root here, which ships
// sndDLL.dll; the packed data holds no dll, so the loader's file test is that name
#include "engine/adpcmglue.h"
#include "engine/game_riwc.h"
#include "snddll/snddll.h"

namespace bloomoo::engine {

AdpcmHost& sndDllHostRiwc() {
    static riwc::snddll::SndDllLoader loader([](const std::string& path) { return path == "sndDLL.dll"; });
    return loader;
}

void adpcmInitializeRiwc() { riwc::snddll::initialize(adpcmGlue(), "", sndDllHostRiwc()); }

}
