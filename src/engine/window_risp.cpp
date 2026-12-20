// risp's CWindow::Tick 0x10062160 (PIKLib61.dll, read with rea ghidra), the parts riu's Tick 0x100a3c10 lacks
// (Runtime::windowTickRiu runs the rest: CXTimer::domodal +0xfc, CAnimationManager::domodal 0x100a2ac0,
// CSoundManager::domodal 0x100a3ba8, the window's vt 0x20 Redraw, +0x74 and the frame byte 0x100a3c11 set, and the
// keyboard poll FUN_10024d60 on +0x120 last):
// - the FPS counter, first: GetTickCount; with the last mark (0x100a3c14) set and more than 1000 ms (signed) past it,
//   sprintf(buffer, "FPS: %d" 0x100a2a4c, the frame count 0x100a3c18), OutputDebugStringA(buffer), the count 0 and
//   the mark now; with no mark the mark now; else the mark kept. the count goes up by one after processMessages.
//   OutputDebugStringA shows nothing without a debugger: the port makes the text and drops it
// - CWindow::processMessages 0x10063a90 after the frame byte: the window's message queue (+0x12c) popped (vt 0x64)
//   until empty, each message's receiver asked (vt 0x1c), setResult, notify and the sender told (vt 0x18), the message
//   deleted. nothing puts a message there in risp: CWindow::postMessage 0x10063a70 and the CMessage ctors 0x10042f60 /
//   0x10043010 have no reference but the export table (unreachable in risp), so the queue is always empty and the
//   loop ends at its first pop
#include "engine/engine.h"
#include "engine/game_core_risp.h"
#include "engine/msgbox.h"

#include <cstdio>

namespace bloomoo::engine {

namespace {

uint32_t fpsMark = 0;   // 0x100a3c14
int32_t fpsFrames = 0;  // 0x100a3c18

}

void tickFpsCountRisp(uint32_t now) {
    uint32_t mark = now;
    if (fpsMark != 0) {
        mark = fpsMark;
        if (1000 < (int32_t)(now - fpsMark)) {
            char text[256];
            std::snprintf(text, sizeof text, "FPS: %d", fpsFrames);
            // OutputDebugStringA(text): no debugger listens
            fpsFrames = 0;
            mark = now;
        }
    }
    fpsMark = mark;
}

void tickProcessMessagesRisp() {
    // processMessages 0x10063a90: the first pop finds the queue empty (see above)
    fpsFrames++;
}

int32_t tickFpsFramesRisp() { return fpsFrames; }

void tickFpsResetRisp() {
    fpsMark = 0;
    fpsFrames = 0;
}

// CWindow::QuitOnError(object, text) 0x10063430: code = the object's CError (+0x10) LastError, type = its +0x14; the
// current unit's quitOnError is CHashtable::contains's ICF body 0x10047c00 (return false), so code 2000 always shows
// MessageBoxA(+0x18, "Wystąpił błąd krytyczny, plik: " (0x100a2a74) + text + " nie został odnaleziony." (0x100a2a58),
// +0x44 the title, MB_ICONHAND); any other code nothing. riu's 0x100a52f0 stops there; risp then, for type 1, deletes
// the unit container (+0xf8, 0) and PostQuitMessage(code). CError::CError 0x1001a200 sets the type to 1 and
// CError::Type 0x100011d0 has no caller, so every QuitOnError ends the game (CAnimo::Load 0x10005e30, 0x10023bb0,
// 0x1004a110, 0x10057630 call it on a file that fails to open). the box goes to stderr in both modes
std::string quitOnErrorTextRisp(int32_t code, const std::string& text) {
    if (code != 2000) return "";
    return "Wystąpił błąd krytyczny, plik: " + text + " nie został odnaleziony.";
}

bool quitOnErrorRisp(Engine& e, int32_t code, int32_t type, const std::string& text) {
    const std::string box = quitOnErrorTextRisp(code, text);
    if (!box.empty()) {
        std::fprintf(stderr, ": %s\n", box.c_str());
        // MessageBoxA(+0x18, text, +0x44, 0x10): the box (engine/msgbox.h) until it is closed; +0x44 is the CWindow
        // ctor 0x10061580's second CXString, the exe's title "ReksioPiraci" (startup_risp.cpp). then, as the dll
        // after its box, the quit
        messageBoxA(quitOnErrorBoxText(text), "ReksioPiraci", kMbIconHand);
    }
    if (type != 1) return false;
    // the unit container's deleting dtor, then PostQuitMessage(code): the next Tick ends domodal
    e.quitPosted = true;
    return true;
}

// CWindow::OnWindowCommand(id) 0x10063420 (from the window procedure's WM_COMMAND): the application's vt 0x38 with
// the id, nothing else (riu's 0x100a51a0 also quits on 0x9c41 and opens dialogs on 0x9c42 / 0x9c43). the CWindow
// ctor 0x10061580 loads the exe's menu only in window mode (CCommandLine6::isWindowMode); otherwise InitApplication
// 0x10060a80 gets -1 and no menu exists. the port runs the full screen path, so no WM_COMMAND comes
void windowOnWindowCommandRisp(int id, void (*appCommand)(void* application, int id), void* application) {
    if (appCommand) appCommand(application, id);
}

}
