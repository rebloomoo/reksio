// riwc's CSoundCodec codec table (RiWC-Patched/BlooMooDLL.dll, read with rea ghidra, listing). the port decodes
// through audio/pcm and makes no codec objects; this keeps the table's life, which is all done_codecs reads
#include "engine/game_riwc.h"
#include "objects/behaviour.h"

namespace bloomoo::engine {

namespace {
bool g_codecs = false;  // CSoundCodec::codecs 0x103319f4 is set
}

// CSoundCodec::init_codecs 0x100d9990 (CApplication's ctor): a table of three, 0, a PCM codec (0x1c), an ADPCM
// codec (0x3c), as rikn's
void initCodecsRiwc() { g_codecs = true; }

// CSoundCodec::done_codecs 0x100d9a60 (~CApplication): the slots +0, +4, +8 read straight from the table, each
// deleted (vt 0 (1)) and nulled, then the table freed and 0. no test of the table first (rikn's 0x100ee535 returns
// on null): called before init_codecs or a second time it reads through null
void doneCodecsRiwc() {
    if (!g_codecs) {
        if (objects::strictMode()) objects::strictCrash("CSoundCodec::done_codecs 0x100d9a68 (the codec table is null)");
        return;
    }
    g_codecs = false;
}

}
