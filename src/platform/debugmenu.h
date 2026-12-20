#pragma once
// the debug overlay's right click menu: with the overlay on (F1, the three finger tap) a right
// click, or two fingers held still on a touch screen, opens a ContextMenu (ctxmenu.h) at the pointer for the topmost
// ANIMO under it, or for the background where there is none. the game holds while it is open (app_main.cpp: no pass,
// no input to the game, the sound held). with the overlay off the right button is the game's as before
//
// rows now: "hide" / "show" on an ANIMO (the script's own ANIMO^HIDE / ^SHOW, through the runner, as a line of a
// behaviour calls it); the background has none yet and shows one row that cannot be picked. later rows (downloads,
// replace .ann, edit .cnv, rex's speed and noclip) and the tas work's own come as more builders
#include "platform/ctxmenu.h"

#include <functional>
#include <string>
#include <vector>

namespace bloomoo::engine {
class Engine;
}

namespace bloomoo::objects {
class Animo;
}

namespace bloomoo::platform {

// the topmost ANIMO under x, y as the overlay shows the picture: its box holds the point and its pixel there is not
// see through (its frame decoded on the spot when it is not yet), the game's own cursor (an object named CURSOR, or
// the small top thing at the game's mouse) left out; of equal priorities the last. a player of its own making is
// taken for the scene's ANIMO of its name. withHidden: hidden ones count too (the overlay's all + hidden mode draws
// them). null for the background
objects::Animo* debugAnimoAt(engine::Engine& rt, int x, int y, bool withHidden);

// the script's ANIMO^SHOW or ^HIDE on a, through the runner (objects::runMethod) in a's container, as a behaviour's
// line runs it: what the game does on it (a FLUSHAFTERPLAYED one flushed, a SHOW loading its file again) happens.
// rikn's dll (read with rea): CMC_Animo_Runner::hide 0x10005eac -> CAnimo6::hide 0x100031a2 (Flush when it
// releases after use, then CGraphicsObject::Visible 0x10006f82(0): the flag and the redraw, vt 0x104), show
// 0x100033a5 -> CAnimo6::show 0x1000609b (the file loaded again when it is not, Visible(1)); no script signal (there
// is no ONSHOW / ONHIDE). each game's own runner (riu, risp: the CPlayable side's vt 0x88 / 0x8c) runs as ported
// false when a is gone from the canvas (nothing called)
bool debugSetShown(engine::Engine& rt, objects::Animo* a, bool show);

// whether a right click at x, y with the overlay on is the game's and opens no menu: only rikn's MAPA
// over a map piece.
// its MOUSE:ONCLICK^RIGHT (mapa.cnv:284) turns the piece being dragged, SDRAGOBJ, when that is ANNARROWA, ANNARROWB or
// ANNARROWC (BFITMP1 / 3 / 5: the next of its eight ARROW frames and SFX_MAP_ROTATE); SDRAGOBJ is what
// CANVASOBSERVER^GETGRAPHICSAT gave at the left press (BFITMP13), so the pieces are those three ANIMOs, and a right
// click over one (the topmost under the pointer, as debugAnimoAt finds it) is the game's. shift with it opens the menu
bool rightClickIsGame(engine::Engine& rt, const std::string& game, const std::string& scene, int x, int y);

// the label of a background's row that cannot be picked
extern const char* const kDebugMenuNothing;

class DebugMenu {
public:
    // one source of rows: the target (null: the background) and the rows to add to
    using Builder = std::function<void(engine::Engine&, objects::Animo* target, std::vector<MenuEntry>&)>;
    explicit DebugMenu(engine::Engine& rt);
    // more rows after the ones there are (the tas work's)
    void addBuilder(Builder b) { builders_.push_back(std::move(b)); }
    ContextMenu menu;
    // what the last open was for: null for the background
    objects::Animo* target() const { return target_; }
    bool withHidden = false;  // set from the overlay's mode before an open

private:
    engine::Engine& rt_;
    std::vector<Builder> builders_;
    objects::Animo* target_ = nullptr;
};

}
