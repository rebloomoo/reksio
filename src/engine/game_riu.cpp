// riu: RiU-piklib71 (Reksio i UFO): PIKLIB71.dll (vc6, linked 2003-04-08, sha256 b213bb58..), ReksioUfo.exe and
// Matrix.dll. the row starts from the key and the fields the shared code calls without a
// null test, and each port group fills its own through applyRiu<Group> (game_<group>_riu.cpp), in the order the
// port waves merged (riu-int): core, scene, animo, seq, text, coll, btn and plug
#include "engine/game.h"
#include "engine/game_animo_riu_risp.h"
#include "engine/game_btn_riu.h"
#include "engine/game_coll_riu.h"
#include "engine/game_scene_riu.h"
#include "engine/game_seq_riu.h"
#include "engine/game_text_riu.h"
#include "crt/msvcrt_xp.h"
#include "engine/input.h"
#include "engine/runners_riwc_ric.h"
#include "objects/database.h"
#include "script/methodids.h"

#include <cstring>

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
void applyRiuPlug(GameProfile& g);

namespace {

// every prepareMthHashSet of PIKLIB71 against the port's tables, each group's runners: scene's CMC_Runner and the
// other runners' names (script/methodids_riu.cpp), seq's SEQUENCE / SOUND, text's TEXT / FONT / EDITBOX / DIALOG,
// coll's ARRAY, BUTTON, GROUP, SYSTEM, TIMER, VARIABLE, btn's BUTTON, MOUSE, KEYBOARD, IMAGE, CANVAS_OBSERVER,
// NETCLIENT, NETSERVER, and animo's CMC_Animo_Runner::prepareMthHashSet 0x10030900 (asked for ANIMO only)
bool runnerLacksRiuAll(int type, const std::string& m) {
    if (runnerLacksRiuScene(type, m) || runnerLacksRiuSeq(type, m) || runnerLacksRiuText(type, m) ||
        runnerLacksRiuColl(type, m) || runnerLacksRiuBtn(type, m))
        return true;
    const char* runner = script::runnerName(type);
    return runner && std::strcmp(runner, "Animo") == 0 && animoLacksRiu(m);
}

GameProfile makeRiu() {
    // what the shared code calls without a null test, set before the groups, which answer each from PIKLIB71 and
    // overwrite it (animo's blendAlpha16, blit, frameOffset; btn's imageNameIsImg; seq's soundPause; coll's
    // databaseAddName). cxAppendAt stays rikn's: CXString::operator+=(CXString&) 0x100938b0 reads as WC's (riu-scene)
    GameProfile g{.key = "riu",
                  .crt = &crtMsvcrtXp,
                  .blendAlpha16 = gfx::blendAlpha16Riwc,
                  .blit = gfx::blitRiwc,
                  .imageNameIsImg = imageNameIsImgRikn,
                  .frameOffset = objects::frameOffsetRikn,
                  .soundPause = soundPauseRikn,
                  .databaseAddName = objects::parameterStringName,
                  .cxAppendAt = objects::cxAppendAtRikn};
    applyRiuCore(g);
    applyRiuScene(g);
    applyRiuAnimo(g);
    applyRiuSeq(g);
    applyRiuText(g);
    applyRiuColl(g);
    applyRiuBtn(g);
    applyRiuPlug(g);
    // applyRiuScene set its own runnerLacks; the row asks every group's
    g.runnerLacks = runnerLacksRiuAll;
    // riu-int: CMC_Keyboard 0x10057580 .. 0x10058620 (re-filed to core by riu-scene-lwB): onKeyDown 0x10057e60 /
    // onKeyUp 0x10058030 with no enabled test and no latest key, getKeySignal 0x10057ac0's table
    g.keyboardRiu = true;
    g.keySignal = keySignalNameRiu;
    // riu-int against main's dll ports (1547f80): the FILTER fades FADEOUT 0x1001bbd0 / FADEINOUT 0x1001bc70 are riwc's
    // 0x1001ff40 / 0x1001fff0 listing for listing (fcomp, test ah 0x41 / 0x40, masked addresses; only the record's
    // offsets differ), with MSVCRT.DLL's _ftol (0x100a7db0, the import riwc's 0x10100f1a jumps to): their fields. the
    // STATICFILTER ROTATE kernel 0x10026b70 is not riwc's (staticRotateRiu stays), PIKLIB71 has no "ONEATTIME" string
    // (staticFilterRiu's keys stay, not staticFilterKeysRiwcRic); CMC_Vector's length is the fsqrt instruction (riu-coll's
    // LEN / NORMALIZE, vector_riu.cpp), so Vector::len takes it too
    g.filterFtol = riwc::crt::ftol;
    g.dynFilterRiwcRic = true;
    g.vectorFsqrt = fsqrtRiwcRic;
    // s67_Wyscigi's players 2 to 4 (ARRKEYSACCEL / RIGHT / LEFT by VARPLAYER, s67_Wyscigi.cnv __INIT__: S X Z, J M N,
    // 8 6 4): only player 0 is a human one (VARNUMPLAYERS stays 1, s67_Wyscigi.cnv:23..25, CONDHUMANORAI), so no
    // buttons for them, the stick stays; the keyboard keeps them
    g.touchKeysHidden = [](const std::string& scene) -> const char* {
        std::string s = scene;
        for (auto& c : s) c = (char)std::toupper((unsigned char)c);
        return s == "S67_WYSCIGI" ? "SXZJMN864" : nullptr;
    };
    // and the stick for player 0, whose keys the race reads only through those arrays (UP accelerates, RIGHT and
    // LEFT steer: ARRKEYSACCEL / RIGHT / LEFT ^GET(0)), which keyuse.cpp cannot follow
    g.touchKeysShown = [](const std::string& scene) -> const char* {
        std::string s = scene;
        for (auto& c : s) c = (char)std::toupper((unsigned char)c);
        return s == "S67_WYSCIGI" ? "UP,RIGHT,LEFT" : nullptr;
    };
    // the workshop's blueprint (s21_0_Warsztat.cnv: ANIMOPROJEKT, SETASBUTTON(TRUE,TRUE) in ONINIT, no ONCLICK
    // handler): PROJEKT.ANN's ONFOCUSON opens it on the hover, its ONCLICK folds it. a tap is a move and then a click,
    // so it opened and folded at once; on the touch screen a tap opens it and the next folds it
    g.touchToggleAnimo = [](const std::string& scene) -> const char* {
        std::string s = scene;
        for (auto& c : s) c = (char)std::toupper((unsigned char)c);
        return s == "S21_0_WARSZTAT" ? "ANIMOPROJEKT" : nullptr;
    };
    g.cxStringVftable = 0x100b3264;
    return g;
}

}

// built on first use: other files' statics may ask game() before this file's are made (game.cpp)
const GameProfile& riuRow() {
    static const GameProfile g = makeRiu();
    return g;
}

const GameProfile& gameRiu = riuRow();

}
