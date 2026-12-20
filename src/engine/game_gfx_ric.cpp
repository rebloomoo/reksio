// ric's GameProfile values of the gfx group: what PIKLIB8.dll (RiC-Patched) does in the animo, graphics object,
// format and refresh screen code, read with rea ghidra against N, W and riwc. riccore calls applyRicGfx on the ric row. every function named here lives in a shared file (no _riwc
// file): ric and riwc decompile the same there
#include "engine/game_gfx_ric.h"
#include "engine/game.h"
#include "engine/dllmisc.h"
#include "engine/game_riwc.h"
#include "formats/ann_riwc.h"

namespace bloomoo::gfx {
uint16_t blendAlpha16Riwc(uint16_t d, uint16_t s, uint8_t a);
void blitRiwc(Surface& dst, const formats::Bitmap& src, int dx, int dy, uint8_t opacity, const Rect* clip);
}

namespace bloomoo::engine {

void applyRicGfx(GameProfile& g) {
    // as riwc: __copy_alpha16 0x10026210 and CGraphicsObject::redraw 0x1002aa60 / copyToCanvas 0x10025a20 (the pixel
    // size 2 inlined where riwc calls __get_pixel_size 0x10025e90, which is mov eax, 2 in both)
    g.blendAlpha16 = gfx::blendAlpha16Riwc;
    g.blit = gfx::blitRiwc;
    g.pixelSizeAlways2 = true;
    // CAnimo::SetEventFrame 0x10007450: the offsets added once (rikn's), +0xf8 only while it is 0xff
    g.frameOffset = objects::frameOffsetRikn;
    g.frameOpacityOnlyWhenUnset = true;
    // no frame extra block, no tickBack, no rotozoom and no ROTATERZ in PIKLIB8 (none exported, Load3 0x1000a9d0
    // keeps the +4 block as bytes only)
    g.frameExtra = nullptr;
    g.rotozoom = nullptr;
    g.turnFrame = nullptr;
    g.animoRotateRZ = nullptr;
    // CAnimo6::isAt 0x1000d870, CMC_Animo::onRelease 0x100359c0
    g.animoIsAtAbsolute = true;
    g.animoReleaseFalse = true;
    // CColor::Convert 0x100182a0 / GetInBPP 0x10018340 (engine/dllcolor.cpp)
    g.colorConvert = colorConvertRiwc;
    g.colorGetInBPP = colorGetInBPPRiwc;
    // CTarga::Load(CFile*) 0x100d8220
    g.targaLoad = formats::targaLoadRiwc;
    // CAnimo::Load3 0x1000a9d0 / Save3 0x1000b590: the frame record's +4 block
    g.annLoadExtra = formats::annLoadExtraRiwc;
    g.annSaveExtra = formats::annSaveExtraRiwc;
    // CBackgroundManager::Redraw 0x100c8de0: mode 3's block 0x100c949b is one blit of (px, py, px + sw, py + sh)
    g.bkgMode3Single = true;
    // softedge: the refresh regions in strict mode, riwc's model (gfx/refreshregion_riwc_ric_riu_risp.cpp): __redraw
    // 0x100c9cc0, the region add 0x100c8140 (riu's split), Invalidate() 0x1002b500 (slot 0x100) with its +0x11c,
    // CBackgroundManager::Redraw 0x100c8de0 per region; the exe's WM_ACTIVATEAPP (0x406a00) invalidates the screen
    g.refreshRegions = 3;
    g.regionActivateInvalidates = true;
    // CMC_Animo_Runner isPlaying 0x10038040 / setOpacity 0x100396d0 (riwc's too)
    g.animoIsPlayingByName = true;
    g.animoOpacityNoMod = true;

    // ric's own
    g.animoDoneNoClear = true;     // CMC_Animo::done 0x10035ba0
    g.animoDoneUnregistersAlways = true;  // the same function: vt 0x90 on every path (ricint)
    g.animoPlayNoNotifier = true;  // CMC_Animo_Runner::play 0x10037e60
    g.animoPanBy400 = true;        // CMC_Animo_Runner::setPanning 0x100397c0
    g.animoAnchorCorners = true;   // CMC_Animo_Runner::setAnchor 0x10039880
    g.cropNoClamp = true;          // CGraphicsObject::crop 0x10028d10
    g.mergeAlphaPlain = true;      // CGraphicsObject::mergeAlpha 0x1002c2f0
    g.deCompressNoJpeg = true;     // CGraphicsObject::DeCompress 0x1002b7b0
    g.bkgMode3Fits = true;         // CBackgroundManager::checkScrollMode 0x100c8c80
}

bool animoLacksRic(const std::string& m) {
    // prepareMthHashSet 0x1003a0e0's 64 names against the port's ANIMO names (objects/animo.cpp isAnimoMethod)
    static const char* const kLacks[] = {"GETANCHOR", "GETENDX", "GETENDY", "GETEVENTNUMBER", "GETFPS", "REPLACECOLOR",
                                         "ROTATERZ"};
    for (const char* l : kLacks)
        if (m == l) return true;
    return false;
}

}
