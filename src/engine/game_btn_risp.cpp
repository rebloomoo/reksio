// risp-btn's fields of risp's row: what PIKLib61.dll (RiSP-piklib61) does in the files risp-btn owns, read with rea
// ghidra against the twins. every field this group answers is set
// here, also where risp's answer is another game's, as the row starts from the defaults
#include "engine/game.h"
#include "engine/input.h"
#include "engine/game_riwc.h"
#include "objects/button.h"
#include "objects/image.h"

namespace bloomoo::engine {

void applyRispBtn(GameProfile& g) {
    // CMC_Button(CWindow*, CMC_Scene*, CMElement*) 0x1002c530: riu's order (RECT, new CButton(0xd8) 0x10010c20, the two
    // notifiers, Enable(ENABLE), +0xd1 DRAGGABLE, the unit, DRAG, GFXSTANDARD, SNDONMOVE / GFXONMOVE, GFXONCLICK with
    // SNDONMOVE's sound, +0x97 / +0x98 cleared, ACCENT), no PRIORITY and no SYN
    g.buttonCtorRiu = true;
    g.buttonCtorNoPriority = true;
    g.buttonNoCtorSyn = true;
    // CButton::Set 0x100119d0: the old standard unlinked, the new one linked, and with the rect empty CHotSpot::Set
    // 0x100232a0 (gfx, +0x44, +0x28) and Accent 0x100128c0 inside the non null branch; no alpha flag
    g.buttonSetNoAlpha = true;
    g.buttonSetAccentNeedsGfx = true;
    // CButton::Force 0x10011c60 = riu 0x100127c0 = ric 0x10014c00 (masked)
    g.buttonForce = objects::buttonForceRic;
    // CButton::Enable 0x10012dc0 = riu 0x10013080 (masked): no EndActiveCursor of its own
    g.buttonNoEndCursor = true;
    // CButton::DisableButVisible 0x10012da0: +0x24 and CHotSpot::Enable(false) only
    g.buttonDisableButVisibleBare = true;
    // the button's hotspot (vtable 0x10071418, made by 0x10011d80): OnLButtonUp 0x100126d0 shows the standard after
    // release and action while CControl::IsEnabled (vt 0x2c), as ric's; getPriority 0x10013120 from the standard
    g.buttonUpShowsStd = true;
    g.buttonPrioFromStd = true;
    // CMC_Button::onControl* 0x1002ce60 .. 0x1002cfe0, CMC_Mouse 0x10035870 .. 0x10035a70, CMC_Keyboard 0x10034fd0 /
    // 0x100350c0 / 0x100351b0: vt 0x38 with no flag test
    g.btnSignalsNoFlag = true;
    // CMC_Mouse 0x10035550 / CMC_Keyboard 0x10034a30: CMC_Object("Mouse", 0x64) / ("Keyboard", 0x65), no cursor read
    g.inputObjectsDllNames = true;
    g.mouseCtorNoPos = true;
    g.inputHandlersRisp = true;
    // CMC_Keyboard::getKeySignal 0x10034ce0: riu's codes and names (mixed case in 6.1: "Enter", "LCtrl", ...)
    g.keySignal = keySignalNameRiu;
    // CMC_Mouse_Runner::run 0x10035f20 "move": getPosX 0x10035820 for both sums, as ric's
    g.mouseMoveTwiceX = true;
    g.btnRunner = objects::btnRunnerRisp;
    // risp-btn2 (objects/image_risp.cpp):
    // CMC_Image_Runner::run 0x100333a0: SHOW / HIDE through CImage::show 0x10024320 / hide 0x10024380, LOAD in place
    // (vt 0x90) then Visible(1), SETCLIPPING of a name with no null test, SETSCALEFACTOR into +0x60 / +0x64
    g.imageRunner = objects::imageRunnerRisp;
    // CMC_CanvasObserver_Runner::run 0x1002dc80: GETGRAPHICSAT's "" for none, its own scene, min / max from 4
    g.observerRunner = objects::observerRunnerRisp;
    // CMC_Image 0x100326a0: no mouse, no ASBUTTON; onCollision 0x10033180 plain with no parameters
    g.imageNoMouse = true;
    g.imageCollisionOwn = objects::imageCollisionRisp;
    // the ctor's second Load of a PRELOAD TRUE image (0x10032a10), as riu's
    g.imagePreloadReloads = true;
    // CImage::Load(CXString, bool) 0x10023bb0: no name test; a missing file to QuitOnError 0x10063430, which quits
    g.imageNameIsImg = objects::imageNameIsImgRisp;
    // (the missing file's box and quit: GameProfile::quitOnError, core's quitOnErrorRisp)
    // CMC_Image_Runner::run 0x100333a0 getAlpha: the signed byte at +0xbc + x + Width() * y; getPixel: the word at
    // GetDataPtr (vt 0x20) + 2 * (x + Width() * y); no box test, as riu's
    g.imageAlphaNoBox = true;
    // CMC_Scene::monitorCollisions 0x1003ad80 (no +0x140 test, no flag), the runner's monitorCollision /
    // removeMonitorCollision (scene vt 0x6c / CMC_Image vt 0x3c only) and CGraphicsObject::SetPosition 0x10020b70
    // (the inspector's vt 0x24 always): as riu's
    g.imageMonitorNoFlag = true;
    // the runner's LOAD (0x100335ee): Load(name, true) on the IMAGE's own CImage
    g.imageLoadInPlace = true;
    // CMC_Image 0x100326a0 with no resources manager: CResourcesManager::add 0x1004d980 with a null this (0x100329c1)
    g.imageNullResourcesAdd = true;
    // CGraphicsObject::isNear(CXRect, int) 0x100208f0: FCOMPP, test ah 0x41, jz: a NaN ratio is near
    g.isNearNanTrue = true;
    // CXRect::IsInRect(CXPoint) 0x1004b1e0 (IsInRect(int, int) 0x1004b210 calls it): JL x0 / JG x1 / JL y0 / JG y1,
    // the right and bottom edges inside, as riu's. its user here, CMC_Image's mouse handlers, does not exist in risp
    g.inRectInclusive = true;
    // no CMC_Image::done (CMC_Object::done 0x10036f00 in the vtable), ~CMC_Image 0x10032fe0, clone `return 0`
    g.imageDone = objects::imageDoneRisp;
    g.imageDtorOwn = objects::imageDtorRisp;
    g.imageInitVisibility = objects::imageInitVisibilityRisp;
    g.imageCloneNull = true;
    // CMC_CanvasObserver 0x1002d7e0: getBehavioursList 0x1002d930 has the six names ONINIT ONDONE ONSIGNAL
    // ONINITIALUPDATE ONUPDATE ONUPDATED (riu's six); the three handlers 0x1002da90 / 0x1002dac0 / 0x1002daf0 with no
    // flag test, CRefreshScreen::notify 0x1004c7a0 codes 0..2
    g.canvasObserverSixSignals = true;
    g.observerEventsRisp = true;
    // risp-btn3a:
    // CImageFile::Load 0x100243f0: "tga" a new CTarga(window, name) 0x100574e0, "bmp" a new CXBitmap(window, name)
    // 0x10010af0 (no load: the CGraphicsObject ctor only), "img" CImage(window, name) 0x10023630, "psd", "ann"; no
    // "jpg" (the null object, SetBackground 0x1004c8f0's LastError through it); CTarga::Load(CXString) 0x10057630:
    // a file that does not open goes to QuitOnError
    g.imageFileTgaBmp = true;
    g.imageFileRisp = true;
    // CTarga::Load(CFile*) 0x10057580 = riu 0x10097930 (masked; the error through CError::operator<< 0x1001a220)
    g.targaLoad = formats::targaLoadRiwc;
    // CImage::Load3 0x10023f80: no LZW branch
    g.nviNoLzw = true;
    // the runner slot (risp-int): BUTTON / MOUSE / KEYBOARD, IMAGE and CANVAS_OBSERVER; a name no chain compares goes
    // to CMC_Runner::run by risp-scene's runMethodRisp
    g.runnerRisp[6] = objects::runnerRispBtn;
}

}
