#include <cstring>
#include "platform/overlay.h"

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#include "engine/runtime.h"
#include "gfx/debugfont.h"
#include "platform/board.h"
#include "platform/settings.h"
#include "platform/tas.h"
#include "objects/animo.h"
#include "objects/behaviour.h"
#include "objects/button.h"
#include "objects/canvasobserver.h"
#include "objects/collections.h"
#include "objects/container.h"
#include "objects/database.h"
#include "objects/structure.h"
#include "objects/inertia_rikwa.h"
#include "objects/gobjstate.h"
#include "objects/image.h"
#include "objects/misc.h"
#include "objects/world_riwc.h"
#ifdef BLOOMOO_HAS_riu
#include "platform/overlay_plat_riu.h"
#endif
#include "platform/vfs.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <cstdio>
#include <numeric>

namespace bloomoo::platform {

const char* DebugOverlay::modeName(Mode m) {
    switch (m) {
    case Outlines: return "debug: outlines";
    case All: return "debug: all";
    case AllHidden: return "debug: all + hidden";
    default: return "debug: off";
    }
}

void DebugOverlay::toggle() {
    mode = mode == Off ? Outlines : mode == Outlines ? All : mode == All ? AllHidden : Off;
    // a second from the last tick: toggle comes between two frames
    note_ = modeName(mode);
    noteUntil_ = nowMs_ + 1000;
    if (remember) {
        settings().overlay = (int)mode;
        saveSettings(false);
    }
    retell();
}

void DebugOverlay::retell() {
#ifdef __EMSCRIPTEN__
    // the mode: the page's half is text, it shows with All and AllHidden (2, 3)
    EM_ASM({ if (Module.showDiag) Module.showDiag($0); }, (int)mode);
#endif
}


static constexpr uint16_t kWhite = 0xffff, kYellow = 0xffe0, kGreen = 0x07e0, kCyan = 0x07ff, kBack = 0x2104;

void DebugOverlay::tick(uint64_t now) {
    nowMs_ = now;
    frames_++;
    if (last_ == 0) last_ = now;
    if (now - last_ >= 500) {
        fps_ = frames_ * 1000.0f / (float)(now - last_);
        frames_ = 0;
        last_ = now;
    }
}

// name of a drawable in the current scene, then the episode, then the application
const std::string& DebugOverlay::nameOf(engine::Runtime& rt, const gfx::Drawable* d) {
    static const std::string unknown = "?";
    auto it = names_.find(d);
    if (it != names_.end()) return it->second;
    // one new to the list waits for the next walk; they are at most twice a second
    if (namesAge_ < 30) return unknown;
    namesAge_ = 0;
    names_.clear();
    annNames_.clear();
    objects::Container* cs[] = {rt.currentScene(), rt.currentEpisode(), rt.app()};
    for (objects::Container* c : cs)
        if (c) c->graphicsNames(names_);
    it = names_.find(d);
    return it != names_.end() ? it->second : unknown;
}

gfx::Rect noteBox(const std::string& text, int cx, int cy) {
    const int w = (int)text.size() * 6 + 12, h = 18, x = cx - w / 2, y = cy - h / 2;
    return {x, y, x + w, y + h};
}

void drawNoteAt(gfx::Surface& s, const std::string& text, int cx, int cy) {
    const gfx::Rect r = noteBox(text, cx, cy);
    gfx::fillDebugRect(s, r, kBack);
    gfx::drawDebugText(s, r.x0 + 6, r.y0 + 5, text, kWhite);
}

const char* const kLoadingStateText = "loading save state...";

void dimForLoading(gfx::Surface& s) {
    // each channel at 80% (black at 0.2 over it), rounded
    for (auto& p : s.px) {
        const int r = p >> 11, g = (p >> 5) & 63, b = p & 31;
        p = (uint16_t)(((r * 4 + 2) / 5) << 11 | ((g * 4 + 2) / 5) << 5 | (b * 4 + 2) / 5);
    }
}

void drawLoadingNote(gfx::Surface& s) { drawNoteAt(s, kLoadingStateText, s.w / 2, s.h / 2); }

void drawLoadingState(gfx::Surface& s) {
    dimForLoading(s);
    drawLoadingNote(s);
}

void pasteLayer(gfx::Surface& dst, const gfx::Surface& onBlack, const gfx::Surface& onWhite, const gfx::Rect& r, int dx, int dy) {
    auto ch = [](uint16_t p, int c) { return c == 0 ? (p >> 11) * 255 / 31 : c == 1 ? ((p >> 5) & 63) * 255 / 63 : (p & 31) * 255 / 31; };
    for (int y = std::max(r.y0, 0); y < std::min(r.y1, onBlack.h); y++)
        for (int x = std::max(r.x0, 0); x < std::min(r.x1, onBlack.w); x++) {
            const int tx = x + dx, ty = y + dy;
            if (tx < 0 || ty < 0 || tx >= dst.w || ty >= dst.h) continue;
            const uint16_t b = onBlack.px[(size_t)y * onBlack.w + x], w = onWhite.px[(size_t)y * onWhite.w + x];
            if (b == 0 && w == 0xffff) continue;  // nothing of it here
            uint16_t& d = dst.px[(size_t)ty * dst.w + tx];
            if (b == w) {  // all of it
                d = b;
                continue;
            }
            // on black it is a * colour, on white a * colour + (1 - a) * 255: over dst, a * colour + (1 - a) * dst
            int out[3];
            for (int c = 0; c < 3; c++) {
                const int cb = ch(b, c), cw = ch(w, c), see = std::clamp(cw - cb, 0, 255);
                out[c] = std::clamp(cb + (ch(d, c) * see + 127) / 255, 0, 255);
            }
            d = (uint16_t)((out[0] >> 3) << 11 | (out[1] >> 2) << 5 | out[2] >> 3);
        }
}

std::vector<uint8_t> layerRgba(const gfx::Surface& onBlack, const gfx::Surface& onWhite, const gfx::Rect& r) {
    auto ch = [](uint16_t p, int c) { return c == 0 ? (p >> 11) * 255 / 31 : c == 1 ? ((p >> 5) & 63) * 255 / 63 : (p & 31) * 255 / 31; };
    const int w = std::max(0, r.x1 - r.x0), h = std::max(0, r.y1 - r.y0);
    std::vector<uint8_t> out((size_t)w * h * 4, 0);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const int sx = r.x0 + x, sy = r.y0 + y;
            if (sx < 0 || sy < 0 || sx >= onBlack.w || sy >= onBlack.h) continue;
            const uint16_t b = onBlack.px[(size_t)sy * onBlack.w + sx], wh = onWhite.px[(size_t)sy * onWhite.w + sx];
            uint8_t* o = &out[((size_t)y * w + x) * 4];
            if (b == 0 && wh == 0xffff) continue;
            if (b == wh) {
                o[0] = (uint8_t)ch(b, 0), o[1] = (uint8_t)ch(b, 1), o[2] = (uint8_t)ch(b, 2), o[3] = 255;
                continue;
            }
            // on black a * colour, on white a * colour + (1 - a) * 255
            int see = 0;
            for (int c = 0; c < 3; c++) see += std::clamp(ch(wh, c) - ch(b, c), 0, 255);
            const int a = 255 - (see + 1) / 3;
            o[3] = (uint8_t)a;
            for (int c = 0; c < 3; c++) o[c] = (uint8_t)(a > 0 ? std::clamp((ch(b, c) * 255 + a / 2) / a, 0, 255) : 0);
        }
    return out;
}

void blitRgba(gfx::Surface& dst, const std::vector<uint8_t>& rgba, int w, int h, int x0, int y0) {
    if (rgba.size() < (size_t)w * h * 4) return;
    auto ch = [](uint16_t p, int c) { return c == 0 ? (p >> 11) * 255 / 31 : c == 1 ? ((p >> 5) & 63) * 255 / 63 : (p & 31) * 255 / 31; };
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const int tx = x0 + x, ty = y0 + y;
            if (tx < 0 || ty < 0 || tx >= dst.w || ty >= dst.h) continue;
            const uint8_t* s = &rgba[((size_t)y * w + x) * 4];
            if (!s[3]) continue;
            uint16_t& d = dst.px[(size_t)ty * dst.w + tx];
            int out[3];
            for (int c = 0; c < 3; c++) out[c] = s[3] == 255 ? s[c] : (s[c] * s[3] + ch(d, c) * (255 - s[3]) + 127) / 255;
            d = (uint16_t)((out[0] >> 3) << 11 | (out[1] >> 2) << 5 | out[2] >> 3);
        }
}

// the mode's name a second after a toggle, in a dark box bottom middle of the picture
void DebugOverlay::drawNote() {
    std::string n = note();
    if (n.empty()) return;
    const int w = (int)n.size() * 6 + 12, x = (out_.w - w) / 2, y = out_.h - 40;
    gfx::fillDebugRect(out_, {x, y, x + w, y + 18}, kBack);
    gfx::drawDebugText(out_, x + 6, y + 5, n, kWhite);
}

// what the games collide with, read and never touched. rikwa's piraci (the platformer) keeps its floors and
// walls as graphics the player never sees, found with CANVASOBSERVER^GETGRAPHICSAT: IMGWALL, ANNPUMASKA and
// the rest of GMASKI. rikn's map scenes have ANNMASKA<n>, the areas a click means, and a CLSWALKER instance
// (REX, KRET in paryz) walking ARRMAPA, IGRID pixels a cell, its first cell off the screen by one (ANNMASK^MOVE(IGRID,IGRID)): a
// network of paths one cell wide from paths_<plansza>.arr, > 0 where it can be, its path finder goes by nothing else.
// rtype's INERTIA has the walls of its file and its bodies
static bool isCollisionName(const std::string& n) {
    // the tunnel's ANNPRZESZKM clones: the rocks' masks, BEHMOVE asks for them next to ANNMASKA's
    return n.find("MASK") != std::string::npos || n.rfind("IMGWAL", 0) == 0 || n.rfind("IMGFLOOR", 0) == 0 || n.rfind("ANNPRZESZKM", 0) == 0;
}

static constexpr uint16_t kWorld = 0x041f;  // not pure blue: the night maps would swallow it
static constexpr uint16_t kExitCursor = 0xf800;    // the hand goes red
static constexpr uint16_t kActiveCursor = 0xf81f;  // magenta
static constexpr uint16_t kOtherMask = 0x07ff;

// riwc's arcade rooms: ANNOBJECT<n> is row n of the cursor factory's DBOBJECTS (CURFACTORY.class SETARCADE),
// its TYPE is the hand over it: 3 the exit hand, 1 and 2 active, 0 none. -1 for any other name or no such row.
// asked every frame, not kept: one ARCADE scene loads room after room into the same table
static int cursorObjectType(objects::Container* scene, const std::string& name) {
    if (!scene || name.rfind("ANNOBJECT", 0) != 0 || name.size() < 10 || !std::isdigit((unsigned char)name[9])) return -1;
    auto* cur = dynamic_cast<objects::Container*>(scene->getObject("G_CURSOR"));
    auto* db = cur ? dynamic_cast<objects::Database*>(cur->getObject("DBOBJECTS")) : nullptr;
    size_t row = (size_t)std::atoi(name.c_str() + 9);
    if (!db || row >= db->rows.size() || !db->rows[row]) return -1;
    objects::Variable* type = db->rows[row]->field("TYPE");
    return type ? type->value().toInt() : -1;
}

static uint16_t cursorObjectColour(int type) {
    return type == 3 ? kExitCursor : type == 1 || type == 2 ? kActiveCursor : kOtherMask;
}

static void plot(gfx::Surface& s, int x, int y, uint16_t colour = kWorld) {
    if (x >= 0 && y >= 0 && x < s.w && y < s.h) s.px[(size_t)y * s.w + x] = colour;
}

// a line between two points of the world's pixels, both ends in; ox, oy (the view's scroll) come off after the rounding
static void line(gfx::Surface& s, float x0, float y0, float x1, float y1, uint16_t colour = kWorld, int ox = 0,
                 int oy = 0) {
    int steps = (int)std::max(std::abs(x1 - x0), std::abs(y1 - y0)) + 1;
    for (int k = 0; k <= steps; k++)
        plot(s, (int)(x0 + (x1 - x0) * k / steps) - ox, (int)(y0 + (y1 - y0) * k / steps) - oy, colour);
}

// the arcade maps' ANNMASKA<n> are click areas. SFOCUSSEL's handler for the name says what the hand does
// over one: cursor.ann's exit is the red hand, active the orange. the graphics a platformer's walls are
// made of are the world
uint16_t collisionColour(objects::Container* scene, const std::string& name) {
    if (name.rfind("ANNMASKA", 0) != 0) return kWorld;
    // no hand to change: not a click area but a wall (the tunnel's)
    if (!scene || !scene->getObject("SFOCUSSEL")) return kWorld;
    bool exit = false, active = false;
    auto look = [&](const std::string& code) {
        exit = exit || code.find("CURSOR^SET(\"EXIT\")") != std::string::npos;
        active = active || code.find("CURSOR^SET(\"ACTIVE\")") != std::string::npos;
    };
    auto* sel = scene ? scene->getObject("SFOCUSSEL") : nullptr;
    if (auto* list = sel ? sel->handlersFor("ONCHANGED^" + name) : nullptr)
        for (auto& h : *list) {
            if (!h.beh) continue;
            const std::string& code = h.beh->code();
            look(code);
            // a condition's branches, when it only sometimes does
            for (size_t at = code.find("BFITMP"); at != std::string::npos; at = code.find("BFITMP", at + 1)) {
                size_t to = at + 6;
                while (to < code.size() && std::isdigit((unsigned char)code[to])) to++;
                if (auto* b = dynamic_cast<objects::Behaviour*>(scene->getObject(code.substr(at, to - at)))) look(b->code());
            }
        }
    return exit ? kExitCursor : active ? kActiveCursor : kOtherMask;
}

// the frame a graphic shows now: its outline is traced once
static const void* frameKey(const gfx::Drawable* d) {
    if (auto* a = dynamic_cast<const objects::Animo*>(d)) return a->currentBitmap();
    if (auto* i = dynamic_cast<const objects::Image*>(d)) return i->bitmap();
    return d;
}

// where what is solid in a w by h table meets what is not: fill(y, row) gives row y, w bytes
template <class Fill>
static std::vector<std::pair<int16_t, int16_t>> traceEdge(int w, int h, Fill&& fill) {
    std::vector<std::pair<int16_t, int16_t>> line;
    // the table once, with an empty edge around it: a screen sized one is half a million pixels,
    // asking the graphic five times for each took 100 ms and showed
    const int stride = w + 2;
    std::vector<uint8_t> solid((size_t)stride * (h + 2), 0);
    for (int y = 0; y < h; y++) fill(y, solid.data() + (size_t)(y + 1) * stride + 1);
    for (int y = 0; y < h; y++) {
        const uint8_t* row = solid.data() + (size_t)(y + 1) * stride + 1;
        for (int x = 0; x < w; x++)
            if (row[x] && (!row[x - 1] || !row[x + 1] || !row[x - stride] || !row[x + stride]))
                line.push_back({(int16_t)x, (int16_t)y});
    }
    return line;
}

void DebugOverlay::maskOutline(gfx::Surface& s, const gfx::Drawable* d, uint16_t colour) {
    // the whole graphic, its bounding box stops at the screen's edges
    gfx::Rect r = d->getRect();
    const int w = std::max(r.x1 - r.x0, 0), h = std::max(r.y1 - r.y0, 0);
    const std::pair<const void*, uint64_t> key{frameKey(d), turnStamp(d) ^ ((uint64_t)w << 32 | (uint32_t)h)};
    auto it = outlines_.find(key);
    if (it == outlines_.end()) {
        if (outlines_.size() > 512) outlines_.clear();
        const bool alpha = d->hasAlpha();
        it = outlines_.emplace(key, traceEdge(w, h, [&](int y, uint8_t* row) {
            if (alpha) d->alphaRow(r.x0, r.y0 + y, w, row);
            else std::memset(row, 0xff, (size_t)w);
        })).first;
    }
    // where a graphic runs off the top or bottom of the screen its own edge is no line
    int lastRow = r.y1 - r.y0 - 1;
    for (auto& p : it->second) {
        if ((p.second == 0 && r.y0 <= 0) || (p.second == lastRow && r.y1 >= s.h)) continue;
        plot(s, r.x0 + p.first, r.y0 + p.second, colour);
    }
}

// the frame a link of a filter found, before the filter: what its backup kept. false when the frame shown is
// not one it filtered
static bool sizeBefore(const objects::StaticFilter::Record& r, int& w, int& h) {
    w = h = -1;
    if (auto* an = dynamic_cast<const objects::Animo*>(r.gfx)) {
        const int i = an->image;
        if (!r.backups) return i >= 0;
        if (i < 0 || i >= (int)r.saved.size() || i >= (int)r.done.size() || !r.done[(size_t)i]) return false;
        const objects::Animo::ImageState& st = r.saved[(size_t)i];
        // no geometry of its own yet: the file's
        if (st.geo) w = st.w, h = st.h;
        else if (an->data() && i < (int)an->data()->file.images.size())
            w = an->data()->file.images[(size_t)i].w, h = an->data()->file.images[(size_t)i].h;
        return true;
    }
    if (!r.backups) return true;
    if (dynamic_cast<const objects::Image*>(r.gfx)) {
        if (r.imgBmp) w = r.imgBmp->w, h = r.imgBmp->h;
        return true;
    }
    w = r.gobjW;
    h = r.gobjH;
    return true;
}

// the ROTATE and SCALE filters of the scene, its episode and the application, by the graphic they are linked to
void DebugOverlay::findTurns(engine::Runtime& rt) {
    turns_.clear();
    objects::Container* cs[] = {rt.currentScene(), rt.currentEpisode(), rt.app()};
    for (objects::Container* c : cs) {
        if (!c) continue;
        for (objects::Object* o : c->elements()) {
            if (o->type() != objects::TStaticFilter) continue;
            auto* f = dynamic_cast<const objects::StaticFilter*>(o);
            if (!f || !f->capGeometry()) continue;
            for (auto& r : f->records()) {
                int w, h;
                if (r->gfx && sizeBefore(*r, w, h)) turns_[r->gfx].push_back({f, r.get(), w, h});
            }
        }
    }
}

uint64_t DebugOverlay::turnStamp(const gfx::Drawable* d, std::vector<Turn>* turns) const {
    uint64_t stamp = 0;
    auto mix = [&](const void* p, size_t n) {
        if (!stamp) stamp = 1469598103934665603ull;
        for (size_t i = 0; i < n; i++) stamp = (stamp ^ ((const uint8_t*)p)[i]) * 1099511628211ull;
    };
    auto it = turns_.find(d);
    if (it != turns_.end()) {
        for (const Turn& t : it->second) {
            const objects::StaticFilter::Geometry& g = static_cast<const objects::StaticFilter::Record*>(t.link)->ran;
            const double v[] = {(double)(int)t.filter->kind, g.angle, (double)g.smooth, g.factorX, g.factorY,
                                (double)g.byCenter, (double)g.scaleSmooth, (double)t.w, (double)t.h};
            mix(v, sizeof v);
        }
        if (turns) *turns = it->second;
    }
    float a[3];
    auto* an = dynamic_cast<const objects::Animo*>(d);
    if (an && an->turnOfFrame(a[0], a[1], a[2])) mix(a, sizeof a);
    return stamp;
}

// where a graphic's frame is on the screen, whole: an animation's has its frame's offset in
static gfx::Rect shownRect(const gfx::Drawable* d) {
    auto* an = dynamic_cast<const objects::Animo*>(d);
    if (!an || an->image < 0 || an->image >= an->numImages()) return d->getRect();
    const int x = an->drawnX(), y = an->drawnY();
    return {x, y, x + an->frameW(an->image), y + an->frameH(an->image)};
}

const DebugOverlay::Shape* DebugOverlay::shapeOf(const gfx::Drawable* d) {
    std::vector<Turn> turns;
    const uint64_t stamp = turnStamp(d, &turns);
    if (!stamp) return nullptr;
    const std::pair<const void*, uint64_t> key{frameKey(d), stamp};
    auto it = shapes_.find(key);
    if (it != shapes_.end()) return it->second.ok ? &it->second : nullptr;
    if (shapes_.size() > 512) shapes_.clear();
    Shape& shape = shapes_[key];
    // the frame as the filters left it, and as it shows: rikn's redraw turns it once more
    int w = 0, h = 0, shownW = 0, shownH = 0;
    float angle = 0, sx = 1, sy = 1;
    auto* an = dynamic_cast<const objects::Animo*>(d);
    const bool annTurn = an && an->turnOfFrame(angle, sx, sy);
    if (an) {
        if (an->image < 0 || an->image >= an->numImages()) return nullptr;
        w = an->imageW(an->image), h = an->imageH(an->image);
        shownW = an->frameW(an->image), shownH = an->frameH(an->image);
    } else if (auto* im = dynamic_cast<const objects::Image*>(d)) {
        if (!im->bitmap()) return nullptr;
        shownW = w = im->bitmap()->w, shownH = h = im->bitmap()->h;
    } else {
        objects::gobjSize(d, w, h);
        shownW = w, shownH = h;
    }
    constexpr int kMost = 2048;
    if (turns.size() > 3 || w <= 0 || h <= 0 || w > kMost || h > kMost) return nullptr;
    // a rect of w by h, every pixel solid
    auto whole = [](int bw, int bh) {
        formats::Bitmap b;
        b.w = bw, b.h = bh;
        b.px.assign((size_t)bw * bh, 0);
        b.alpha.assign(b.px.size(), 0xff);
        return b;
    };
    // the order the links were made in is not kept: the one whose sizes add up, from each backup to the next
    // and to the frame as it is
    std::vector<size_t> order(turns.size());
    std::iota(order.begin(), order.end(), (size_t)0);
    formats::Bitmap b;
    bool found = false;
    do {
        b = order.empty() ? whole(w, h) : formats::Bitmap{};
        bool fits = true;
        for (size_t k : order) {
            const Turn& t = turns[k];
            const objects::StaticFilter& f = *t.filter;
            const objects::StaticFilter::Geometry& g = static_cast<const objects::StaticFilter::Record*>(t.link)->ran;
            if (k == order[0]) {
                fits = t.w > 0 && t.h > 0 && t.w <= kMost && t.h <= kMost;
                if (fits) b = whole(t.w, t.h);
            }
            fits = fits && b.w == t.w && b.h == t.h;
            const bool scale = f.kind == objects::StaticFilter::Kind::Scale;
            // a factor of 0 divides by it
            if (!fits || (scale && !(g.factorX > 0 && g.factorY > 0))) {
                fits = false;
                break;
            }
            // SMOOTH's devil kernel keeps its state in globals and gives the same size: the plain one for the shape
            b = scale && g.scaleSmooth >= 1 ? gfx::scaleFilter(b, g.factorX, g.factorY, g.byCenter).bmp : f.turned(b, g).bmp;
            fits = b.w <= kMost && b.h <= kMost;
        }
        found = fits && b.w == w && b.h == h;
    } while (!found && std::next_permutation(order.begin(), order.end()));
    if (!found) return nullptr;
    if (annTurn) {
        formats::Bitmap out;
        int moveX = 0, moveY = 0;
        if (engine::game().turnFrame && engine::game().turnFrame(b, angle, sx, sy, out, moveX, moveY)) b = std::move(out);
    }
    if (b.w != shownW || b.h != shownH || b.alpha.size() < (size_t)std::max(b.w, 0) * (size_t)std::max(b.h, 0)) return nullptr;
    shape.edge = traceEdge(b.w, b.h, [&](int y, uint8_t* row) { std::memcpy(row, &b.alpha[(size_t)y * b.w], (size_t)b.w); });
    if (shape.edge.empty()) return nullptr;
    shape.box = {b.w, b.h, 0, 0};
    for (auto& p : shape.edge) {
        shape.box.x0 = std::min<int>(shape.box.x0, p.first);
        shape.box.y0 = std::min<int>(shape.box.y0, p.second);
        shape.box.x1 = std::max<int>(shape.box.x1, p.first + 1);
        shape.box.y1 = std::max<int>(shape.box.y1, p.second + 1);
    }
    shape.ok = true;
    return &shape;
}

// a line where a cell a walker can be on meets one it can't: that is the wall
void drawWalkOutline(gfx::Surface& s, const std::map<long long, objects::Value>& cells, long long row, int cell, int sx, int sy) {
    auto lit = [&](long long at) {
        auto it = cells.find(at);
        return it != cells.end() && it->second.toInt() > 0;
    };
    for (auto& [at, v] : cells) {
        if (v.toInt() <= 0) continue;
        int cx = (int)(at % row), cy = (int)(at / row);
        int x0 = (cx - 1) * cell - sx, y0 = (cy - 1) * cell - sy, x1 = x0 + cell, y1 = y0 + cell;
        if (x1 < 0 || y1 < 0 || x0 >= s.w || y0 >= s.h) continue;
        if (cy == 0 || !lit(at - row)) for (int x = x0; x <= x1; x++) plot(s, x, y0);
        if (!lit(at + row)) for (int x = x0; x <= x1; x++) plot(s, x, y1);
        if (cx == 0 || !lit(at - 1)) for (int y = y0; y <= y1; y++) plot(s, x0, y);
        if (cx + 1 >= row || !lit(at + 1)) for (int y = y0; y <= y1; y++) plot(s, x1, y);
    }
}

// a WORLD's Sekai (riwc's; ric's later fills the same SekaiState): the geoms its ode collides and the waypoint meshes
// its paths are found on, where World puts a linked graphic (overlay_sekai.h). one colour a shape kind, a lighter one
// for a dynamic body, grey for a geom ode leaves out or a waypoint switched off
// bright yellow, (0xff, 0xff, 0x00) in 565
static constexpr uint16_t kSekaiPath = (0xff >> 3) << 11 | (0xff >> 2) << 5 | (0x00 >> 3);
static constexpr uint16_t kSekaiColour[SekaiLine::Kinds][2] = {
    {0xfd20, 0xffe0},  // box: orange, yellow
    {0x901f, 0xf81f},  // sphere: violet, magenta
    {0x03ff, 0x07ff},  // capped cylinder: azure, cyan
    {0xffff, 0xffff},  // plane: white
    {0xf800, 0xfc10},  // trimesh: red, pink
    {kWorld, kWorld},  // waypoint mesh: the paths, as rikn's walk grid and rtype's walls
    {kSekaiPath, kSekaiPath},  // the way an entity walks (drawPaths, over the boxes)
};
static constexpr uint16_t kSekaiOff = 0x8410;

void DebugOverlay::drawSekai(engine::Runtime& rt) {
    sekaiOn_ = false;
#ifdef BLOOMOO_HAS_riwc
    objects::Container* sc = rt.currentScene();
    if (!sc) return;
    // the WORLD by name, looked for now and then: a script can delete it between two looks
    if (worldScene_ != sc || ++worldAge_ >= 30) {
        worldScene_ = sc;
        worldAge_ = 0;
        worldName_.clear();
        for (objects::Object* o : sc->objects())
            if (objects::sekaiStateRiwc(o, nullptr)) {
                worldName_ = o->name();
                break;
            }
    }
    if (worldName_.empty() || !objects::sekaiStateRiwc(sc->getObject(worldName_), &sekaiState_)) return;
    sekaiLines(sekaiState_, out_.w, out_.h, sekai_);
    sekaiOn_ = true;
    for (const SekaiLine& l : sekai_.lines) {
        if (l.kind == SekaiLine::Path) continue;  // drawPaths, after the boxes
        const uint16_t c = l.flags & SekaiLine::Disabled
                               ? kSekaiOff
                               : kSekaiColour[l.kind][l.flags & SekaiLine::Dynamic ? 1 : 0];
        line(out_, l.x0, l.y0, l.x1, l.y1, c);
    }
#else
    (void)rt;
#endif
}

void DebugOverlay::drawPaths() {
    if (!sekaiOn_) return;
    for (const SekaiLine& l : sekai_.lines)
        if (l.kind == SekaiLine::Path) line(out_, l.x0, l.y0, l.x1, l.y1, kSekaiPath);
}

const std::string& DebugOverlay::fileOf(const gfx::Drawable* d) {
    auto f = annNames_.find(d);
    if (f != annNames_.end()) return f->second;
    std::string n;
    if (auto* an = dynamic_cast<const objects::Animo*>(d)) n = an->fileName();
    else if (auto* im = dynamic_cast<const objects::Image*>(d)) n = im->debugFile();
    size_t slash = n.find_last_of("/\\");
    if (slash != std::string::npos) n.erase(0, slash + 1);
    size_t dot = n.rfind('.');
    if (dot != std::string::npos) n.erase(dot);
    if (annNames_.size() > 2048) annNames_.clear();
    return annNames_.emplace(d, std::move(n)).first->second;
}

void DebugOverlay::drawLabel(engine::Runtime& rt, const gfx::Drawable* d, const gfx::Rect& r, int priority,
                             uint16_t colour, bool hidden, Taken& taken) {
    if (r.empty() || r.x1 <= 0 || r.y1 <= 0 || r.x0 >= out_.w || r.y0 >= out_.h) return;
    // below the readout's four lines (48 px), ten pixels a line: the font's seven, its shadow and a gap
    constexpr int kTop = 50, kLine = 10, kBand = 32;
    auto& bands = taken.bands;
    if (bands.empty()) bands.resize((size_t)(out_.h + 8 * 64) / kBand + 1);
    // room for a block of w by h at x, y: moved into the picture and below the readout, and below any label it
    // would cover. false when it still covers one after a few steps down: a heap of masks in one place may overlap
    // rather than run off the screen. only the blocks drawn near it are asked: two thousand labels were four
    // million looks a frame
    auto room = [&](int& x, int& y, int w, int h, int steps) {
        x = std::clamp(x, 0, std::max(0, out_.w - w));
        y = std::max(y, kTop);
        bool moved = true;
        for (int step = 0; step < steps && moved; step++) {
            moved = false;
            for (int band = y / kBand; band <= (y + h - 1) / kBand && band < (int)bands.size(); band++)
                for (size_t i : bands[(size_t)band]) {
                    const gfx::Rect& t = taken.rects[i];
                    if (x < t.x1 && x + w > t.x0 && y < t.y1 && y + h > t.y0) {
                        y = t.y1;
                        moved = true;
                    }
                }
        }
        return !moved;
    };
    // the green boxes' style: the debug font with its dark shadow, in the outline's colour
    auto put = [&](int x, int y, int w, const std::vector<std::string>& lines) {
        const int h = (int)lines.size() * kLine;
        for (int band = y / kBand; band <= (y + h - 1) / kBand && band < (int)bands.size(); band++)
            bands[(size_t)band].push_back(taken.rects.size());
        taken.rects.push_back({x, y, x + w, y + h});
        for (size_t i = 0; i < lines.size(); i++) gfx::drawDebugText(out_, x, y + (int)i * kLine, lines[i], colour);
        return y + h;
    };
    auto widest = [](const std::vector<std::string>& lines) {
        size_t n = 0;
        for (auto& l : lines) n = std::max(n, l.size());
        return (int)n * 6;
    };
    char buf[64];
    // the place is the game's: its bounding box
    const gfx::Rect at = d->boundingBox();
    std::snprintf(buf, sizeof buf, "%d,%d p%d", at.x0, at.y0, priority);
    const std::string& name = nameOf(rt, d);
    int x = r.x0 + 2, y = r.y0 + 2;
    const int w = (int)std::max(name.size(), std::strlen(buf)) * 6;
    // a hidden graphic's goes where its box is or nowhere, before anything is made for it: a heap of clones never
    // shown would bury the rest, and looking for room for each took a millisecond
    if (!room(x, y, w, 2 * kLine, hidden ? 1 : 8) && hidden) return;
    std::vector<std::string> top = {name, buf}, bottom;
    std::string file = fileOf(d);
    // an animation: the event it plays and its ann; an image: its file alone
    if (auto* an = dynamic_cast<const objects::Animo*>(d)) {
        std::string ev = an->eventName(-1);
        bottom.push_back(ev.empty() ? "-" : ev);
    }
    bottom.push_back(file.empty() ? "-" : file);
    Label l{colour, top, x, y};
    l.lines.insert(l.lines.end(), bottom.begin(), bottom.end());
    labels_.push_back(std::move(l));
    const int topEnd = put(x, y, w, top);
    // bottom left inside the box, never above the name
    x = r.x0 + 2, y = std::max(r.y1 - 2 - (int)bottom.size() * kLine, topEnd);
    const int bw = widest(bottom);
    room(x, y, bw, (int)bottom.size() * kLine, 8);
    put(x, y, bw, bottom);
}

void DebugOverlay::drawCollisions(engine::Runtime& rt) {
    gfx::Surface& s = out_;
    for (auto& o : collisionsReady_) maskOutline(s, o.d, o.colour);
    objects::Container* sc = rt.currentScene();
    if (!sc) return;
#ifdef BLOOMOO_HAS_rikwa
    // inertia_rikwa.cpp is built only with rikwa
    objects::InertiaShapes in;
    if (objects::inertiaShapes(sc->getObject("EXTWORLD"), in)) {
        for (auto& w : in.walls)
            for (size_t i = 0; i + 3 < w.size(); i += 2)
                // on the screen, where the view has scrolled to
                line(s, w[i], w[i + 1], w[i + 2], w[i + 3], kWorld, rt.canvas().backgroundX(), rt.canvas().backgroundY());
    }
#endif
    drawSekai(rt);
    // the walkers: their list is walked now and then, there are two thousand objects in some scenes
    if (walkersScene_ != sc || ++walkersAge_ >= 30) {
        walkersScene_ = sc;
        walkersAge_ = 0;
        walkers_.clear();
        for (objects::Object* o : sc->objects())
            // the scene and its episode are in the scene's own table on its first visit
            if (auto* c = o->type() == objects::TScene || o->type() == objects::TEpisode ? nullptr : dynamic_cast<objects::Container*>(o))
                if (dynamic_cast<objects::MultiArray*>(c->getObject("ARRMAPA")) && c->getObject("IGRID")) walkers_.push_back(c->name());
    }
    for (const std::string& name : walkers_) {
        auto* w = dynamic_cast<objects::Container*>(sc->getObject(name));
        if (!w) continue;
        auto* map = dynamic_cast<objects::MultiArray*>(w->getObject("ARRMAPA"));
        auto* grid = w->getObject("IGRID");
        if (!map || !grid || map->sizes.size() < 2 || map->sizes[0] <= 0) continue;
        int cell = grid->value().toInt();
        if (cell <= 0) continue;
        auto number = [&](const char* n) {
            objects::Object* o = w->getObject(n);
            return o ? o->value().toInt() : 0;
        };
        drawWalkOutline(s, map->cells, map->sizes[0], cell, number("ISCROLLPOSX"), number("ISCROLLPOSY"));
    }
}

// riu's platform scenes (overlay_plat_riu.h). the map is IMGALPHA's alpha table, indexed by the screen's x and y as
// the probes are: a quarter of its kind's colour over each area and its edge whole. rex's probes are a cross each
// with its letter, the hit probe's candidates boxed in their kind's colour (graphicsAt's box: right and bottom in)
#ifdef BLOOMOO_HAS_riu
const PlatView* DebugOverlay::platView() const { return plat_ && plat_->on ? plat_.get() : nullptr; }

void DebugOverlay::lookPlat(engine::Runtime& rt) {
    if (std::strcmp(engine::game().key, "riu") != 0) {
        if (plat_) plat_->on = false;
        return;
    }
    if (!plat_) plat_ = std::make_shared<PlatView>();
    std::vector<std::pair<const gfx::Drawable*, std::string>> hit;
    if (platScene(rt.currentScene()))
        for (auto& it : rt.canvas().items())
            if (it.priority == kPlatHitPriority && it.d->isVisible()) hit.push_back({it.d, nameOf(rt, it.d)});
    platLook(rt.currentScene(), hit, *plat_);
}

static void blendQuarter(gfx::Surface& s, int x, int y, uint16_t c) {
    if (x < 0 || y < 0 || x >= s.w || y >= s.h) return;
    uint16_t& d = s.px[(size_t)y * s.w + x];
    const int r = ((c >> 11) + 3 * (d >> 11)) / 4, g = (((c >> 5) & 63) + 3 * ((d >> 5) & 63)) / 4, b = ((c & 31) + 3 * (d & 31)) / 4;
    d = (uint16_t)(r << 11 | g << 5 | b);
}

void DebugOverlay::drawPlatMap() {
    const PlatView* v = platView();
    if (!v) return;
    for (const PlatView::Run& r : v->runs) {
        if (r.y >= out_.h) break;
        const uint16_t c = platColour(r.kind);
        for (int x = r.x0; x < std::min<int>(r.x1, out_.w); x++) blendQuarter(out_, x, r.y, c);
    }
    for (int k = 0; k < (int)PlatKind::Kinds; k++)
        for (auto& p : v->edge[k]) plot(out_, p.first, p.second, platColour((PlatKind)k));
}

void DebugOverlay::drawPlatProbes() {
    const PlatView* v = platView();
    if (!v) return;
    const uint16_t c = platColour(PlatKind::Rex);
    auto cross = [&](int x, int y, const char* tag, int tx, int ty) {
        // a dark rim first: the cross reads on the yellow and white of the map
        for (int d = -4; d <= 4; d++)
            for (int o = -1; o <= 1; o += 2) {
                plot(out_, x + d, y + o, 0);
                plot(out_, x + o, y + d, 0);
            }
        for (int d = -4; d <= 4; d++) {
            plot(out_, x + d, y, c);
            plot(out_, x, y + d, c);
        }
        gfx::drawDebugText(out_, x + tx, y + ty, tag, c);
    };
    cross(v->hx, v->hy, "h", 6, -9);
    cross(v->fx, v->fy, "f", -12, 2);
    cross(v->mx, v->my, "m", 6, 2);
}

void DebugOverlay::placePlatLegend(engine::Runtime& rt) {
    platLegend_ = {};
    const PlatView* v = platView();
    if (!v || v->legend.empty()) return;
    size_t wide = 0;
    for (auto& l : v->legend) wide = std::max(wide, l.second.size());
    const int sw = rt.screen.w, sh = rt.screen.h;
    const int w = (int)wide * 6 + 20, h = (int)v->legend.size() * 10 + 6;
    // below the readout's band in the modes with texts, below the tas hud's lines and the x20 mark in all
    const int top = std::max(texts() ? readoutRect(sw).y1 + 2 : topInset + 2, 18);
    // a game hotspot (a button, an image set as one) under it: lower, 8 px a step, the hotspots asked every 8 px
    // (findAt reads, it changes nothing)
    auto free = [&](const gfx::Rect& r) {
        for (int y = r.y0; y < r.y1 + 8; y += 8)
            for (int x = r.x0; x < r.x1 + 8; x += 8)
                if (rt.input().findAt(rt.canvas(), std::min(x, r.x1 - 1), std::min(y, r.y1 - 1))) return false;
        return true;
    };
    for (int y = top; y + h <= sh; y += 8) {
        const gfx::Rect r{sw - w - 2, y, sw - 2, y + h};
        if (free(r)) {
            platLegend_ = r;
            return;
        }
    }
    platLegend_ = {sw - w - 2, top, sw - 2, top + h};
}

void DebugOverlay::drawPlatLegend() {
    const PlatView* v = platView();
    const gfx::Rect r = platLegendRect();
    if (!v || r.empty()) return;
    // half dark: the game shows through
    for (int y = std::max(r.y0, 0); y < std::min(r.y1, out_.h); y++)
        for (int x = std::max(r.x0, 0); x < std::min(r.x1, out_.w); x++) {
            uint16_t& d = out_.px[(size_t)y * out_.w + x];
            d = (uint16_t)((d >> 1) & 0x7bef);
            d = (uint16_t)((d >> 1) & 0x7bef);
        }
    int y = r.y0 + 3;
    for (auto& [kind, text] : v->legend) {
        const uint16_t c = platColour(kind);
        gfx::fillDebugRect(out_, {r.x0 + 4, y, r.x0 + 12, y + 8}, c);
        gfx::drawDebugText(out_, r.x0 + 16, y, text, c);
        y += 10;
    }
}
#else
const PlatView* DebugOverlay::platView() const { return nullptr; }
void DebugOverlay::lookPlat(engine::Runtime&) {}
void DebugOverlay::drawPlatMap() {}
void DebugOverlay::drawPlatProbes() {}
void DebugOverlay::placePlatLegend(engine::Runtime&) {}
void DebugOverlay::drawPlatLegend() {}
#endif

void DebugOverlay::follow(engine::Runtime& rt) {
    // the picture was just composed, before the pass's scripts: the overlay of that same state. a World moves its
    // linked graphics and its camera in MOVEOBJECTS after it, so a look after the pass (compose) was a step ahead of
    // the picture wherever the camera or a body moved
    rt.composed = [this, &rt] {
        if (!on()) return;
        build(rt);
        body_ = out_;
        bodyMode_ = mode;
        bodyInset_ = topInset;
        bodyScene_ = rt.currentScene();
        bodyValid_ = true;
    };
}

const gfx::Surface& DebugOverlay::compose(engine::Runtime& rt) {
    if (!on()) {
        bodyValid_ = false;
        out_ = rt.screen;
    } else if (bodyValid_ && bodyMode_ == mode && bodyInset_ == topInset && bodyScene_ == rt.currentScene() && body_.w == rt.screen.w &&
               body_.h == rt.screen.h) {
        // the one follow drew with the last picture: no pass since, or one that composed it
        out_ = body_;
    } else {
        // nothing followed (the checks), or the mode is new since the last picture: the state as it is now
        build(rt);
    }
    if (fastMark) {
        gfx::fillDebugRect(out_, {out_.w - 34, 2, out_.w - 2, 16}, kBack);
        gfx::drawDebugText(out_, out_.w - 30, 5, "x20", kWhite);
    }
    drawNote();
    // (only in the cycle's last mode: the other modes keep the picture free)
    if (mode == AllHidden && !tasHelp.empty()) {
        std::vector<std::string> lines;
        for (size_t a = 0; a <= tasHelp.size();) {
            size_t b = tasHelp.find('\n', a);
            if (b == std::string::npos) b = tasHelp.size();
            lines.push_back(tasHelp.substr(a, b - a));
            a = b + 1;
        }
        // stacked above the tas hud's input row and seek bar (tas.h keyHelpRect)
        size_t wide = 0;
        for (auto& l : lines) wide = std::max(wide, l.size());
        const gfx::Rect r = tas::keyHelpRect(out_.w, out_.h, (int)lines.size(), (int)wide);
        gfx::fillDebugRect(out_, r, kBack);
        for (size_t i = 0; i < lines.size(); i++) gfx::drawDebugText(out_, 4, r.y0 + 2 + 11 * (int)i, lines[i], kWhite);
    }
    return out_;
}

void DebugOverlay::build(engine::Runtime& rt) {
    gfx::Canvas& cv = rt.canvas();
    char buf[160];
    if (namesScene_ != rt.currentScene()) {
        namesScene_ = rt.currentScene();
        names_.clear();
        namesAge_ = 30;
    } else {
        namesAge_++;
        // a scene that restarted itself has new objects under the same scene: named now, not half a second on
        int newOnes = 0;
        for (auto& it : rt.canvas().items())
            if (names_.find(it.d) == names_.end() && ++newOnes > 8) {
                namesAge_ = 30;
                break;
            }
    }
    // what is asked of the objects comes before the picture: a load in there lets the page show
    // the last picture again, and a half drawn one flashed the readout on and off
    const bool labelled = texts();
    auto& in = rt.input();
    int mx = in.mouseX(), my = in.mouseY();
    // the topmost visible graphic under the mouse, the game's own cursor (an object named
    // CURSOR, or held by one) left out; debug readout only, hit testing is untouched
    gfx::Drawable* under = nullptr;
    int underPrio = -1;
    for (auto& it : cv.items()) {
        if (!labelled) break;
        if (!it.d->isVisible() || !it.d->boundingBox().contains(mx, my)) continue;
        // a frame still in the background stays there: its pixels would be decoded here, on the spot
        if (!it.d->readyToDraw()) continue;
        if (it.d->hasAlpha() && it.d->alphaAt(mx, my) == 0) continue;
        if (nameOf(rt, it.d) == "CURSOR") continue;
        if (underPrio <= it.priority) {
            underPrio = it.priority;
            under = it.d;
        }
    }
    std::string btn = "-";
    if (engine::HotSpot* h = labelled ? in.findAt(cv, mx, my) : nullptr)
        if (auto* b = dynamic_cast<objects::Button*>(h)) btn = b->name();
    findTurns(rt);
    // the masks too, asked here for the same reason: a frame still in the background keeps its box only
    collisionsReady_.clear();
    if (rt.currentScene() != colourScene_) {
        colourScene_ = rt.currentScene();
        collisionColours_.clear();
    }
    for (auto& it : cv.items()) {
        const std::string& name = nameOf(rt, it.d);
        if (!it.d->readyToDraw()) continue;
        int objectType = cursorObjectType(colourScene_, name);
        if (objectType >= 0) {
            collisionsReady_.push_back({it.d, cursorObjectColour(objectType), it.priority, it.d->boundingBox()});
            continue;
        }
        if (!isCollisionName(name)) continue;
        // BEHMOVE asks from priority 10 up: a clone of the rocks never placed stays at 9, on no rock, and hits nothing
        if (name.rfind("ANNPRZESZKM", 0) == 0 && it.priority < 10) continue;
        auto c = collisionColours_.find(name);
        if (c == collisionColours_.end()) c = collisionColours_.emplace(name, collisionColour(colourScene_, name)).first;
        collisionsReady_.push_back({it.d, c->second, it.priority, it.d->boundingBox()});
    }
    lookPlat(rt);
    placePlatLegend(rt);
    out_ = rt.screen;
    // the objects' own boxes over the world's lines
    drawCollisions(rt);
    drawPlatMap();
    boxed_.clear();
    const PlatView* plat = platView();
    for (auto& it : cv.items()) {
        gfx::Rect r = it.d->boundingBox();
        if (r.empty() || r.x1 <= 0 || r.y1 <= 0 || r.x0 >= out_.w || r.y0 >= out_.h) continue;
        if (isCollisionName(nameOf(rt, it.d)) || cursorObjectType(rt.currentScene(), nameOf(rt, it.d)) >= 0) continue;
#ifdef BLOOMOO_HAS_riu
        // one the hit probe can find: its box in its kind's colour, the right and bottom edges in as the test has them
        if (plat) {
            auto bx = std::find_if(plat->boxes.begin(), plat->boxes.end(), [&](const PlatView::Box& b) { return b.d == it.d; });
            if (bx != plat->boxes.end()) {
                const gfx::Rect in{bx->x0, bx->y0, bx->x1 + 1, bx->y1 + 1};
                // the covers (no handler of their own) dim and dotted: a grid of them over the scene
                const bool other = bx->kind == PlatKind::Other;
                const uint16_t colour = other ? dimmed(platColour(bx->kind)) : platColour(bx->kind);
                if (other) {
                    for (int x = std::max(in.x0, 0); x < std::min(in.x1, out_.w); x += 4) {
                        plot(out_, x, in.y0, colour);
                        plot(out_, x, in.y1 - 1, colour);
                    }
                    for (int y = std::max(in.y0, 0); y < std::min(in.y1, out_.h); y += 4) {
                        plot(out_, in.x0, y, colour);
                        plot(out_, in.x1 - 1, y, colour);
                    }
                } else {
                    gfx::drawDebugRect(out_, in, colour);
                }
                boxed_.push_back({it.d, colour, it.priority, in});
                continue;
            }
        }
#endif
        // a screen high tile's sides read as walls that are not there
        if (r.y1 - r.y0 >= out_.h) continue;
        // one the game does not show: dimmed in AllHidden, left out in the rest. the masks and click areas above
        // keep their colours, hidden is what they are and the colour says what they do
        if (!it.d->isVisible() && !showsHidden()) continue;
        const uint16_t colour = it.d->isVisible() ? kGreen : dimmed(kGreen);
        if (const Shape* shape = shapeOf(it.d)) {
            // turned or scaled: the edge of where its frame's rect went, not the box around that
            const gfx::Rect at = shownRect(it.d);
            for (auto& p : shape->edge) plot(out_, at.x0 + p.first, at.y0 + p.second, colour);
            r = {at.x0 + shape->box.x0, at.y0 + shape->box.y0, at.x0 + shape->box.x1, at.y0 + shape->box.y1};
        } else {
            gfx::drawDebugRect(out_, r, colour);
        }
        boxed_.push_back({it.d, colour, it.priority, r});
    }
    // the sekai ways over every box and line, under the labels
    drawPaths();
    // rex's probes over the boxes, the legend where no label goes
    drawPlatProbes();
    drawPlatLegend();
    labels_.clear();
    // outlines alone: no label, no readout
    if (!labelled) return;
    // the labels last, over every box and outline: the green boxes', then the outlined ones' (a mask, a click
    // area, a room's object) in their outline's colour
    Taken taken;
    if (plat && !platLegendRect().empty()) {
        const gfx::Rect lr = platLegendRect();
        taken.bands.resize((size_t)(out_.h + 8 * 64) / 32 + 1);
        for (int band = std::max(lr.y0, 0) / 32; band <= (lr.y1 - 1) / 32 && band < (int)taken.bands.size(); band++)
            taken.bands[(size_t)band].push_back(taken.rects.size());
        taken.rects.push_back(lr);
    }
    for (auto& o : boxed_) drawLabel(rt, o.d, o.box, o.priority, o.colour, !o.d->isVisible(), taken);
    for (auto& o : collisionsReady_) drawLabel(rt, o.d, o.box, o.priority, o.colour, false, taken);
    // the readout's dark band under its lines, below the tas hud's as they are (topInset): at 0 it lay under the hud
    // and the lines went over the picture and the labels, the scene's name (the plansza) unreadable on a light one
    gfx::fillDebugRect(out_, readoutRect(out_.w), kBack);
    if (threadNote_.empty()) {
#ifdef __EMSCRIPTEN__
        char* n = (char*)EM_ASM_PTR({ return stringToNewUTF8(Module.threadNote || '?'); });
        threadNote_ = n;
        free(n);
#else
        threadNote_ = "native";
#endif
    }
    // the scene and its board (plansza, platform/board.h), "-" without one
    std::string board = platform::currentBoard();
    std::snprintf(buf, sizeof buf, "episode %s, scene %s/%s, %s",
                  rt.currentEpisode() ? rt.currentEpisode()->name().c_str() : "-",
                  rt.currentScene() ? rt.currentScene()->name().c_str() : "-", board.empty() ? "-" : board.c_str(),
                  threadNote_.c_str());
    gfx::drawDebugText(out_, 4, topInset + 4, buf, kWhite);
    std::snprintf(buf, sizeof buf, "fps %.1f, frame %.2f ms, tick %.2f ms", fps_, frameMs_, passMs_);
    gfx::drawDebugText(out_, out_.w - 4 - (int)std::strlen(buf) * 6, topInset + 4, buf, kWhite);
    std::snprintf(buf, sizeof buf, "mouse %d,%d, under %s, button %s", mx, my,
                  under ? nameOf(rt, under).c_str() : "-", btn.c_str());
    gfx::drawDebugText(out_, 4, topInset + 16, buf, kYellow);
    if (sekaiOn_)
        std::snprintf(buf, sizeof buf, "bkg %d,%d, objects %zu, sekai %d geoms %d nodes %d paths%s", cv.backgroundX(),
                      cv.backgroundY(), cv.items().size(), sekai_.geoms, sekai_.nodes, sekai_.paths,
                      sekai_.capped ? " (trimesh edges capped)" : "");
    else
        std::snprintf(buf, sizeof buf, "bkg %d,%d, objects %zu", cv.backgroundX(), cv.backgroundY(),
                      cv.items().size());
    gfx::drawDebugText(out_, 4, topInset + 28, buf, kCyan);
    // web: what is fetched ahead of the scene, and what its scripts name that the build could not follow
    std::string ahead = vfs().aheadNote();
    if (!ahead.empty()) gfx::drawDebugText(out_, 4, topInset + 40, ahead.c_str(), kYellow);
}

}
