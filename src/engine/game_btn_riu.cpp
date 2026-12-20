// the btn group's fields of riu's GameProfile (RiU-piklib71/PIKLIB71.dll, read with rea ghidra through the u7 job
// server). every field this group answers is set here,
// also where riu's answer is another game's, so the row does not depend on what it starts from
#include "engine/game_btn_riu.h"

#include "engine/game.h"
#include "objects/button.h"
#include "objects/image.h"
#include "objects/net_ric_riu.h"
#include "script/methodids.h"

#include <cstring>

namespace bloomoo::engine {

void applyRiuBtn(GameProfile& g) {
    // CMC_Button(CWindow*, CMC_Scene*, CMElement*) 0x10041570 (button_riu.cpp); no SYN in PIKLIB71
    g.buttonCtorRiu = true;
    g.buttonNoCtorSyn = true;
    // CButton::Set 0x10012660 / Accent(CGraphicsObject*) 0x10012d50: CHotSpot::Set(gfx, +0x38, +0x1c), no alpha flag
    g.buttonSetNoAlpha = true;
    // CButton::Force 0x100127c0 = ric 0x10014c00 (CGraphicsObject::IsVisible 0x10024c20 in place of the +0x138 read)
    g.buttonForce = objects::buttonForceRic;
    // CButton::clone 0x10013860 = ric 0x10015d10 (the layout 0xc lower from +0x74 on)
    g.buttonClone = objects::buttonCloneRicRiu;
    // CButton::Enable 0x10013080 / DisableButVisible 0x10012ff0 = ric's: CHotSpot::Enable only
    g.buttonNoEndCursor = true;
    // the button's own hotspot (vtable 0x100b4414, made by 0x100131b0): OnLButtonUp 0x10012c00 = ric 0x10015060
    g.buttonUpShowsStd = true;
    // CMC_Mouse 0x10058dd0: the element's name, no active rect and no +0x4d signal switch (onMouseMove 0x10059200,
    // onClick 0x100592e0, onRelease 0x10059450, onDblClick 0x100595b0 test the signal flag and +0x40 only), as rikn's
    // with SETACTIVERECT / ENABLESIGNAL never called
    g.mouseNoActiveRect = false;
    g.mouseCtorNoPos = true;
    g.btnRunner = objects::btnRunnerRiu;
    // CMC_Image::clone 0x10053c60 (objects/image.cpp)
    g.imageCloneRiu = true;
    // CMC_Image::done 0x10054280 (image_riu.cpp)
    g.imageDone = objects::imageDoneRiu;
    // CMC_Image 0x10052830: the second Load of a PRELOAD TRUE image (image.cpp)
    g.imagePreloadReloads = true;
    // CMC_Image_Runner::getAlpha 0x10054db0: the signed byte at +0x9c + x + Width() * y (vt 0x68), no box test
    g.imageAlphaNoBox = true;
    // CImageFile::Load 0x10029580 = ric 0x10030240: "tga" a CTarga, "bmp" a CXBitmap
    g.imageFileTgaBmp = true;
    // CImage::Load(CXString, bool) 0x10028c50 (image_riu.cpp): no ".IMG" test, the missing file to QuitOnError
    g.imageNameIsImg = objects::imageNameIsImgRiu;
    g.imageFileMissing = objects::imageFileMissingRiu;
    // CImage::Load(CFile*) 0x10028a60 = ric 0x1002f870 but for ric's second width store (+0x40, not kept here) and
    // DeCompress 0x10025590 called directly (ric: its vt 0x40): the header's +0x10 / +0x18 are not read
    g.imgHeaderNoCompression = true;
    // CXRect::IsInRect 0x10089ae0 / 0x10089b10 (x0 <= x <= x1, y0 <= y <= y1) in CMC_Image's mouse handlers
    g.inRectInclusive = true;
    // CRefreshScreen::getGraphicsAt 0x1008c640: the alpha by ClientCoords (vt 0x8c of CImage's vtable 0x100b4c38:
    // CGraphicsObject::ClientCoords 0x10024ae0) and CGraphicsObject::GetPixel(-1) 0x10024d70 as it indexes
    g.graphicsAtPixelIndexed = true;
    // CGraphicsObject::isNear 0x100249e0 = ric 0x10029ae0 = riwc 0x1002e2d0: a NaN ratio is near
    g.isNearNanTrue = true;
    // CMC_CanvasObserver_Runner::getGraphicsAt 0x10044e30 -> 0x10044a30: the screen's vt 0x98, then
    // CMC_Scene::getGraphicsObjectName on the observer's own scene (+0x40), "NULL" for none, as riwc / ric
    g.graphicsAtOwnContainer = true;
    // CMC_NetServer 0x1005c230 / CMC_NetClient 0x1005ab50 over CNetworkServer / CNetworkClient on DirectPlay, as ric's
    // (their runners' names are ric's: prepareMthHashSet 0x1005cde0 / 0x1005b5a0). unreachable in riu: no script
    // has a NETCLIENT or NETSERVER
    // wave 3: CImage::Save 0x10029000 / 0x10029410 (no crop), CMC_Image_Runner::load 0x100547a0, the monitor flag
    // (0x10054ce0, 0x10054d40, CMC_Scene::monitorCollisions 0x10067130, CGraphicsObject::SetPosition 0x10024c20),
    // ~CMC_Image 0x10053190, the null resources manager of 0x10052830, getGraphicsAt's 4 arguments 0x10044e30
    g.imageSaveNoCrop = true;
    g.imageLoadInPlace = true;
    g.imageMonitorNoFlag = true;
    g.imageDtorTeardown = true;
    g.imageNullResourcesAdd = true;
    g.graphicsAtMinMaxFrom4 = true;
    // wave 4: riu's own paths of getPlayerName, onHostResponse, disconnect and stop (net_riu.cpp)
    g.netServerOwn = objects::netric::makeServerRiu;
    g.netClientOwn = objects::netric::makeClientRiu;
}

namespace {
struct Lack {
    const char* runner;  // the runner's table, as methodids.cpp names it
    const char* name;
};
// CMC_Button_Runner::prepareMthHashSet 0x10043710 (1..12), CMC_Mouse_Runner's 0x10059ff0 (1..11),
// CMC_Keyboard_Runner's 0x100588a0 (1..4, 6), CMC_Image_Runner's 0x100551c0 (1, 2, 5..9, 15..18, 23, 24, 26..28,
// 32..34, 36, 37, 40, 41, 48..51), CMC_CanvasObserver_Runner's 0x10045270 (1..7), CMC_NetClient_Runner's 0x1005b5a0
// and CMC_NetServer_Runner's 0x1005cde0 (ric's names)
const Lack kLacks[] = {
    {"Button", "GETSTD"},
    {"Button", "GETONMOVE"},
    {"Button", "GETONCLICK"},
    {"Button", "SYN"},
    {"Mouse", "CLICK"},
    {"Mouse", "ENABLESIGNAL"},
    {"Mouse", "DISABLESIGNAL"},
    {"Mouse", "MOUSERELEASE"},
    {"Mouse", "SETCLIPRECT"},
    {"Mouse", "LOCKACTIVECURSOR"},
    {"Mouse", "ISLBUTTONDOWN"},
    {"Mouse", "ISRBUTTONDOWN"},
    {"Mouse", "SETACTIVERECT"},
    {"Keyboard", "ISENABLED"},
    {"Keyboard", "GETLATESTKEYS"},
    {"Image", "SAVE"},
    {"Image", "SETANCHOR"},
    {"Image", "FLIPH"},
    {"Image", "FLIPV"},
    {"Image", "RESETFLIPS"},
    {"Image", "DRAWONTO"},
    {"Image", "RESETPOSITION"},
    {"Image", "SETRESETPOSITION"},
    {"Image", "ISAT"},
    {"Image", "GETOPACITY"},
    {"Image", "GETSLIDECOMPS"},
    {"Image", "GETCOLORAT"},
    {"Image", "GETCOLORRAT"},
    {"Image", "GETCOLORGAT"},
    {"Image", "GETCOLORBAT"},
    {"Image", "MERGEALPHA2"},
    {"Image", "REPLACECOLOR"},
    {"Image", "GETPRIORITY"},
    {"CanvasObserver", "SAVE"},
    {"CanvasObserver", "ENABLENOTIFY"},
    {"CanvasObserver", "REDRAW"},
    {"CanvasObserver", "GETBPP"},
    {"CanvasObserver", "PASTE"},
    {"CanvasObserver", "GETGRAPHICSAT2"},
    {"NetClient", "SENDVARIABLE"},
    {"NetClient", "SENDTEXT"},
    {"NetClient", "SENDBEHAVIOUR"},
    {"NetClient", "GETLATESTTEXT"},
    {"NetServer", "GETLOGGEDPLAYERNAME"},
    {"NetServer", "GETPLAYERNAME"},
    {"NetServer", "GETPLAYERSNO"},
    {"NetServer", "SENDVARIABLE"},
    {"NetServer", "SENDTEXT"},
    {"NetServer", "SENDBEHAVIOUR"},
    {"NetServer", "GETLATESTTEXT"},
};
}

bool runnerLacksRiuBtn(int type, const std::string& m) {
    const char* runner = script::runnerName(type);
    if (!runner) return false;
    for (const Lack& l : kLacks)
        if (m == l.name && std::strcmp(runner, l.runner) == 0) return true;
    return false;
}

}
