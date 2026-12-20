// risp: RiSP-piklib61 (Reksio i Skarb Piratów): PIKLib61.dll (vc6, linked 2002-10-03, sha256 694ce89d..) and
// ReksioPiraci.exe. the row starts from the key and the fields the shared code calls
// without a null test, and each port group fills its own through applyRisp<Group> (game_<group>_risp.cpp), in the
// order the port waves merge: core, scene, animo, seq, text, coll, btn and plug
#include "engine/game.h"
#include "objects/database.h"

namespace bloomoo::gfx {
uint16_t blendAlpha16Riwc(uint16_t d, uint16_t s, uint8_t a);
void blitRiwc(Surface& dst, const formats::Bitmap& src, int dx, int dy, uint8_t opacity, const Rect* clip);
}

namespace bloomoo::objects {
void frameOffsetRikn(int& px, int& py, int&, int&, int dx, int dy);
int cxAppendAtRikn(const CxBuf& acc);
}

namespace bloomoo::engine {

void soundPauseRikn(SoundPlayer& p);

namespace {

GameProfile makeRisp() {
    // stand-ins until the owning group answers them from PIKLib61 (the shared code calls these without a null test):
    // animo's blendAlpha16, blit, frameOffset; btn's imageNameIsImg; seq's soundPause; coll's databaseAddName; scene's
    // cxAppendAt. each is riu's start, the nearest dll
    GameProfile g{.key = "risp",
                  .crt = &crtMsvcrtXp,
                  .blendAlpha16 = gfx::blendAlpha16Riwc,
                  .blit = gfx::blitRiwc,
                  .imageNameIsImg = imageNameIsImgRikn,
                  .frameOffset = objects::frameOffsetRikn,
                  .soundPause = soundPauseRikn,
                  .databaseAddName = objects::parameterStringName,
                  .cxAppendAt = objects::cxAppendAtRikn};
    applyRispCore(g);
    applyRispScene(g);
    applyRispAnimo(g);
    applyRispSeq(g);
    applyRispText(g);
    applyRispColl(g);
    applyRispBtn(g);
    applyRispPlug(g);
    applyRispInt2a(g);
    applyRispInt2b(g);
    g.cxStringVftable = 0x100734d4;
    g.varDoublePastSlot = true;
    g.runnersOwnScene = true;
    g.systemObjectName = "System";
    return g;
}

}

// built on first use: other files' statics may ask game() before this file's are made (game.cpp)
const GameProfile& rispRow() {
    static const GameProfile g = makeRisp();
    return g;
}

const GameProfile& gameRisp = rispRow();

}
