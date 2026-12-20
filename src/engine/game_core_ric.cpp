// ric-core's fields of ric's row: what PIKLIB8.dll (RiC-Patched, vc6 2004-05-19) and Czarodzieje.exe do in the
// files ric-core owns (start-up, window and run loop, input, command line, timers, animations, collisions, random,
// joystick, keyboard), read with rea ghidra against the twins
#include "engine/anim.h"
#include "engine/cmdline.h"
#include "engine/collision.h"
#include "engine/game.h"
#include "engine/game_core_ric.h"
#include "engine/game_riwc.h"
#include "engine/rvecstatics.h"
#include "engine/timers.h"
#include "objects/savescale_riwc_ric.h"

namespace bloomoo::engine {

void soundPauseRikn(SoundPlayer& p);

void applyRicCore(GameProfile& g) {
    // rispspeed-60hz: CWindow::Redraw 0x100e1440, CSurface::Flip 0x100d7560 (GetFlipStatus wait, Flip DDFLIP_WAIT);
    // Czarodzieje.exe fullscreen unless isWindowMode
    g.logicHz = 60;
    // PIKLIB8 imports MSVCRT.dll, a subset of riwc's: xp's
    g.crt = &crtMsvcrtXp;
    // Czarodzieje.exe WinMain 0x406bf0 names its ini, reads no Bloomoo.ini (startup_ric.cpp)
    g.exeIni = "Czarodzieje.ini";
    g.exeStartup = exeStartupRic;
    // preinitializeApplication 0x1000deb0: findCD only when isHdd is false
    g.findCdAlways = false;
    // CCommandLine6(char*) 0x100189e0 / parse 0x10018dc0: riwc's flags, no path (cmdline.cpp)
    g.commandLine = commandLineRiwcRic;
    // CLanguageOSVer ctor 0x10031f80 / getSubFolder 0x10032200: riwc's codes and folders. setLanguageFolder
    // 0x100326a0 has no window (+0x14) to tell, unreachable in ric (no caller but the export table)
    g.languages = kLanguagesRiwcRic;
    g.languageCount = 7;
    g.languageFolders = kLanguageFoldersRiwcRic;
    g.languageFolderCount = 8;
    // CXTimer pause 0x100dc890 / resume 0x100dc8d0 (riwc's code), domodal 0x100dc7b0 (due at start + elapse, start
    // GetTickCount again after the call), reset 0x100dc770 (the start only), remove 0x100dc720 (deletes)
    g.timerPause = timerPauseRiwc;
    g.timerResume = timerResumeRiwc;
    g.timerRebase = true;
    g.timerRemoveErases = true;
    // CCollisionInspector::tick 0x10017e40 (riwc's, collision.cpp), addMonitoredObject 0x100179d0 (+8 always 1)
    g.collisionTick = collisionTickRiwc;
    g.collisionAlphaAlways = true;
    // CAnimationManager::add 0x100010e0 / domodal 0x10001170: riwc's GetTickCount
    g.animTick = animTickRiwc;
    // CXRandom::random_vector 0x100c60c0: xrefs to the buffer 0x103204a8 only from the function itself (0x100c60e4 ..
    // 0x100c614c); 0x10321448, 4000 bytes on, is CSndStream's (xrefs 0x100ce953 .. 0x100cee13): 1000 ints. .data ends
    // at 0x103214c8 and .rsrc starts at 0x10322000 (list_segments): slot (0x10322000 - 0x103204a8) / 4 = 1750 faults
    g.randomVectorBuffer = 1000;
    g.randomVectorFaultAt = 1750;
    g.randomVectorNoArgTest = true;
    g.randomVectorSlots = rvec::kRvecSlotsRic;
    // CWindow::domodal 0x100e0de0 (no Tick), Czarodzieje.exe's loop 0x406bf0 and mouse 0x4072c0
    g.windowDomodal = true;
    g.mouseDirect = true;
    // the window procedure 0x406a00: WM_KEYDOWN / WM_KEYUP -> CKeyboard::tick 0x10030f70 (keyboard_ric.cpp)
    g.keyMessage = keyboardTickRic;
    // CWindow::OnActivateApp 0x100e1600: no same state test
    g.activateAppAlways = true;
    // CHotSpot::OnLButtonDown 0x1002e670: EndActiveCursor for a hotspot with the active cursor
    g.hotspotDownEndsCursor = true;
    // CWindow::OnMouseMove 0x100e0f00 / OnLButtonDown 0x100e0f70: riwc's (0x100e9c70 / 0x100e9ce0) once the offsets
    // are masked: the listeners whatever the hotspots gave, the hotspot result returned
    g.mouseListenersUngated = true;
    // CWindow::registerMouseListener 0x100e1fc0: riwc's 0x100eabb0 (no duplicate test)
    g.mouseListenerDuplicates = true;
    // CMC_Keyboard::getKeySignal 0x1007a890: no digit names
    g.keySignalNoDigits = true;
    // CMC_ObjectsContainer::resolve 0x100870b0 / resolveObjects 0x10087f10: riwc's (0x1008ee40 / 0x1008fcf0) once the
    // offsets are masked, no GRBUFFER, INTERNET, and no MOVIE; MOUSE, KEYBOARD, CANVAS_OBSERVER always made new
    g.noGrBufferInternet = true;
    g.noMovieType = true;
    g.inputObjectsAlwaysNew = true;
    // CMC_ObjectsContainer::getGraphicsObjectName 0x10086ec0: riwc's 0x1008ec50
    g.graphicsNameNoCanvasNoParent = true;
    // CMC_Object's table (behaviourpairs_riwc_ric.cpp, riwc's): addBehaviour 0x10085180, onSignal 0x100847c0 / 0x100846f0;
    // the latter without the +0x20 test
    g.behaviourPairs = &behaviourPairsRiwc;
    g.signalNullBehaviourCalls = true;
    // CUnit6::startMusic(char*) 0x100decb0; CWindow::StartMusic 0x100e1780 is riwc's 0x100ea540 (the folder with a
    // '\' put between, the bool not read)
    g.unitMusicNoForce = true;
    // CMC_Joystick: no poller in ric either (CMC_Application::domodal 0x1003f2a0 ticks CMC_Joystick::singleton, vt 0x9c;
    // ric-scene's applicationDomodalRic). no RiC script makes a JOYSTICK
    g.joystickSingleton = true;
    // ctors 0x10078f70 / 0x10079000, initialize 0x10078ed0, tick 0x100794e0, ~CMC_Joystick 0x10079460, runner 0x10079f20
    // (objects/joystick.cpp); getPosition 0x10079e20: riwc's constant (fmul [0x1010d000], 19 00 19 00 19 00 89 3f)
    g.joystickDirect = true;
    g.joystickPosition = joystickPositionRiwc;

    // the open GameProfile fields whose ric functions read as riwc's once the offsets
    // and the vtable slots are masked (the owning groups may refine them)
    // CMC_Canvas_Runner::save 0x100570f0 / CMC_CanvasObserver_Runner::save 0x10059850: riwc's (savescale_riwc_ric.cpp;
    // the scale test fcomp / test ah, 0x40 at 0x10057291 and 0x100599fa, Scale 0x1002bd30)
    g.canvasSaveScaleDbl = objects::canvasSaveScaleRiwc;
    g.observerSaveScaleDbl = objects::observerSaveScaleRiwc;
    // CMC_System_Runner 0x100a81a0 / prepareMthHashSet 0x100a7160 have no GETFOLDERLOCATION (no getFolderLocation in
    // PIKLIB8), as riwc's: null, the name goes to runnerLacks
    g.folderLocation = nullptr;
    // CSound4::pause 0x100d0890 = riwc 0x100d98b0: rikn's, no buffer test
    g.soundPause = soundPauseRikn;
    // CMC_CanvasObserver::getGraphicsAt 0x10058f80 = 0x1005e230
    g.graphicsAtOwnContainer = true;
    // CMC_Animo::onRelease 0x100359c0 = 0x1003adb0
    g.animoReleaseFalse = true;
    // CMC_Text 0x100a8800 / CText6::setText 0x100d8810 = 0x100b0f60 / 0x100e0ef0 (and no "HYPERTEXT" in PIKLIB8)
    g.textNoHypertext = true;
    // CMC_Mouse 0x1007c060, onMouseMove 0x1007c530, onClick 0x1007c620, onRelease 0x1007c7a0, onDblClick 0x1007c910
    g.mouseNoActiveRect = true;
    // CSurface::Blt 0x100d7440, CWindow::CreateSurface 0x100e0ad0 = riwc's: no CSecondaryDisplay
    g.noSecondaryDisplay = true;
    // CPattern::add 0x100c3060 = 0x100cbfd0
    g.patternAddNoNullCheck = true;
    // CGraphicsObject::isNear 0x10029ae0 = 0x1002e2d0, testHit 0x1002cf20 = 0x10031890
    g.isNearNanTrue = true;
    g.testHitAlwaysAlpha = true;
    // CMC_Button(container, element) 0x10051b80 = 0x10057000
    g.buttonNoCtorSyn = true;
    // CGraphicsObject::__get_pixel_size 0x10025e90, CAnimo6::isAt 0x1000d870, CSimpleFont6::setColor 0x100ce910,
    // CMC_CanvasObserver::getBehavioursList 0x100587b0 / CRefreshScreen::Redraw 0x100ca210: the same code as riwc's
    g.pixelSizeAlways2 = true;
    g.animoIsAtAbsolute = true;
    g.fontClipThroughRedraw = true;
    g.noInitialUpdated = true;
}

}
