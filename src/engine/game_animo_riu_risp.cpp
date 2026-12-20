// riu's GameProfile values of the animo group: what PIKLIB71.dll (RiU-piklib71) does in the animo, graphics object,
// format and refresh screen code, read with rea ghidra (job server u7) against WC, C, N and W
//. riucore calls applyRiuAnimo on the riu row, which starts from
// the defaults, so every field where riu is not rikn is set here, the ones riu shares with riwc / ric too
#include "engine/game_animo_riu_risp.h"
#include "engine/game.h"
#include "engine/dllmisc.h"
#include "engine/game_riwc.h"
#include "formats/ann_riwc.h"
#include "gfx/surface.h"

#include <set>

namespace bloomoo::gfx {
uint16_t blendAlpha16Riwc(uint16_t d, uint16_t s, uint8_t a);
void blitRiu(Surface& dst, const formats::Bitmap& src, int dx, int dy, uint8_t opacity, const Rect* clip);
}

namespace bloomoo::objects {
bool animoRunnerRiu(Animo& an, script::Ctx& ctx, const std::string& m, script::Args& a,
                    script::Value& out);
void animoDoneRiu(Animo& an);
}

namespace bloomoo::engine {

void applyRiuAnimo(GameProfile& g) {
    // CAnimo::Load(CXString) 0x10006040 (risp 0x10005e30): Flush (vt 0x44, 0x10004cd0; risp vt 0x40, 0x10004ab0) before
    // the open, Visible(true) (vt 0x40; risp vt 0x3c) after a load from the folder (rispalisada)
    g.animoLoadFlush = true;
    // CGraphicsObject::DeCompressRLE2 0x10025ee0 (risp 0x10021c60): no packed pointers kept
    g.gobjDecompressNoHold = true;
    // the frames' rle alpha streams as their readers see them (GameProfile::annRleAlpha); risp's own clears the
    // drawn-frame part (its CFrame::Redraw 0x100043e0 puts the packed buffers back after each draw)
    g.annRleAlpha = true;
    g.animoRleDrawnDecoded = true;
    // CMC_Scene::monitorCollisions 0x10067130 (risp 0x1003ad80): no once-only test
    g.sceneMonitorEveryCall = true;
    // as riwc: __copy_alpha16 0x10021630 (riwc's pixel step), __copy_blend16 0x100220d0 / __copy_alpha_blend16
    // 0x10021e80 (same-layout = WC); CGraphicsObject::Redraw 0x10025220 has no copyToCanvas (gfx/surface_riu_risp.cpp)
    g.blendAlpha16 = gfx::blendAlpha16Riwc;
    g.blit = gfx::blitRiu;
    // __get_pixel_size 0x10020ac0 is the switch (8 1, 15 / 16 2, 24 3), as rikn: pixelSizeAlways2 stays false
    // CAnimo::SetEventFrame 0x10006490: the frame record's offsets added to +0x74 / +0x78 once, the opacity
    // (+0xe0) only while it is 0xff, then the event's +0x36
    g.frameOffset = objects::frameOffsetRikn;
    g.frameOpacityOnlyWhenUnset = true;
    // no frame extra, rotozoom, tickBack or ROTATERZ in PIKLIB71 (none exported; Load3 0x100089d0 keeps the +4
    // block as bytes, as ric's)
    g.frameExtra = nullptr;
    g.rotozoom = nullptr;
    g.turnFrame = nullptr;
    g.animoRotateRZ = nullptr;
    // CColor::Convert 0x100147c0 same-layout = WC / C
    g.colorConvert = colorConvertRiwc;
    g.colorGetInBPP = colorGetInBPPRiwc;
    // CAnimo::Load3 0x100089d0 / Save3 0x100099c0 (nearest C): the frame record's +4 block
    g.annLoadExtra = formats::annLoadExtraRiwc;
    g.annSaveExtra = formats::annSaveExtraRiwc;
    // CMC_Animo_Runner isPlaying 0x1002f450 (= C but the slots): the event's name only
    g.animoIsPlayingByName = true;
    // setOpacity 0x100307a0: the byte straight in (animoRunnerRiu also takes the call)
    g.animoOpacityNoMod = true;
    // play 0x1002f280 (listing): getParameterString (vt 0x38), Play(CXString, 0) (vt 0xbc); no addNotifier
    g.animoPlayNoNotifier = true;
    // setPanning 0x10030840: (v - 400) * 3200 / 400, as ric
    g.animoPanBy400 = true;
    // CMC_Animo::onRelease 0x1002e370 (= WC but the slots)
    g.animoReleaseFalse = true;
    // CGraphicsObject::DeCompress 0x10025d30 (= C but the layout): no compression 5
    g.deCompressNoJpeg = true;
    // CTarga::Load(CFile*) 0x10097930 (= C but the layout; FlipH 0x10024ff0 the row swap)
    g.targaLoad = formats::targaLoadRiwc;

    // riu's own
    g.animoRunner = objects::animoRunnerRiu;  // CMC_Animo_Runner (objects/animo_riu_risp.cpp)
    g.animoDone = objects::animoDoneRiu;      // CMC_Animo::done 0x1002e530
    g.animoNoSignalEvent = true;              // no CMC_Animo::getSignalEvent
    g.animoCollisionNoArgs = true;            // onCollision 0x1002da70 / onCollisionFinished 0x1002dc80
    g.animoNoFpsProperty = true;              // CMC_Animo(CWindow*, CMC_Scene*, CMElement*) 0x1002bfe0
    g.animoSetEventFrameRaw = true;           // CAnimo::SetEventFrame 0x10006490, GetEventInfo, GetFrameInfo
    g.animoNoPlayableStatus = true;           // Play / Continue / StopNoNotify / Pause / Resume
    g.playableNotifyLive = true;              // CPlayable::notify 0x10086a00 (risp 0x10047c10)
    g.animoSetFpsRaw = true;                  // CAnimo::SetFPS 0x100038c0
    g.canvasRedrawRiu = true;                 // CRefreshScreen::Redraw 0x1008bf60
    g.refreshRegions = 2;                     // __redraw 0x1008ba60, CRefreshRegion add 0x1008a520
    g.gfxSaveNone = true;                     // CGraphicsObject::Save 0x10002b90 / 0x10038740
    g.collisionNotifyAlways = true;           // SetPosition / Move / SetGlobalPosition: no monitor flag
    g.bkgRedrawRiu = true;                    // CBackgroundManager::Redraw 0x1008afc0
    g.staticRotateRiu = gfx::rotateFilterRiu;    // the ROTATE static filter's kernel 0x10026b70
    g.waterTablesFsin = true;                 // the WATER filter's tables 0x10022ce0
    g.randomSoundIsPlaying = true;            // CRandomizedSound IsPlaying 0x10088f80
}

bool animoLacksRiu(const std::string& m) {
    // prepareMthHashSet 0x10030900's 53 names (SHOW .. SETFREQ, the DAT_ ones read with read_bytes) against the
    // port's ANIMO names (objects/animo.cpp isAnimoMethod)
    static const std::set<std::string> lacks = {
        "DRAWONTO",   "FLIPH",      "FLIPV",    "GETANCHOR", "GETENDX",     "GETENDY",  "GETEVENTNUMBER",
        "GETFPS",     "GETOPACITY", "GETPRIORITY", "ISAT",   "NPLAY",       "PLAYREVERSE", "REPLACECOLOR",
        "RESETFLIPS", "ROTATERZ",   "SETANCHOR", "SETFRAMENAME"};
    return lacks.count(m) != 0;
}

}
