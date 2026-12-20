// riu-core's fields of riu's row: what PIKLIB71.dll (RiU-piklib71, vc6 2003-04-08) and ReksioUfo.exe do in the files
// riu-core owns (start-up, window and run loop, input, command line, timers, animations, collisions, random), read
// with rea ghidra against the twins
#include "engine/anim.h"
#include "engine/cmdline.h"
#include "engine/collision.h"
#include "engine/game.h"
#include "engine/game_core_riu.h"
#include "engine/rvecstatics.h"
#include "engine/timers.h"

namespace bloomoo::engine {

namespace {

// CLanguageOSVer::getSubFolder 0x1002acd0: GetPrivateProfileStringA("LANGUAGE", code, "", .., iniFile) into
// subFolder; with that empty the upper cased code against "0405" .. "0415" (0x100f2400 .. 0x100f23b8), the folder
// names lower case (0x100f23fc .. 0x100f23b4), else ""; with an ini value that value. Ufo.ini has no [LANGUAGE]
const char* const kLanguageFoldersRiu[] = {"", "pol", "cze", "bul", "rom", "rus", "hun", "slo"};

}

void applyRiuCore(GameProfile& g) {
    // rispspeed-60hz: CWindow::Redraw 0x100a43c0, CSurface::Flip 0x10096d00 (GetFlipStatus wait, then Flip(0, 0));
    // Ufo.exe fullscreen unless isWindowMode
    g.logicHz = 60;
    // PIKLIB71 imports MSVCRT.dll (42 functions, all of the shared crt's but fflush, which only CWindow::toLog's
    // writer 0x1002b610 calls on the log FILE: a file call, refused in the port)
    g.crt = &crtMsvcrtXp;
    // ReksioUfo.exe WinMain 0x401000: CApplication(window, "", "Ufo.ini", ...) (startup_riu.cpp)
    g.exeIni = "Ufo.ini";
    g.exeStartup = exeStartupRiu;
    g.findCdAlways = false;
    // CCommandLine6(char*) 0x100152a0 / parse 0x100154c0 (cmdline_riu_risp.cpp)
    g.commandLine = commandLineRiu;
    // no script of riu draws a cursor (no MOUSE^HIDE, no cursor ANIMO): what shows is the window's, drawn in the
    // picture (platform/cursor.h). ReksioUfo.exe's LoadCursorA: 0x68 the CWindow ctor's into InitApplication
    // 0x100a2320 (the class cursor, +0x54 main), 0x67 (WinMain 0x4010f7, +0x58 active), 0x69 (0x4010fa, +0x5c wait)
    g.cursorIds[0] = 0x68;
    g.cursorIds[1] = 0x67;
    g.cursorIds[2] = 0x69;
    g.drawnCursor = true;
    // CXTimer: domodal 0x1009ce70 walks a copy of the list (vt 0x10), due at start + elapse, the start GetTickCount
    // again after the call; reset 0x1009ce50 the start only; remove 0x1009ce20 takes the entry out and deletes it
    // (find 0x1009cde0). no enable / pause / resume and no CXTimer::enabled test in domodal
    g.timerRebase = true;
    g.timerRemoveErases = true;
    g.timersNoPause = true;
    // never called (timersNoPause), the shared code wants them set
    g.timerPause = timerPauseRiwc;
    g.timerResume = timerResumeRiwc;
    // CCollisionInspector: no tick, the check in onPositionChanged 0x10014320 (collision_riu.cpp). collisionTick is
    // never called (tickRiu has no collision tick); set for the shared code's sake
    g.collisionOnMove = collisionOnMoveRiu;
    g.collisionTick = collisionTickRiwc;
    // CAnimationManager add 0x10001060 / remove 0x100010c0 / domodal 0x10001140: a linked list, GetTickCount
    g.animLinkedList = true;
    g.animTick = animTickRiwc;
    // CXRandom::random 0x10088a60 / 0x10088a80: GetTickCount + rand(); random_vector 0x10088aa0 has no count test
    // (buffer 0x102b45c8)
    g.randomTickCount = true;
    g.randomVectorNoArgTest = true;
    // riu-core-lw: the buffer 0x102b45c8 holds 1000 ints (the next data, 0x102b5568, then CSound4's statics, the
    // CSoundManager 0x102b5588, CWindow::exePath 0x102b55c0, the window 0x102b55d0, pLog / pRealtimeLog 0x102b55d4 /
    // 0x102b55d8, s_bLock 0x102b55dc and the frame byte 0x102b55dd, 0x102b55e8 .. 0x102b55f8); .data ends at the
    // .rsrc page 0x102b6000, slot 1678
    g.randomVectorBuffer = 1000;
    g.randomVectorFaultAt = 1678;
    // the statics after it as riu's code reads them (rvecstatics.h kRvecSlotsRiu)
    g.randomVectorSlots = rvec::kRvecSlotsRiu;
    // CLanguageOSVer::initialize 0x1002b000 (from the CApplication ctor 0x1000c610): GetLocaleInfoA(0x800,
    // LOCALE_ILANGUAGE), then getSubFolder of it: riwc's codes in riwc's order, riu's lower case folders. an ini
    // [LANGUAGE] entry is not read here (the port's Ufo.ini has none)
    g.languages = kLanguagesRiwcRic;
    g.languageCount = 7;
    g.languageFolders = kLanguageFoldersRiu;
    g.languageFolderCount = 8;
    // CWindow::Tick 0x100a3c10 and the keyboard poll 0x1002a200; the window procedure 0x100a23d0
    g.tickRiu = true;
    g.keyboardPoll = keyboardTickRic;
    g.wndProcRiu = true;
    g.keyStatePolled = true;  // GetDeviceState in the poll 0x1002a200, ISKEYDOWN 0x1002a5a0 reads that table
    // CWindow::OnMouseMove 0x100a3dc0 / OnLButtonDown 0x100a3e40: CHotSpot::OnMouseEvent's result returned and the
    // listeners (+0xe4, last first) asked whatever it gave (riwc's shape)
    g.mouseListenersUngated = true;
    // CUnit6::startMusic 0x1009f250 and CWindow::StartMusic 0x100a47b0 (the folder with a '\' put between unless it
    // ends with one, the bool not read, nothing while the same name plays)
    g.unitMusicRiu = true;
    // CWindow::setMusicVolume 0x100a5c50 -> 0x10084160 -> CSndStream::setVolume 0x10090bb0, no test on the way
    g.musicVolumeUnchecked = true;
    // CHotSpot::findAt 0x100281f0; CWindow::registerMouseListener 0x100a5780 (no duplicate test, CSortedVector::add
    // 0x10090eb0 before the first entry that compares greater)
    g.hotspotTopLast = true;
    // CHotSpot::TestHit 0x10028070: IsInRect (edges included), then the graphic's alpha whenever it has a plane (+0x9c,
    // no skip flag)
    g.hotspotRectInclusive = true;
    g.testHitAlwaysAlpha = true;
    g.mouseListenerDuplicates = true;
    // the CWindow ctor 0x100a2fe0 makes no CPublicTrash
    g.noPublicTrash = true;
    // riu-core-lw: CUnit6::onEndDragging 0x1009f680 (input.cpp Unit::endDragging)
    g.unitEndDragPriorityAfter = true;
    // CHotSpot::OnMouseMove 0x100277e0 (input.cpp Input::onMouseMove)
    g.hotspotNoPriorityWindow = true;
    // CHotSpot::OnLButtonDown 0x10027980 = ric's 0x1002e670: a hit hotspot with the active cursor (+0x3d) ends it first
    g.hotspotDownEndsCursor = true;
}

}
