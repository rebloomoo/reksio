// ric's GameProfile values of the img group: what PIKLIB8.dll (RiC-Patched) does in the IMAGE, CANVAS,
// CANVAS_OBSERVER, PATTERN, VIRTUALGRAPHICSOBJECT and SCROLL classes and the DATABASE runner, read with rea ghidra
// against riwc, N and W. riccore calls applyRicImg on the ric row.
// every field the group answers is set here, also where ric's answer is riwc's or rikn's, so the row does not depend
// on what it starts from. where ric's function decompiles as riwc's the hook is riwc's own, taken from its row
#include "engine/game_img_ric.h"
#include "engine/game.h"
#include "engine/game_riwc.h"
#include "objects/database.h"
#include "objects/image.h"
#include "objects/savescale_riwc_ric.h"

namespace bloomoo::engine {

void applyRicImg(GameProfile& g) {
    // CImage::Load(CXString, bool) 0x1002fb10: CXString::endsWith(".IMG"), as rikn / riwc
    g.imageNameIsImg = imageNameIsImgRikn;
    // CMC_Canvas_Runner::save 0x100570f0 / CMC_CanvasObserver_Runner::save 0x10059850 = riwc 0x1005c500 / 0x1005eb00
    // (only the vtable slots moved): the scales as doubles into CGraphicsObject::Scale 0x1002bd30 (= riwc's)
    g.canvasSaveScale = nullptr;
    g.observerSaveScale = nullptr;
    g.canvasSaveScaleDbl = objects::canvasSaveScaleRiwc;
    g.observerSaveScaleDbl = objects::observerSaveScaleRiwc;
    // CMC_CanvasObserver::getGraphicsAt 0x10058f80 = riwc 0x1005e230: the name in the observer's own container
    g.graphicsAtOwnContainer = true;
    // CMC_CanvasObserver::getBehavioursList 0x100587b0 and CRefreshScreen::Redraw 0x100ca210 = riwc's: eight names,
    // no observer slot 1
    g.noInitialUpdated = true;
    // CImageFile::Load 0x10030240 = riwc 0x10034ee0: tga a CTarga, bmp a CXBitmap (the CXBitmap ctors 0x10014180 ..
    // 0x10014280 and CTarga's 0x100d8090 / 0x100d8110 = riwc's). CTarga::Load(CFile*) 0x100d8220 is the gfx group's
    // targaLoad. CTarga::Load(CXString) 0x100d82c0 calls QuitOnError only for a +8 that is always 0 there
    g.imageFileTgaBmp = true;
    // CPattern::add 0x100c3060 = riwc 0x100cbfd0: no null test of the graphics object
    g.patternAddNoNullCheck = true;
    // CGraphicsObject::isNear 0x10029ae0 = riwc 0x1002e2d0: a NaN ratio is near
    g.isNearNanTrue = true;
    // CMC_Image_Runner::getSlideComps 0x10075520 = riwc 0x1007a4d0 (msvcrt.dll's _CIcos / _CIsin and _ftol in both)
    g.imageSlideComps = imageSlideCompsRiwc;
    // CMC_Scroll::invalidate 0x1009a090 = riwc 0x100a3090 (unreachable in ric: SCROLL has no INVALIDATE name and
    // CMC_Scroll::add 0x1009a820 is its only caller)
    g.scrollInvalidateAppends = true;
    // CMC_Database_Runner::add 0x1005fbf0 = riwc 0x10064d90, which riwc's row leaves null (no riwc script calls it):
    // getName of getParameterString's variable, rikn's 0x10051220
    g.databaseAddName = objects::parameterStringName;

    // ric's own
    g.imgHeaderNoCompression = true;                     // CImage::Load(CFile*) 0x1002f870
    g.imageFileMissing = objects::imageFileMissingRic;  // CImage::Load(CXString, bool) 0x1002fb10
    g.imageDone = objects::imageDoneRic;                // CMC_Image::done 0x10073020
    g.imageAnchorCornersOnly = true;                    // CMC_Image_Runner::setAnchor 0x10074e40
}

}
