#pragma once
// names for what a save state points at that is no script object by itself: a graphics object (the canvas's items,
// a DRAWONTO queue, a mask) and a playable (the animation manager's entries).
//
// a graphics object's id:
//   ""            null
//   "screen"      the window's CRefreshScreen as a graphics object
//   "O:PATH"      a script object that is one (ANIMO's player, IMAGE's CImage, TEXT, CANVAS, PATTERN, ...)
//   "F:PATH:N"    the frame object of image N of the animation PATH (`ANIMO!FRAME`)
//   "L:PATH"      the CAnimo6 or CImage the script object PATH holds, when it is no script object's own (a LOAD's,
//                 made while the object's own was held): the first holder in the tree's order names it
//   "U:FILE"      a file animation the unit's resources list under that name (a sequence's)
//   "K:PATH:I"    the I-th player or CImage the script object PATH let go of with no delete (leaked_), when it has
//                 no other name
//   "E:PATH"      the label of the EDITBOX PATH
//   other         what a namer of another part gave (drawableNames); "?" has no name: the caller refuses
// a playable's id: "A:PATH" an ANIMO's player, "L:PATH" as above, other: a namer's (playableNames), "?" none
#include "engine/anim.h"
#include "engine/state/registry.h"
#include "gfx/canvas.h"

namespace bloomoo::objects {
class Animo;
}

namespace bloomoo::engine::state {

std::string drawableId(Ctx& c, const gfx::Drawable* d);
// the same as bytes, for everything that holds a CGraphicsObject pointer (g4 input ui: a button's graphics, a hot
// spot, a drag, the collision inspector's lists): the id; one with none refuses the save, named by its holder
void putGfx(SaveCtx& c, Writer& w, const gfx::Drawable* d, const std::string& holder);
gfx::Drawable* getGfx(LoadCtx& c, Reader& r);

// (w1 types) CGraphicsObject's own part, for a script object that is one and has no other writer of it: u32 n and
// the validation queue (+0x144) as ids in push order, flag +0x30 a backup exists, flag a ~CButton deleted it
void putDrawable(SaveCtx& c, Writer& w, const gfx::Drawable& d, const std::string& holder);
void getDrawable(LoadCtx& c, Reader& r, gfx::Drawable& d);

void putRect(Writer& w, const gfx::Rect& r);
gfx::Rect getRect(Reader& r);

// every graphics object the tree holds by name (a script object that is one, the player or CImage one holds), the
// screen and the canvas's queue, each once, in the tree's order: what the canvas part keeps the marks of (+0x3c
// the canvas, +0x11c invalidated). idx: the tree as it is now (a load's own, made after its objects)
std::vector<gfx::Drawable*> namedDrawables(Runtime& rt, const ObjectIndex& idx);

// null with the load refused for an id nothing answers to
gfx::Drawable* drawableOf(LoadCtx& c, const std::string& id);
// what one with no id is, for a refusal's text: its class's name and its file
std::string describe(const gfx::Drawable* d);
std::string describe(const Playable* p);
std::string playableId(Ctx& c, const Playable* p);
Playable* playableOf(LoadCtx& c, const std::string& id);

// a CLONE's copy: the path of the object it was made from ("" for an object that is no clone), the first field of
// its type's block. the copy itself is made again by the object set (state/objectset.h: CMC_Object::clone's own
// copy under the saved name); the record is then read over it
std::string cloneSource(SaveCtx& c, const objects::Object& o);

// an animation's other observers (CPlayableObservers that are no CMC_Animo: a PLAYRAND entry, a STATICFILTER's
// record, a sequence's node) are in its list in the order they were added, which the ANIMO part stores as names.
// their owner names each (observerNames: "" for a key that is not its own) and, on a load, adds it again as it did
// first, in any order and before ANIM; arrangeObservers (the ANIM part) then puts every list in its saved order
void observerNames(std::function<std::string(Ctx&, const void* key)> name);
void arrangeObservers(LoadCtx& c);
// a player (CAnimo6) by its name: a script object's path, "L:PATH", or "U:FILE" a file animation the unit's
// resources list under that name (a sequence's); "?" for one with none
std::string playerId(Ctx& c, const objects::Animo* a);
objects::Animo* playerById(LoadCtx& c, const std::string& id);

// a part that owns graphics objects or playables with no script object (a sequence's file animations, a button's
// graphics) names them: name answers "" for one that is not its own, find null for an id that is not
struct DrawableNames {
    std::function<std::string(Ctx&, const gfx::Drawable*)> name;
    std::function<gfx::Drawable*(LoadCtx&, const std::string&)> find;
};
struct PlayableNames {
    std::function<std::string(Ctx&, const Playable*)> name;
    std::function<Playable*(LoadCtx&, const std::string&)> find;
};
void drawableNames(DrawableNames n);
void playableNames(PlayableNames n);

}
