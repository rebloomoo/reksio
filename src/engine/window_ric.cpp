// ric's CWindow::QuitOnError (PIKLIB8.dll 0x100e1b30, read with rea ghidra): riwc's 0x100ea870 and N 0x10101f90 only
// free their two CXStrings; ric's builds a box for the object's error code 2000 (+8, what CFile::Open 0x10020270 sets
// when a file is not found) and quits nothing. callers: CAnimo::Load 0x10007060, CImage::Load 0x1002fb10, CPSD::Load
// 0x100c5b20, CTarga::Load 0x100d82c0, each with its window (+0x24) and the file's name.
// only CImage::Load reaches the box: it copies 2000 into its own +8 (0x1002fdbd; objects/image_ric.cpp). the 2000
// CFile::Open writes stays in the CFile's +8 (0x10020270: [local_444 + 8] = 2000). CAnimo::Load never writes the
// CAnimo's +8 (listing 0x10007060..0x10007310: [EBP + 8] only read at 0x100071e7 and 0x100072cd), so QuitOnError
// gets whatever +8 held, never 2000 from a missing file. CPSD::Load and CTarga::Load set +8 = (Open == 0), so a
// failed open leaves 0 and no call; after a good open +8 is Load(CFile*)'s result, then Close's (CFile::Close
// 0x100209f0 returns the CFile's +8, 0 after a good open). the port calls the box from CImage::Load only
#include "engine/game_core_ric.h"
#include "engine/msgbox.h"
#include "objects/behaviour.h"

#include <cstdio>

namespace bloomoo::engine {

// "Wystąpił błąd krytyczny, plik: " (0x1010fd88) + name + " nie został odnaleziony." (0x1010fd6c), MessageBoxA(+0x10,
// text, "" (0x101072f4, the empty string the CXString starts from too), MB_ICONHAND, listing 0x100e1c1e..0x100e1c2e):
// the text to stderr in both modes, then the box (engine/msgbox.h, the launcher's pane over the game), modal: the
// call returns once it is closed, and the caller goes on (the dll does not crash or quit here); any other code
// nothing. ric-img's imageFileMissingRic (CImage::Load) is this with
// 2000
std::string quitOnErrorTextRic(int32_t code, const std::string& name) {
    if (code != 2000) return "";
    // the dll's cp1250 bytes (read_bytes 0x1010fd6c) written as utf-8 for the console, as ric-img's
    return "Wystąpił błąd krytyczny, plik: " + name + " nie został odnaleziony.";
}

void quitOnErrorRic(int32_t code, const std::string& name) {
    const std::string text = quitOnErrorTextRic(code, name);
    if (text.empty()) return;
    std::fprintf(stderr, ": %s\n", text.c_str());
    // enhanced mode: the game goes on after the box, so the line above alone; strict mode shows it
    if (objects::strictMode()) messageBoxA(quitOnErrorBoxText(name), "", kMbIconHand);
}

}
