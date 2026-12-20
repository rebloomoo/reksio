// risp-core's fields of risp's row: what PIKLib61.dll (RiSP-piklib61, vc6 2002-10-03) and ReksioPiraci.exe do in the
// files risp-core owns (start-up, window and run loop, input, command line, timers, animations, collisions, random),
// read with rea ghidra against the twins
#include "engine/anim.h"
#include "engine/cmdline.h"
#include "engine/collision.h"
#include "engine/game.h"
#include "engine/game_core_riu.h"
#include "engine/game_core_risp.h"
#include "engine/timers.h"

namespace bloomoo::engine {

namespace {

// risp-core2b: CLanguageOSVer::getSubFolder 0x10025070: GetPrivateProfileStringA("LANGUAGE", code, "", into
// subFolder's own buffer, 0x100, iniFile) and, that empty, the code compared as it is (strcmp, no Upper) with
// "0415" "0405" "0402" "0418" "0419" (0x100a15a8 .. 0x100a1578): "pol" "cze" "bul" "rom" "rus", anything else "".
// an ini value gives "" back (its buffer is the static, the result the empty local), but Template.ini is empty.
// the codes are digits only, so the port's upper cased id compares the same
const LanguageCode kLanguagesRisp[] = {{"0415", 1}, {"0405", 2}, {"0402", 3}, {"0418", 4}, {"0419", 5}};
const char* const kLanguageFoldersRisp[] = {"", "pol", "cze", "bul", "rom", "rus"};

}

void applyRispCore(GameProfile& g) {
    // rispspeed-60hz: CWindow::Redraw 0x10062910, CSurface::Flip 0x10056310 (GetFlipStatus wait, then Flip(0, 0));
    // ReksioPiraci.exe WinMain 0x401000 fullscreen (SetDisplayMode) unless isWindowMode
    g.logicHz = 60;
    // risp-core2b: CLanguageOSVer::initialize 0x10025260 (from the CApplication ctor 0x1000bb40): GetLocaleInfoA(0x800,
    // LOCALE_ILANGUAGE), and getSubFolder of it when not empty; getLocalFileName 0x10025380 is riu's (paths.cpp)
    g.languages = kLanguagesRisp;
    g.languageCount = 5;
    g.languageFolders = kLanguageFoldersRisp;
    g.languageFolderCount = 6;
    // PIKLib61 imports MSVCRT.dll (37 functions, every one in PIKLIB71's list)
    g.crt = &crtMsvcrtXp;
    // ReksioPiraci.exe WinMain 0x401000: CApplication(window, "", "Template.ini", ...) (startup_risp.cpp); FindCD
    // 0x1000b620 passes (an intended exception); the CUnitContainer6 r*.dll scan
    g.exeIni = "Template.ini";
    g.exeStartup = exeStartupRisp;
    g.findCdAlways = false;
    // CCommandLine6(char*) 0x10014250 / parse 0x10014390 (cmdline_riu_risp.cpp)
    g.commandLine = commandLineRisp;
    // the window's cursor drawn in the picture (riu's, platform/cursor.h): risp's scripts hide and show it (MOUSE^HIDE /
    // SHOW around their own pointer ANIMOs) but draw none in its place otherwise. ReksioPiraci.exe's LoadCursorA (px):
    // 0x68 pushed for the CWindow ctor 0x10061580 (0x40109d) into InitApplication 0x10060a80 (the class cursor, +0x84
    // main), 0x67 (0x401031, +0x88 active) and 0x69 (0x401036, +0x8c wait); BeginActiveCursor 0x100622f0 / BeginWaitCursor
    // 0x10062310 / EndActiveCursor = EndWaitCursor = SetMainCursor 0x10062330, SetCursor 0x10062350 (::SetCursor unless
    // +0x80)
    g.cursorIds[0] = 0x68;
    g.cursorIds[1] = 0x67;
    g.cursorIds[2] = 0x69;
    g.drawnCursor = true;
    // CXTimer: domodal 0x1005b9b0 walks the live list (timerLiveWalk), due at start + elapse, the start GetTickCount
    // again after the call; reset 0x1005b990 the start only (riu's 0x1009ce50); remove 0x1005b960 takes the entry out
    // and deletes it (riu's 0x1009ce20); find 0x1005b920. no enable / pause / resume and no CXTimer::enabled in 6.1
    g.timerRebase = true;
    g.timerRemoveErases = true;
    g.timerLiveWalk = true;
    g.timersNoPause = true;
    // never called (timersNoPause), the shared code wants them set
    g.timerPause = timerPauseRiwc;
    g.timerResume = timerResumeRiwc;
    // CCollisionInspector: no tick (Tick 0x10062160 calls none), the check in onPositionChanged 0x100135e0, riu's code
    // (collision_riu_risp.cpp). collisionTick is never called; set for the shared code's sake
    g.collisionOnMove = collisionOnMoveRiu;
    g.collisionTick = collisionTickRiwc;
    // CAnimationManager add 0x10001060 / remove 0x100010c0 / domodal 0x10001140: riu's (same-layout), a linked list,
    // GetTickCount
    g.animLinkedList = true;
    g.animTick = animTickRiwc;
    // CXRandom::random(int) 0x1004a7f0 / random(int, int) 0x1004a810: riu's (GetTickCount + rand(), no zero test).
    // random_vector 0x1004a830 (riu's code, buffer 0x100a2be8, no count test) has no caller in risp: its statics past
    // the buffer are not modelled
    g.randomTickCount = true;
    g.randomVectorNoArgTest = true;
    // CWindow::Tick 0x10062160: riu's frame plus the FPS counter and processMessages (window_risp.cpp), then the
    // keyboard poll FUN_10024d60 (keyboard_risp.cpp). CWindow::domodal 0x10062290 is riu's 0x100a3ce0. the window
    // procedure 0x10060b50 is riu's 0x100a23d0: WM_MOUSEMOVE only inside the client rect, the buttons with s_bLock
    // clear and the window active, WM_LBUTTONDOWN once per frame (the byte 0x100a3c11), no key messages
    g.tickRiu = true;
    g.tickFpsCount = tickFpsCountRisp;
    g.tickProcessMessages = tickProcessMessagesRisp;
    g.keyboardPoll = keyboardTickRisp;
    g.wndProcRiu = true;
    // the CWindow ctor 0x10061580 makes no CPublicTrash (as riu's 0x100a2fe0)
    g.noPublicTrash = true;
    // CWindow's mouse handlers 0x10062390 .. 0x100626e0: no window flag, the button ones tell every listener and read
    // no answer (mouseRisp); OnMouseMove stops at the first listener that takes it, whatever the hotspots gave
    // (riu's shape, mouseListenersUngated). registerMouseListener 0x10063880 appends, removeMouseListener 0x100638a0
    // is CXArray::remove 0x10063dd0 (the first match, vt 0x40 at its index)
    g.mouseRisp = true;
    g.mouseListenersUngated = true;
    g.mouseListenerDuplicates = true;
    // CHotSpot::findAt 0x10023510 (listing read): a copy (vt 0x10), the last of the top priority from 0, as riu's
    // 0x100281f0. TestHit 0x100233a0: CXRect::IsEmpty of the active rect, else CXRect::IsInRect 0x1004b1e0 (edges
    // included) of the graphic's box (vt 0x78), then its alpha whenever it has a plane (+0xbc), no skip flag
    g.hotspotTopLast = true;
    g.hotspotRectInclusive = true;
    g.testHitAlwaysAlpha = true;
    // CUnit6::onEndDragging 0x1005ec40 = riu's 0x1009f680 (the target first, the priority after)
    g.unitEndDragPriorityAfter = true;
    // CHotSpot::OnMouseMove 0x10022b00 = riu's 0x100277e0 (no min / max priority); OnLButtonDown 0x10022ca0 = riu's
    // 0x10027980 (a hit hotspot with the active cursor ends it first)
    g.hotspotNoPriorityWindow = true;
    g.hotspotDownEndsCursor = true;
    // risp-core2a. CUnit6 (input_risp.cpp): startMusic 0x1005e760 picks from the scene's MUSIC element (the unit's
    // dynamic cnv is the scene's own NAME.cnv); stopMusic 0x1004bc40 is empty; initialize 0x1005d360 / done 0x1005d5c0
    // load and drop the dynamic cnv, the playlist, keep or stop the music; onInitialUpdate 0x1005d510 plays the
    // queued playables
    g.unitStartMusicFn = unitStartMusicRisp;
    g.unitStopMusicEmpty = true;
    g.unitSceneInit = unitSceneInitRisp;
    g.runtimeEnded = unitResetRisp;
    g.unitSceneDone = unitSceneDoneRisp;
    g.unitInitialUpdate = unitOnInitialUpdateRisp;
    g.playlistLoadRisp = unitPlaylistLoadRisp;
    g.unitCanvasRefreshed = unitCanvasRefreshedRisp;
    // the music holder FUN_100465a0: CSndStream::Volume(-1000) before Play
    g.musicStartVolume = -1000;
    // CWindow::QuitOnError 0x10063430: an object of CError type 1 (all of them) ends the game after the box
    g.quitOnErrorPosts = true;
    g.quitOnError = quitOnErrorRisp;
}

}
