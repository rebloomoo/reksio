#pragma once
// the debug overlay's platformer layer for riu's platform scenes (s53_0_plat1, s55_0_plat2, s57_0_plat3,
// s59_0_plat4: platforms, hazards, rex, enemies and collectibles, one colour each). none of them
// monitors a collision (every MONITORCOLLISION is FALSE): the scripts test three points themselves, the same lines
// in all four scenes:
// - IMGALPHA (hidden, ALPHA.IMG) is the map: IMGALPHA^GETALPHA(x, y), riu's getAlpha 0x10054db0, the signed alpha
//   byte at x + width * y with no box test. VARALPHA takes it; a value's own handlers on VARALPHA
//   (ONBRUTALCHANGED^<v>: PRZYGODA^GOTO, ANIMOPIOTRUS^PLAY("UGRYZIONY")) and its ARRAYMOVE<v> (the moves CONDMOVE
//   lets through there, BEHINITARRAY) say what the value is. 0 is nothing: CONDSPADA lets him fall
// - rex's move probe (EXPMASKX, EXPMASKY): ANIMOMASKA^GETPOSITIONX() + VARMASKDX, ANIMOMASKA^GETPOSITIONY() +
//   VARMASKDY (BEHREKSIOMOVE, BEHSKOK), his feet probe (EXPMASKX, ANIMOMASKA^GETPOSITIONY() + 53) (CONDSPADA)
// - his hit probe: ANIMOPOTWORY's ONFRAMECHANGED^GADA_1 sets VAROBJECT to CANVASOBSERVER^GETGRAPHICSAT(
//   ANIMOPIOTRUS^GETCENTERX(), ANIMOPIOTRUS^GETCENTERY() + 5, TRUE, 50, 50, TRUE): the visible graphics of priority
//   50, by their box alone (the alpha ignored), riu's box test with the right and bottom edges in. VAROBJECT's
//   ONCHANGED^<name> / ONBRUTALCHANGED^<name> say what a graphic is: UGRYZIONY an enemy, ^ADD( (into the
//   inventory array) a collectible
// read only, from the overlay while it is on: nothing here runs a script or writes an object
#include "formats/image.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace bloomoo::gfx {
class Drawable;
}

namespace bloomoo::objects {
class Container;
}

namespace bloomoo::platform {

enum class PlatKind : uint8_t { None, Platform, Hazard, Exit, Rex, Enemy, Collectible, Other, Kinds };

// the colour of a kind, the same in every platform scene (rgb565)
uint16_t platColour(PlatKind k);
const char* platKindName(PlatKind k);
// what a value of IMGALPHA's map is: Hazard when VARALPHA's handlers for it play UGRYZIONY, Exit when they GOTO,
// Platform when ARRAYMOVE<v> lets a move through, Other for any other value but 0, None for 0
PlatKind platTileKind(objects::Container* scene, int value);
// what a graphic the hit probe can return is, by VAROBJECT's handlers for its name: Enemy, Collectible, else Other
PlatKind platGraphicKind(objects::Container* scene, const std::string& name);
// the scene is one of them: its IMGALPHA, ANIMOMASKA, ANIMOPIOTRUS, VARALPHA, VAROBJECT, VARMASKDX and VARMASKDY
bool platScene(objects::Container* scene);

struct PlatView {
    bool on = false;
    // the map, kept while the scene and IMGALPHA's bitmap stay and rebuilt now and then (ARRAYMOVE fills at the
    // scene's start)
    const void* scene = nullptr;
    const formats::Bitmap* bmp = nullptr;
    int age = 0;
    struct Run {
        int16_t y, x0, x1;  // x1 past the last
        PlatKind kind;
    };
    std::vector<Run> runs;
    // where a kind's area meets another kind or nothing
    std::vector<std::pair<int16_t, int16_t>> edge[(int)PlatKind::Kinds];
    // the map's values of each kind, for the legend
    std::vector<int> values[(int)PlatKind::Kinds];
    // the probes, on the screen: move, feet, hit
    int mx = 0, my = 0, fx = 0, fy = 0, hx = 0, hy = 0;
    int alpha = 0;  // VARALPHA
    // the hit probe's candidates: their kind and box (right and bottom edges inside)
    struct Box {
        const gfx::Drawable* d;
        PlatKind kind;
        int x0, y0, x1, y1;
    };
    std::vector<Box> boxes;
    std::unordered_map<std::string, PlatKind> named;  // platGraphicKind by name, rebuilt with the map
    // the legend's lines and their kinds, as drawn
    std::vector<std::pair<PlatKind, std::string>> legend;
};

// the hit probe's priority window (GETGRAPHICSAT's 50, 50) and its only-visible flag (TRUE)
constexpr int kPlatHitPriority = 50;
// the scene's layer as it is now into v (v.on false when the scene is not a platform scene). candidates: the
// canvas's visible graphics of priority kPlatHitPriority, with their names as the overlay knows them
void platLook(objects::Container* scene, const std::vector<std::pair<const gfx::Drawable*, std::string>>& candidates,
              PlatView& v);

}  // namespace bloomoo::platform
