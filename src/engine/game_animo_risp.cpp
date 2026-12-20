// risp-animo's fields of risp's row: what PIKLib61.dll (RiSP-piklib61) does in the files risp-animo owns, read with rea
// ghidra against the twins. PIKLIB71 is the nearest dll, so the
// row starts from riu's animo values (applyRiuAnimo, each read against its PIKLib61 row) and sets every field where
// PIKLib61 is not PIKLIB71
#include "engine/game.h"
#include "engine/game_animo_riu_risp.h"
#include "engine/game_animo_risp.h"
#include "engine/game_core_risp.h"
#include "objects/container.h"
#include "gfx/canvas.h"
#include "objects/animo.h"
#include "script/interp_risp.h"

#include <algorithm>

namespace bloomoo::objects {
bool animoRunnerRisp(Animo& an, script::Ctx& ctx, const std::string& m, script::Args& a,
                     script::Value& out);
}
namespace bloomoo::gfx {
void blitRisp(Surface& dst, const formats::Bitmap& src, int dx, int dy, uint8_t opacity, const Rect* clip);
}
namespace bloomoo::engine {

void applyRispAnimo(GameProfile& g) {
    applyRiuAnimo(g);
    // CBackgroundManager::Redraw 0x1004c310: no background (+0x24 null) skips the blits, no fault (riu's 0x1008afc0 reads
    // the null background's position)
    g.bkgRedrawNullSkip = true;

    // CImage::Load(CFile*) 0x100239f0: the PIK header's compression is not read, no size test (formats/image.cpp)
    g.imgPikRaw = true;

    // CMC_Animo_Runner::run 0x100266e0 (objects/animo_risp.cpp): STOP, ISPAUSED, GETALPHA, GETFRAMENAME, GETFRAMENO
    // and SETFRAME by name where it is not riu's, then riu's handlers
    g.animoRunner = objects::animoRunnerRisp;
    // CAnimo::Load(CXString) 0x10005e30: LastError set after the open (2000: no file) goes to CWindow::QuitOnError(this,
    // name) 0x10063430, core's quitOnErrorRisp: the box, then the CError type 1 posts the quit
    g.animoLoadError = [](objects::Animo& an) {
        objects::Container* c = an.container();
        if (engine::Engine* e = c ? c->engine() : nullptr) quitOnErrorRisp(*e, 2000, 1, an.fileName());
    };
    // the runner slot (risp-int): an ANIMO's names of CMC_Animo_Runner::run 0x100266e0
    g.runnerRisp[2] = [](objects::Object& o, script::Ctx& ctx, const std::string& m, script::Args& a,
                         script::Value& out) {
        auto* an = dynamic_cast<objects::Animo*>(&o);
        return an && objects::animoRunnerRisp(*an, ctx, m, a, out);
    };
    // CMC_Animo(CWindow*, CMC_Scene*, CMElement*) 0x100256e0: no ASBUTTON / ONFIRSTFRAME (riu's 0x1002bfe0 reads
    // them); no FPS either, as riu (animoNoFpsProperty)
    g.animoNoButtonProps = true;
    // CMC_Animo::onPlayableTick 0x10025ee0: onFrameChangedFrame^ + a named frame's name
    g.animoTickFrameName = true;
    // CMC_Animo::onCollision 0x10026190 / onCollisionFinished 0x10026330: onCollisionFinished^<event>^<other> first
    g.animoCollisionRisp = true;
    // CAnimo::Next 0x10007360 reads as riu's 0x10006f60 (the listings masked differ only in the layout and the image
    // id read for the return value, which nobody reads): the port's (rikn's) next. all of Prev 0x10007100 as well
    // CAnimo::Set(int) 0x1000a600: notify after the frame's size and position. SetEventFrame(int, int) 0x10006210 is
    // riu's 0x10006490 but for that call (animoSetEventFrameRaw, frameOffset and frameOpacityOnlyWhenUnset stay)
    g.animoSetNotifyLast = true;
    // CMC_Animo has no CMouseListener side (vtables, ~CMC_Animo 0x10025b70)
    g.animoNoMouse = true;
    // CAnimo::PlaySoundFX 0x10006970 and Load3 0x10009650's frame sounds: ';' picks a token with rand() on every play
    g.animoFrameSoundRisp = true;
    // CGraphicsObject::GetPixel(_channel, CXPoint) 0x10020cc0: past the plane the channel's byte (0xff for alpha)
    g.gfxPixelPastIsChannel = true;

    // CFrame::Redraw 0x100043e0: a frame of compression 4 decoded for its draw (DeCompressRLE2 0x10021c60) and its packed
    // buffers put back after it, +0xd4 4 again: the frame CAnimo::Set 0x1000a600 copies is always the packed one
    g.animoRleDrawnDecoded = false;

    // risp-animo2
    // CGraphicsObject::Redraw 0x100210a0: riu's kernels but __copy_blend16 0x1001ef80, an empty `return true`
    g.blit = gfx::blitRisp;
    // CAnimo6::Redraw 0x1000b120 keeps no drawn frame, risp has no CAnimo::GetPixel: the alpha is the current frame's
    g.animoAlphaCurrentFrame = true;
    // CGraphicsObject::mergeAlpha 0x10022350 / restoreAlpha 0x100222a0: no clamp, no size test, the save on this object
    g.mergeAlphaUnclamped = true;
    // CMC_Animo::getBehavioursList 0x10025c00: no ONFOCUSON / ONFOCUSOFF / ONCLICK / ONRELEASE
    g.animoBehavioursRisp = true;
    // CRefreshScreen::getGraphicsAt 0x1004d640: four arguments, no visibility test, the alpha always, the min / max hang
    g.canvasGraphicsAt = gfx::graphicsAtRisp;
    // __redraw 0x1004c9d0: the region list of FUN_1004bc60 and the background's rect list (not riu's splitting
    // add, no +0x108 branch); the regions emptied by __redraw itself
    g.refreshRegions = 1;
}

bool animoLacksRisp(const std::string& m) {
    // the 37 names CMC_Animo_Runner::run 0x100266e0 compares are script/methodnames_risp.cpp's (in its order); every
    // other name goes on to CMC_Runner::run 0x10037f60, which is risp-scene's
    const std::vector<std::string>* n = script::runnerNamesRisp(objects::TAnimo);
    return !n || std::find(n->begin(), n->end(), m) == n->end();
}

}
