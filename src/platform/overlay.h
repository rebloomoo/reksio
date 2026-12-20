#pragma once
// F1 / three finger debug overlay: drawn into a copy of the screen, the game never sees it
#include "gfx/surface.h"
#include "objects/object.h"
#include "platform/overlay_sekai.h"

#include <cstdint>
#include <map>
#include <memory>
#include <vector>
#include <string>
#include <unordered_map>

namespace bloomoo::engine {
class Runtime;
}

namespace bloomoo::gfx {
class Drawable;
}

namespace bloomoo::objects {
class Container;
class StaticFilter;
}

namespace bloomoo::platform {

struct PlatView;  // overlay_plat_riu.h

// the walkable cells' outline: IGRID pixels a cell, the first off the screen by one, in the view's scroll
uint16_t collisionColour(objects::Container* scene, const std::string& name);
void drawWalkOutline(gfx::Surface& s, const std::map<long long, objects::Value>& cells, long long row, int cell, int sx, int sy);

// a note in the look of the overlay's mode note (a dark box, the 5x7 font in white): its box for a text whose box's
// middle is at cx, cy, and the note drawn there
gfx::Rect noteBox(const std::string& text, int cx, int cy);
void drawNoteAt(gfx::Surface& s, const std::string& text, int cx, int cy);
// a save state on its way in (the game options box's load, a dropped state confirmed): the picture
// 20% black over it and "loading save state..." in the middle, as the mode note, from the start of the load until
// the game that starts from it shows its first picture
extern const char* const kLoadingStateText;
void drawLoadingState(gfx::Surface& s);
// its two steps, a cursor drawn between them (the note over the cursor): the picture 20% darker, then
// the note in its middle
void dimForLoading(gfx::Surface& s);
void drawLoadingNote(gfx::Surface& s);
// a thing drawn on black (onBlack) and on white (onWhite), the same size as dst: its pixels in r laid over dst moved
// by dx, dy, with what of them is see through (the alpha each pair of pixels tells). the game's own cursor over the
// darkened picture, at another place than it is drawn (app_main.cpp composeLoading)
void pasteLayer(gfx::Surface& dst, const gfx::Surface& onBlack, const gfx::Surface& onWhite, const gfx::Rect& r, int dx, int dy);
// the same layer as rgba (the cursor kept with a state, cursor.webp): r's pixels, alpha 0 where nothing of it is
std::vector<uint8_t> layerRgba(const gfx::Surface& onBlack, const gfx::Surface& onWhite, const gfx::Rect& r);
// rgba w x h laid over dst at x, y with its alpha
void blitRgba(gfx::Surface& dst, const std::vector<uint8_t>& rgba, int w, int h, int x, int y);

class DebugOverlay {
public:
    // Outlines: the boxes, outlines and world lines alone. All: the labels and the readout too. AllHidden: All with
    // the graphics the game does not show, their boxes and labels dimmed; the other modes leave those out. the masks
    // and click areas (drawCollisions) are drawn in every mode, hidden is what they are
    enum Mode { Off, Outlines, All, AllHidden };
    Mode mode = Off;
    bool on() const { return mode != Off; }
    bool showsHidden() const { return mode == AllHidden; }
    bool texts() const { return mode == All || mode == AllHidden; }
    bool fastMark = false;  // "x20" in the corner while F7 fast forward runs
    // off, outlines, all, all + hidden, off; the new mode's name shows a second (note). web: the page shows its own
    // half (screen sizes and insets) along with the texts
    void toggle();
    void retell();  // tells the page the mode again
    // toggle keeps the mode in the settings (settings.h overlay) when set: the app's overlay, not the checks'
    bool remember = false;
    static const char* modeName(Mode m);
    // the note toggle put up, "" once its second is over (by tick's clock)
    std::string note() const { return nowMs_ < noteUntil_ ? note_ : std::string(); }
    // the colour of a hidden graphic's box and label
    static constexpr uint16_t dimmed(uint16_t colour) { return (uint16_t)((colour >> 1) & 0x7bef); }
    // call once per presented frame with a real time clock in ms
    void tick(uint64_t nowMs);
    // screen copy with the overlay on top. after follow: drawn from the state the last picture was composed of
    const gfx::Surface& compose(engine::Runtime& rt);
    // the app's: the overlay is drawn each time the runtime composes the screen (Runtime::composed), so it shows the
    // state of that picture and not the one the pass's scripts left. rt must outlive the overlay's use of it
    void follow(engine::Runtime& rt);
    float fps() const { return fps_; }
    // the labels the last compose drew, for the checks: colour and lines (top two, then the bottom ones)
    struct Label {
        uint16_t colour;
        std::vector<std::string> lines;
        int x, y;  // where its first line went
    };
    // the boxes the last compose outlined, for the checks: the graphic, its colour and its outline's bounds
    struct Outlined {
        const gfx::Drawable* d;
        uint16_t colour;
        int priority;
        gfx::Rect box;
    };
    const std::vector<Outlined>& outlined() const { return boxed_; }
    const std::vector<Label>& labels() const { return labels_; }
    // the sekai layer's lines the last compose drew, for the checks
    const SekaiShapes& sekaiShapes() const { return sekai_; }
    // riu's platform scenes' layer the last compose drew (overlay_plat_riu.h), null in any other scene or game
    const PlatView* platView() const;
    // cost of the last presented frame: all its engine passes, and one pass on average
    void timing(double frameMs, double passMs) { frameMs_ = frameMs; passMs_ = passMs; }
    // a tas run's keys (tas.h keyHelp): the last lines of the last mode (all + hidden), bottom left over the seek
    // bar; "" none
    std::string tasHelp;
    // the height the tas hud's lines take at the picture's top (tas.h hudHeight), 0 without: the readout's lines go
    // below it (the two were drawn over each other)
    int topInset = 0;
    // the readout's band (its lines: the episode and scene with the plansza, the mouse, the background), below topInset
    gfx::Rect readoutRect(int w) const { return {0, topInset, w, topInset + 48}; }

private:
    void drawCollisions(engine::Runtime& rt);
    void drawSekai(engine::Runtime& rt);  // a WORLD's Sekai: its geoms and waypoint meshes (overlay_sekai.h)
    void drawPaths();  // the ways its entities walk, bright yellow, over the boxes
    // riu's platform scenes (overlay_plat_riu.h): the map's kinds under the boxes, rex's probes over them, the legend
    void lookPlat(engine::Runtime& rt);
    void drawPlatMap();
    void drawPlatProbes();
    // the legend's place: top right under the readout and the tas hud, moved down past the game's hotspots
    void placePlatLegend(engine::Runtime& rt);
    gfx::Rect platLegendRect() const { return platLegend_; }
    void drawPlatLegend();
    gfx::Rect platLegend_;
    std::shared_ptr<PlatView> plat_;
    void maskOutline(gfx::Surface& s, const gfx::Drawable* d, uint16_t colour);
    using Edge = std::vector<std::pair<int16_t, int16_t>>;
    // by the frame and what turned it: a filter's new pixels can land where the last ones were
    std::map<std::pair<const void*, uint64_t>, Edge> outlines_;
    // a graphic a STATICFILTER turned or scaled, or a frame rikn's ann turns: where the frame's rect went, its whole
    // rect sent through the kernels the game ran (StaticFilter::filtered, GameProfile::turnFrame). edge and box are
    // relative to the graphic's rect on the screen
    struct Shape {
        Edge edge;
        gfx::Rect box;
        bool ok = false;  // false: the links do not add up to the frame shown, its plain box is drawn
    };
    struct Turn {
        const objects::StaticFilter* filter;
        const void* link;  // its record of the graphic: the settings that kernel run had
        int w, h;          // the frame before it, -1 when the link kept no backup
    };
    void findTurns(engine::Runtime& rt);
    // what turned the frame d shows, as one number: 0 when nothing did
    uint64_t turnStamp(const gfx::Drawable* d, std::vector<Turn>* turns = nullptr) const;
    const Shape* shapeOf(const gfx::Drawable* d);
    std::unordered_map<const gfx::Drawable*, std::vector<Turn>> turns_;
    std::map<std::pair<const void*, uint64_t>, Shape> shapes_;
    std::vector<Outlined> collisionsReady_, boxed_;
    std::vector<Label> labels_;
    // every highlighted object's label in its outline's colour: name and "x,y pPRIO" top left, the playing
    // event and the file bottom left. taken: the label blocks drawn this frame, a new one stacks below them
    // box: the outline's own, a turned graphic's is its shape's
    struct Taken {
        std::vector<gfx::Rect> rects;
        std::vector<std::vector<size_t>> bands;  // the rects by the rows of the screen they are on
    };
    // hidden: one of a graphic the game does not show, left out where there is no room for it
    void drawLabel(engine::Runtime& rt, const gfx::Drawable* d, const gfx::Rect& box, int priority, uint16_t colour,
                   bool hidden, Taken& taken);
    // the file a graphic shows, without folder and extension (an animation's ann, an image's img)
    const std::string& fileOf(const gfx::Drawable* d);
    objects::Container* colourScene_ = nullptr;
    std::map<std::string, uint16_t> collisionColours_;
    std::vector<std::string> walkers_;  // by name: a script can delete them between two looks
    const void* walkersScene_ = nullptr;
    int walkersAge_ = 0;
    // the scene's WORLD by name, looked for now and then like the walkers; its lines are kept for the readout
    std::string worldName_;
    const void* worldScene_ = nullptr;
    int worldAge_ = 0;
    SekaiState sekaiState_;
    SekaiShapes sekai_;
    bool sekaiOn_ = false;
    // the names of the scene's graphics, one walk now and then: a search per box was two thousand
    // objects times the boxes, every frame. keys are only compared, a dead object does no harm
    const std::string& nameOf(engine::Runtime& rt, const gfx::Drawable* d);
    std::unordered_map<const gfx::Drawable*, std::string> names_;
    const void* namesScene_ = nullptr;
    int namesAge_ = 0;
    std::string threadNote_;  // web: mt or st and why (index.html), else native
    std::unordered_map<const void*, std::string> annNames_;
    void build(engine::Runtime& rt);  // the overlay of rt's state over its screen, into out_ (no note, no x20)
    gfx::Surface out_;
    // follow's: what build drew right after the last picture was composed
    gfx::Surface body_;
    Mode bodyMode_ = Off;
    int bodyInset_ = 0;
    const void* bodyScene_ = nullptr;
    bool bodyValid_ = false;
    uint64_t last_ = 0;
    uint64_t nowMs_ = 0, noteUntil_ = 0;
    std::string note_;
    void drawNote();  // the note over out_, bottom middle
    int frames_ = 0;
    float fps_ = 0;
    double frameMs_ = 0, passMs_ = 0;
};

}
