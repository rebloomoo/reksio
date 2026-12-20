// the net group's fields of ric's GameProfile (RiC-Patched/PIKLIB8.dll, read with rea ghidra)
#include "engine/game.h"
#include "engine/game_btn_ric.h"
#include "objects/net_ric_riu.h"

namespace bloomoo::engine {

void applyRicBtn(GameProfile& g) {
    // CMC_NetServer 0x100819f0 / CMC_NetClient 0x100801f0: CMC_Objects over CNetworkServer / CNetworkClient on
    // DirectPlay 8 (CoCreateInstance through ole32), not riwc / rikn's CMC_NetPeer on winsock
    g.netServerOwn = objects::netric::makeServerRic;
    g.netClientOwn = objects::netric::makeClientRic;
    // CFile::Open 0x10020270: no '~' cut and no getNetPath branch (rikn's), as the fields' defaults say; core
    // answers them for the row (fileTilde, fileNetPath false)
    g.fileTilde = false;
    g.fileNetPath = false;
}

}
