// ric: RiC-Patched (Reksio i Czarodzieje): PIKLIB8.dll (vc6, linked 2004-05-19, sha256 5c81191c..), Czarodzieje.exe,
// World.dll and Sekai.dll. the row starts from the key and the
// fields no group answers, and each port group fills its own through applyRic<Group> (game_<group>_ric.cpp), in the
// order the port waves merged
#include "engine/game.h"
#include "engine/game_btn2_ric.h"
#include "engine/game_btn3_ric.h"
#include "engine/game_btn_ric.h"
#include "engine/game_coll_ric.h"
#include "engine/game_core_ric.h"
#include "engine/game_gfx_ric.h"
#include "engine/game_img_ric.h"
#include "engine/game_scene_ric.h"
#include "objects/collections.h"
#include "objects/container.h"
#include "objects/structure.h"
#include "objects/variable.h"
#include "script/methodids.h"

#include <cstring>

namespace bloomoo::engine {

void applyRicPlug(GameProfile& g);
void applyRicPort(GameProfile& g);

namespace {

// every prepareMthHashSet of PIKLIB8 against the port's tables: CMC_Runner's and the other runners' names
// (script/methodids_ric.cpp), the coll group's runners (game_coll_ric.cpp) and CMC_Animo_Runner's 0x1003a0e0
// (game_gfx_ric.cpp, asked for ANIMO only)
bool runnerLacksRicAll(int type, const std::string& m) {
    if (runnerLacksRic(type, m) || runnerLacksRicColl(type, m)) return true;
    const char* runner = script::runnerName(type);
    return runner && std::strcmp(runner, "Animo") == 0 && animoLacksRic(m);
}

GameProfile makeRic() {
    // CXString::operator+= 0x100d28b0 = riwc 0x100dbcc0 (rikn's cxAppendAt). the groups set blendAlpha16, blit,
    // frameOffset (gfx), imageNameIsImg (img), databaseAddName (coll, img) and soundPause (core, plug)
    GameProfile g{.key = "ric", .crt = &crtMsvcrtXp, .cxAppendAt = objects::cxAppendAtRikn};
    applyRicCore(g);
    applyRicScene(g);
    applyRicGfx(g);
    applyRicImg(g);
    applyRicColl(g);
    applyRicPlug(g);
    applyRicBtn(g);
    applyRicBtn2(g);
    applyRicBtn3(g);
    applyRicPort(g);
    g.runnerLacks = runnerLacksRicAll;
    // hills' "o" (Hills.cnv:641 KEYBOARD:ONCHAR^o={G_MENU^TOGGLE();}, a developers' shortcut to the menu): no button
    // for it; the keyboard keeps it
    g.touchKeysHidden = [](const std::string& scene) -> const char* {
        std::string s = scene;
        for (auto& c : s) c = (char)std::toupper((unsigned char)c);
        return s == "HILLS" ? "O" : nullptr;
    };
    // the labyrinth reads its arrows through ARRAYKEYBOARD^GET(0..3) (Labirynt.cnv, filled with DOWN, UP, RIGHT, LEFT
    // in BFITMP258 / 281 / 282), which keyuse.cpp cannot follow: the stick
    g.touchKeysShown = [](const std::string& scene) -> const char* {
        std::string s = scene;
        for (auto& c : s) c = (char)std::toupper((unsigned char)c);
        return s == "LABIRYNT" ? "UP,DOWN,LEFT,RIGHT" : nullptr;
    };
    // the labyrinth's player keys: KEYBOARD:ONCHAR^1..9 (Labirynt.cnv:1272..1280) pick player n - 1 only while
    // it is below ARRAYPLAYERS^GETSIZE(): the keys past the players of this level do nothing
    g.touchDigitsIdle = [](const objects::Container& scene) -> const char* {
        static std::string out;
        out.clear();
        std::string s = scene.name();
        for (auto& c : s) c = (char)std::toupper((unsigned char)c);
        if (s != "LABIRYNT") return nullptr;
        auto* a = dynamic_cast<objects::Array*>(scene.getObject("ARRAYPLAYERS"));
        if (!a) return nullptr;
        for (int d = 1; d <= 9; d++)
            if (d - 1 >= (int)a->items.size()) out += (char)('0' + d);
        return out.c_str();
    };
    // magic's duel: MOUSE:ONMOVE (Magic.cnv:1305) adds (GETPOSX - 400, GETPOSY - 300), divided by
    // ARRSPEEDFACTOR(0), to VARICURSORX / VARICURSORY, puts G_CURSOR there (SETPOSITIONNOCALL) and calls
    // MOUSE^SETPOSITION(400,300): the wand moves by the mouse's moves, never to the pointer (under
    // the finger on a touch screen)
    g.recentredCursor = [](const objects::Container& scene, int& x, int& y) {
        if (scene.name() != "MAGIC") return false;
        auto* vx = dynamic_cast<objects::Variable*>(scene.getVariable("VARICURSORX"));
        auto* vy = dynamic_cast<objects::Variable*>(scene.getVariable("VARICURSORY"));
        if (!vx || !vy) return false;
        x = vx->value().toInt();
        y = vy->value().toInt();
        return true;
    };
    // the speed factor ONMOVE divides by (ARRSPEEDFACTOR^GET(0); a slowing spell's ARRSPEEDFACTOR^MULAT(n,2))
    g.recentredDivisor = [](const objects::Container& scene) {
        auto* a = dynamic_cast<objects::Array*>(scene.getObject("ARRSPEEDFACTOR"));
        if (!a || a->items.empty()) return 1.0;
        const double d = a->items[0].toDbl();
        return d != 0 ? d : 1.0;
    };
    g.cxStringVftable = 0x1010725c;
    return g;
}

}

// built on first use: other files' statics may ask game() before this file's are made (game.cpp)
const GameProfile& ricRow() {
    static const GameProfile g = makeRic();
    return g;
}

const GameProfile& gameRic = ricRow();

}
