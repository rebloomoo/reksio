#include "platform/gamepicker.h"
#include "platform/esckey.h"

#include "audio/mixer.h"
#include "audio/pcm.h"
#include "formats/ann.h"
#include "formats/font.h"
#include "formats/png.h"
#include "gfx/surface.h"
#include "platform/datamenu.h"
#include "platform/discid.h"
#include "platform/dropzip.h"
#include "platform/filedialog.h"
#include "platform/hostpath.h"
#include "platform/stateslots.h"
#include "platform/isofs.h"
#include "platform/msgbox.h"
#include "platform/overlay.h"
#include "platform/pointerback.h"
#include "platform/pointers.h"
#include "platform/settings.h"
#include "platform/tas.h"
#include "platform/tilemenu.h"
#include "platform/video.h"
#include "platform/vfs.h"

#include <SDL3/SDL.h>
#include <webp/decode.h>
#include <algorithm>
#include <cstdio>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <sstream>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

namespace bloomoo::platform {

const std::vector<LauncherEntry>& launcherEntries() {
    static const std::vector<LauncherEntry> rows = {
        {"reksioiskarbpiratow", "Reksio i Skarb Pirat\xf3w", "risp"},
        {"reksioiufo", "Reksio i UFO", "riu"},
        {"reksioiczarodzieje", "Reksio i Czarodzieje", "ric"},
        {"reksioiwehikulczasu", "Reksio i Wehiku\xb3 Czasu", "riwc"},
        {"reksioikapitannemo", "Reksio i Kapitan Nemo", "rikn"},
        {"reksioikreteswakcji", "Reksio i Kretes w Akcji", "rikwa"},
    };
    return rows;
}
const char* const kLauncherCopyright = "\xa9 2002 - 2007 Aidem Media/Boombit";
// the version the builds show, cmake's BLOOMOO_VERSION (CMakeLists.txt, its one place)
#ifndef BLOOMOO_VERSION_TEXT
#error "BLOOMOO_VERSION_TEXT comes from CMakeLists.txt (BLOOMOO_VERSION)"
#endif
const char* const kLauncherVersion = "v" BLOOMOO_VERSION_TEXT;
const char kLauncherDot = '\xb7';
std::string launcherTitle() { return std::string("rebloomoo ") + kLauncherVersion; }
std::string launcherLine() { return launcherTitle() + "  " + kLauncherDot + "  " + kLauncherCopyright; }

static constexpr int kArtW = 150, kArtH = 210, kCols = 3, kPitchX = 240, kLabelGap = 10, kRowH = kArtH + 14 + 20, kRowGap = 12;

PickerLayout pickerLayout(size_t count, int w, int h) {
    PickerLayout l;
    l.labelGap = kLabelGap;
    int rows = ((int)count + kCols - 1) / kCols;
    int y0 = (h - (rows * kRowH + (rows - 1) * kRowGap)) / 2;
    int x0 = (w - ((kCols - 1) * kPitchX + kArtW)) / 2;
    for (int i = 0; i < (int)count; i++)
        l.arts.push_back({x0 + (i % kCols) * kPitchX, y0 + (i / kCols) * (kRowH + kRowGap), kArtW, kArtH});
    return l;
}

PickerRect pickerHovered(const PickerRect& a) {
    // 4% bigger, in whole pixels the same on both sides
    int w = (a.w * 26 / 25 + 1) & ~1, h = (a.h * 26 / 25 + 1) & ~1;
    return {a.x - (w - a.w) / 2, a.y - (h - a.h) / 2, w, h};
}

Picker::Picker(std::vector<bool> enabled, int w, int h) : enabled_(std::move(enabled)), layout_(pickerLayout(enabled_.size(), w, h)), w_(w), h_(h) {}

int Picker::hit(float x, float y) const {
    for (size_t i = 0; i < layout_.arts.size(); i++) {
        // the art as it is drawn now
        PickerRect r = (int)i == hover_ ? pickerHovered(layout_.arts[i]) : layout_.arts[i];
        if (enabled_[i] && r.has(x, y)) return (int)i;
    }
    return -1;
}

Picker::Outcome Picker::lift(int at) {
    int was = pressed_;
    pressed_ = -1;
    if (was < 0 || was != at) return None;
    chosen_ = at;
    return Chosen;
}

bool Picker::arrow(SDL_Keycode k) {
    NavDir d;
    switch (k) {
    case SDLK_UP: d = NavDir::Up; break;
    case SDLK_DOWN: d = NavDir::Down; break;
    case SDLK_LEFT: d = NavDir::Left; break;
    case SDLK_RIGHT: d = NavDir::Right; break;
    default: return false;
    }
    std::vector<std::pair<int, int>> mid;
    for (auto& a : layout_.arts) mid.push_back({a.x + a.w / 2, a.y + a.h / 2});
    owner_.key();
    const int at = navSpatial(mid, enabled_, hover_, d);
    if (at >= 0 && at != hover_) entered_ = true;
    if (at >= 0) hover_ = at;
    return true;
}

bool Picker::takeHoverEntered() {
    bool e = entered_;
    entered_ = false;
    return e;
}

void Picker::pointerMove(float x, float y) {
    // a move that does not move the pointer leaves the arrows' hover (navgrid.h)
    if (!owner_.mouseMove((int)x, (int)y)) return;
    int at = hit(x, y);
    if (at != hover_ && at >= 0) entered_ = true;
    hover_ = at;
    // off the pressed art: no long press of it any more (its lift there still picks it, as before)
    if (pressed_ >= 0 && at != pressed_) pressedAt_ = UINT64_MAX;
}

Picker::Outcome Picker::tick(uint64_t nowMs) {
    if (pressed_ < 0 || pressedAt_ == UINT64_MAX || nowMs < pressedAt_ || nowMs - pressedAt_ < kLongPressMs) return None;
    menu_ = pressed_;
    pressed_ = -1;
    return Menu;
}

Picker::Outcome Picker::handle(const SDL_Event& ev) {
    switch (ev.type) {
    case SDL_EVENT_QUIT:
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED: return Closed;
    case SDL_EVENT_MOUSE_MOTION: pointerMove(ev.motion.x, ev.motion.y); return None;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (ev.button.button == SDL_BUTTON_LEFT) pointerDown(ev.button.x, ev.button.y, ev.button.timestamp / 1000000);
        // the right button on an art: its menu at once, a left press under way picks nothing
        if (ev.button.button == SDL_BUTTON_RIGHT) {
            int at = hit(ev.button.x, ev.button.y);
            if (at < 0) return None;
            menu_ = at;
            pressed_ = -1;
            return Menu;
        }
        return None;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        return ev.button.button == SDL_BUTTON_LEFT ? pointerUp(ev.button.x, ev.button.y) : None;
    case SDL_EVENT_KEY_DOWN:
        // (escape is the settings' (pickGame): it opens and closes them, it never closes the launcher)
        if (arrow(ev.key.key)) return None;
        // enter or space: the one the arrows (or the mouse) lit
        if ((ev.key.key == SDLK_RETURN || ev.key.key == SDLK_KP_ENTER || ev.key.key == SDLK_SPACE) && hover_ >= 0 && enabled_[(size_t)hover_]) {
            chosen_ = hover_;
            pickX_ = pickY_ = -1;
            return Chosen;
        }
        // 1, 2, ...: the ones that can be picked, in order
        if (ev.key.key >= SDLK_1 && ev.key.key <= SDLK_9) {
            int want = (int)(ev.key.key - SDLK_1);
            for (size_t i = 0; i < enabled_.size(); i++)
                if (enabled_[i] && want-- == 0) {
                    chosen_ = (int)i;
                    return Chosen;
                }
        }
        return None;
    default: return None;
    }
}

namespace {

// the folder the launcher's "play tas recording..." last opened a movie from (this run's)
std::string& tasAnyLast() {
    static std::string d;
    return d;
}

// files of data/launcher by the names in its index
struct LauncherFiles {
    std::string root;
    std::map<std::string, std::pair<std::string, std::string>> rows;  // name -> stored, hash
    bool load() {
        auto idx = Vfs::readRaw(root + "/launcher/index.txt");
        if (!idx) return false;
        std::istringstream ss(*idx);
        std::string line;
        while (std::getline(ss, line)) {
            std::vector<std::string> c;
            size_t a = 0, b;
            while ((b = line.find('\t', a)) != std::string::npos) c.push_back(line.substr(a, b - a)), a = b + 1;
            c.push_back(line.substr(a));
            if (c.size() >= 4) rows[c[0]] = {c[1], c[3]};
        }
        return true;
    }
    std::string read(const std::string& name) const {
        auto it = rows.find(name);
        if (it == rows.end()) return "";
#ifdef __EMSCRIPTEN__
        auto d = Vfs::readRaw(root + "/" + it->second.first + "?h=" + it->second.second);
#else
        auto d = Vfs::readRaw(root + "/" + it->second.first);
#endif
        return d ? *d : "";
    }
};

uint16_t to565(uint8_t r, uint8_t g, uint8_t b) { return (uint16_t)((r >> 3) << 11 | (g >> 2) << 5 | b >> 3); }

formats::Bitmap decodeWebp(const std::string& d) {
    formats::Bitmap out;
    int w = 0, h = 0;
    uint8_t* rgb = WebPDecodeRGB((const uint8_t*)d.data(), d.size(), &w, &h);
    if (!rgb) return out;
    out.w = w, out.h = h;
    out.px.resize((size_t)w * h);
    for (size_t i = 0; i < out.px.size(); i++) out.px[i] = to565(rgb[i * 3], rgb[i * 3 + 1], rgb[i * 3 + 2]);
    WebPFree(rgb);
    return out;
}

// the channels of a 565 pixel at 8 bits
void split(uint16_t p, int& r, int& g, int& b) {
    r = (p >> 11) * 255 / 31, g = ((p >> 5) & 63) * 255 / 63, b = (p & 31) * 255 / 31;
}

formats::Bitmap scaled(const formats::Bitmap& s, int w, int h) {
    formats::Bitmap o;
    o.w = w, o.h = h;
    o.px.resize((size_t)w * h);
    for (int y = 0; y < h; y++) {
        float fy = (y + 0.5f) * s.h / h - 0.5f;
        int y0 = std::clamp((int)fy, 0, s.h - 1), y1 = std::min(y0 + 1, s.h - 1);
        float ty = std::max(fy - (float)y0, 0.f);
        for (int x = 0; x < w; x++) {
            float fx = (x + 0.5f) * s.w / w - 0.5f;
            int x0 = std::clamp((int)fx, 0, s.w - 1), x1 = std::min(x0 + 1, s.w - 1);
            float tx = std::max(fx - (float)x0, 0.f);
            float c[3] = {0, 0, 0};
            const int xs[2] = {x0, x1}, ys[2] = {y0, y1};
            const float wx[2] = {1 - tx, tx}, wy[2] = {1 - ty, ty};
            for (int j = 0; j < 2; j++)
                for (int i = 0; i < 2; i++) {
                    int r, g, b;
                    split(s.px[(size_t)ys[j] * s.w + xs[i]], r, g, b);
                    float f = wx[i] * wy[j];
                    c[0] += f * r, c[1] += f * g, c[2] += f * b;
                }
            o.px[(size_t)y * w + x] = to565((uint8_t)c[0], (uint8_t)c[1], (uint8_t)c[2]);
        }
    }
    return o;
}

// the middle of a picture in the shape w : h
formats::Bitmap cutTo(const formats::Bitmap& s, int w, int h) {
    int cw = s.w, ch = s.h;
    if (cw * h > ch * w) cw = ch * w / h;
    else ch = cw * h / w;
    formats::Bitmap o;
    o.w = cw, o.h = ch;
    o.px.resize((size_t)cw * ch);
    int x0 = (s.w - cw) / 2, y0 = (s.h - ch) / 2;
    for (int y = 0; y < ch; y++)
        for (int x = 0; x < cw; x++) o.px[(size_t)y * cw + x] = s.px[(size_t)(y + y0) * s.w + x + x0];
    return o;
}

// not ported: no colour, darker
void greyed(formats::Bitmap& b) {
    for (auto& p : b.px) {
        int r, g, bl;
        split(p, r, g, bl);
        int v = (r * 77 + g * 150 + bl * 29) >> 8;
        v = v * 3 / 5;
        p = to565((uint8_t)v, (uint8_t)v, (uint8_t)v);
    }
}

// where the ink of a text starts and ends, from where the drawing starts: the letters' advances
// hold empty columns at both ends, and the line empty rows above and below the letters
PickerRect textInk(const formats::FntFile& f, const std::string& t) {
    int x = 0, first = INT_MAX, last = INT_MIN, top = INT_MAX, bottom = INT_MIN;
    for (char c : t) {
        int i = f.find(c);
        if (c != ' ' && i >= 0) {
            int gx = f.glyphX(i), gw = f.glyphWidth(i);
            for (int xx = 0; xx < gw + 1 && gx + xx < f.w; xx++)
                for (int yy = 0; yy < f.h; yy++)
                    if (f.bmp.alpha[(size_t)yy * f.w + gx + xx]) {
                        first = std::min(first, x + xx);
                        last = std::max(last, x + xx);
                        top = std::min(top, yy);
                        bottom = std::max(bottom, yy);
                    }
        }
        x += f.letterWidth(0, c);
    }
    if (first > last) return {0, 0, 0, 0};
    return {first, top, last - first + 1, bottom - top + 1};
}


// the font's alpha, in one colour
void drawText(gfx::Surface& s, const formats::FntFile& f, int x, int y, const std::string& t, uint16_t color) {
    int cr, cg, cb;
    split(color, cr, cg, cb);
    for (char c : t) {
        int i = f.find(c);
        if (c != ' ' && i >= 0) {
            int gx = f.glyphX(i), gw = f.glyphWidth(i);
            for (int yy = 0; yy < f.h; yy++)
                for (int xx = 0; xx < gw + 1 && gx + xx < f.w; xx++) {
                    int a = f.bmp.alpha[(size_t)yy * f.w + gx + xx], px = x + xx, py = y + yy;
                    if (!a || px < 0 || py < 0 || px >= s.w || py >= s.h) continue;
                    uint16_t& d = s.px[(size_t)py * s.w + px];
                    int r, g, b;
                    split(d, r, g, b);
                    d = to565((uint8_t)((cr * a + r * (255 - a)) / 255), (uint8_t)((cg * a + g * (255 - a)) / 255), (uint8_t)((cb * a + b * (255 - a)) / 255));
                }
        }
        x += f.letterWidth(0, c);
    }
}

void drawShadowed(gfx::Surface& s, const formats::FntFile& f, int x, int y, const std::string& t, uint16_t color) {
    drawText(s, f, x + 1, y + 1, t, 0);
    drawText(s, f, x, y, t, color);
}

// everything behind the settings at half its brightness
void darken(gfx::Surface& s) {
    for (auto& p : s.px) p = (uint16_t)((p >> 1) & 0x7bef);
}

void fillRect(gfx::Surface& s, const PickerRect& r, uint16_t c) {
    for (int y = std::max(r.y, 0); y < std::min(r.y + r.h, s.h); y++)
        for (int x = std::max(r.x, 0); x < std::min(r.x + r.w, s.w); x++) s.px[(size_t)y * s.w + x] = c;
}

void frameRect(gfx::Surface& s, const PickerRect& r, uint16_t c) {
    fillRect(s, {r.x, r.y, r.w, 1}, c);
    fillRect(s, {r.x, r.y + r.h - 1, r.w, 1}, c);
    fillRect(s, {r.x, r.y, 1, r.h}, c);
    fillRect(s, {r.x + r.w - 1, r.y, 1, r.h}, c);
}

// a 1 px square frame of c laid half over what is there (565, each channel the mean)
void frameHalf(gfx::Surface& s, const PickerRect& r, uint16_t c) {
    auto px = [&](int x, int y) {
        if (x < 0 || y < 0 || x >= s.w || y >= s.h) return;
        uint16_t& p = s.px[(size_t)y * s.w + x];
        p = (uint16_t)((((p ^ c) & 0xf7de) >> 1) + (p & c));
    };
    for (int x = r.x; x < r.x + r.w; x++) px(x, r.y), px(x, r.y + r.h - 1);
    for (int y = r.y + 1; y < r.y + r.h - 1; y++) px(r.x, y), px(r.x + r.w - 1, y);
}

}

PickerRect launcherTextInk(const formats::FntFile& f, const std::string& t) { return textInk(f, t); }

LauncherCorners launcherCorners(const formats::FntFile& f, int pictureW, int pictureH) {
    (void)pictureW;
    LauncherCorners c;
    // one line at the bottom left, where the copyright alone was: the window's title ("rebloomoo v1.0.0",
    // launcherTitle), two spaces, the font's middle dot (cp1250 0xb7), two spaces, the copyright,
    // each letter as far on as drawText moves (its width, no kerning)
    c.versionX = 8, c.versionY = pictureH - f.h - 4;
    c.dotX = c.versionX;
    for (char ch : launcherTitle() + "  ") c.dotX += f.letterWidth(0, ch);
    c.copyrightX = c.dotX + f.letterWidth(0, kLauncherDot) + 2 * f.letterWidth(0, ' '), c.copyrightY = c.versionY;
    return c;
}

void drawLauncherCorners(gfx::Surface& s, const formats::FntFile& f) {
    LauncherCorners c = launcherCorners(f, s.w, s.h);
    drawShadowed(s, f, c.copyrightX, c.copyrightY, kLauncherCopyright, 0xffff);
    drawShadowed(s, f, c.versionX, c.versionY, launcherTitle(), 0xffff);
    drawShadowed(s, f, c.dotX, c.versionY, std::string(1, kLauncherDot), 0xffff);
}

formats::Bitmap webpPicture(const std::string& d) { return decodeWebp(d); }
formats::Bitmap scaledPicture(const formats::Bitmap& s, int w, int h) { return scaled(s, w, h); }

#ifdef __EMSCRIPTEN__
EM_JS(int, soundCanPlay, (), { var c = Module.SDL3 && Module.SDL3.audioContext; return !c || c.state === 'running' ? 1 : 0; });
// the arts decoded once a page: the page keeps their pixels, the next instance takes them from there
EM_JS(int, keptArtSize, (const char* name, int* wh), {
    var a = Module.keptArt && Module.keptArt[UTF8ToString(name)];
    if (!a) return 0;
    HEAP32[wh >> 2] = a.w;
    HEAP32[(wh >> 2) + 1] = a.h;
    return a.px.length;
});
EM_JS(void, keptArtCopy, (const char* name, uint16_t* to), { HEAPU16.set(Module.keptArt[UTF8ToString(name)].px, to >> 1); });
EM_JS(void, keepArt, (const char* name, const uint16_t* px, int w, int h), {
    (Module.keptArt = Module.keptArt || {})[UTF8ToString(name)] = { w: w, h: h, px: HEAPU16.slice(px >> 1, (px >> 1) + w * h) };
});
// the launcher's picture with nothing over it, its arts, the gear and the hand: the page shows it at once
// when a game ends (web/index.html launcherBack), while that instance goes and the next one starts
EM_JS(int, launcherPictureWanted, (), { return Module.launcherPicture ? 0 : 1; });
EM_JS(void, keepLauncherPicture, (const uint16_t* px, int w, int h, const int* rects, int n, const char* keys, const uint8_t* hand, int hw, int hh, int hx, int hy), {
    var r = Array.from(HEAP32.subarray(rects >> 2, (rects >> 2) + n * 4)), k = UTF8ToString(keys).split('\n'), arts = [];
    for (var i = 0; i + 1 < n; i++) arts.push({ x: r[i * 4], y: r[i * 4 + 1], w: r[i * 4 + 2], h: r[i * 4 + 3], key: k[i] });
    var g = (n - 1) * 4;
    Module.launcherPicture = { px: HEAPU16.slice(px >> 1, (px >> 1) + w * h), w: w, h: h, arts: arts, gear: { x: r[g], y: r[g + 1], w: r[g + 2], h: r[g + 3] },
                               hand: hw > 0 ? { rgba: HEAPU8.slice(hand, hand + hw * hh * 4), w: hw, h: hh, x: hx, y: hy } : null };
    if (Module.launcherPictureCame) Module.launcherPictureCame();
});
// a tap on that picture before this one was up: the game picked there, the settings asked for
EM_JS(char*, heldPickTaken, (), {
    var k = Module.heldPick;
    if (!k) return 0;
    delete Module.heldPick;
    return stringToNewUTF8(k);
});
EM_JS(int, heldSettingsTaken, (), {
    var s = Module.heldSettings;
    delete Module.heldSettings;
    return s ? 1 : 0;
});
// a disc the page has for the launcher (web/disc.js: a drop on the page, the settings' "load custom iso", the copy it
// kept): its path "webdisc:<id>/<name>", taken; or null. Module.discOpen says the launcher takes one now
EM_JS(char*, discTaken, (), {
    var d = Module.disc ? Module.disc.take() : '';
    return d ? stringToNewUTF8(d) : 0;
});
EM_JS(void, discOpenSay, (int open), { Module.discOpen = open; });
// a zip dropped on the page while the launcher is up (web/disc.js): its bytes, taken; the page then does the writing
// of what the pane confirmed (web/tilemenu.js Module.dropZip)
EM_JS(int, dropZipSize, (), { return Module.dropZip && Module.dropZip.bytes && !Module.dropZip.taken ? Module.dropZip.bytes.length : -1; });
EM_JS(void, dropZipCopy, (char* to), { HEAPU8.set(Module.dropZip.bytes, to); Module.dropZip.taken = true; });
EM_JS(void, zipDropSay, (int open), { Module.zipDropOpen = open; });
EM_JS(void, dropZipLoad, (const char* games, const char* onlyGame), { if (Module.dropZip) Module.dropZip.load(UTF8ToString(games), UTF8ToString(onlyGame)); });
// the button it came by (web/tilemenu.js: a game's "load save" names its game, "load all data" says data): "game
// <key>", "data", "" a drop
EM_JS(char*, dropZipFor, (), {
    var z = Module.dropZip;
    return stringToNewUTF8(z && z.forGame ? 'game ' + z.forGame : z && z.forData ? 'data' : '');
});
// what the page says of its load: "" while it works
EM_JS(char*, dropZipResult, (), {
    var r = Module.dropZip && Module.dropZip.result;
    return stringToNewUTF8(r || '');
});
// the discs the page keeps, most recent first (web/disc.js keptList): "key\tlabel\tnote" lines; the note of one now
EM_JS(char*, keptListJs, (), { return stringToNewUTF8(Module.disc && Module.disc.keptList ? Module.disc.keptList() : ''); });
EM_JS(char*, keptNoteJs, (const char* key), { return stringToNewUTF8(Module.disc && Module.disc.keptNote ? Module.disc.keptNote(UTF8ToString(key)) : ''); });
static std::string takeJs(char* t) {
    std::string s = t ? t : "";
    std::free(t);
    return s;
}
// utf-8 as the launcher font's cp1250 ('?' for what it has not)
static std::string cp1250OfUtf8(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = (unsigned char)s[i];
        uint32_t u = c;
        size_t n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : 4;
        if (n > 1) {
            u = c & (0x7f >> n);
            for (size_t k = 1; k < n && i + k < s.size(); k++) u = u << 6 | ((unsigned char)s[i + k] & 0x3f);
        }
        i += n;
        unsigned char b = u < 0x10000 ? iso::cp1250Of((uint16_t)u) : 0;
        out += b ? (char)b : '?';
    }
    return out;
}
// a whole image an earlier build kept (web/disc.js): its path to convert, taken; or null
EM_JS(char*, convertTaken, (), {
    var d = Module.disc && Module.disc.convertTake ? Module.disc.convertTake() : '';
    return d ? stringToNewUTF8(d) : 0;
});
// its game's files told to the page, which packs them and lets the image go once the pack is whole
static void convertKept(const std::string& path) {
    std::string why;
    iso::Image img;
    auto src = iso::openFile(path, why);
    if (src && img.open(std::move(src), why)) {
        const discid::Result r = discid::identify(discid::ofImage(img));
        if (r.verdict == discid::Verdict::Pick) {
            iso::keepOnPage(path, discid::keptFiles(img, r), true, discid::keptKey(r), discid::keptLabel(r));
            return;
        }
        why = "no game of ours on it";
    }
    EM_ASM({ if (Module.disc) Module.disc.convertFailed(UTF8ToString($0)); }, why.c_str());
}
// a press held (or a right click) on an art of that picture: the game whose menu opens
EM_JS(char*, heldMenuTaken, (), {
    var k = Module.heldMenu;
    if (!k) return 0;
    delete Module.heldMenu;
    return stringToNewUTF8(k);
});
// a pane as the page sees it, told on a change: Module[name] = {open, hover, gear, close, rects, names, values,
// game}. rects: what comes before (the settings' gear), the close button, then each row
static void tellPane(const char* name, const Modal& m, bool gear, std::vector<int> r, const std::string& game) {
    static std::map<std::string, std::string> told;
    std::string values, names;
    for (auto& row : m.rows()) {
        values += (row.value ? row.value() : std::string()) + "\n";
        names += row.label + "\n";
    }
    std::string t = m.title() + "\n" + std::to_string(m.isOpen()) + " " + std::to_string(m.hover()) + " " + std::to_string(gear) + " " +
                    std::to_string(m.closeHover()) + " " + std::to_string(m.tipRow()) + " " + std::to_string(m.longPressed()) + " " + game + " " + values;
    if (told[name] == t) return;
    told[name] = t;
    const PickerRect& c = m.layout().close;
    r.insert(r.end(), {c.x, c.y, c.w, c.h});
    for (size_t i = 0; i < m.rows().size(); i++) {
        PickerRect q = m.rowAt(i);
        r.insert(r.end(), {q.x, q.y, q.w, q.h});
    }
    EM_ASM({ Module[UTF8ToString($0)] = ({ open: !!$1, hover: $2, gear: !!$3, rects: Array.from(HEAP32.subarray($4 >> 2, ($4 >> 2) + $5)),
                                           names: UTF8ToString($6).split('\n').slice(0, -1), close: !!$7,
                                           values: UTF8ToString($8).split('\n').slice(0, -1), game: UTF8ToString($9) }); },
           name, m.isOpen(), m.hover(), gear, r.data(), (int)r.size(), names.c_str(), m.closeHover(), values.c_str(), game.c_str());
    // its title too (the checks: "saves replaced")
    EM_ASM({ if (Module[UTF8ToString($0)]) Module[UTF8ToString($0)].title = UTF8ToString($1); }, name, m.title().c_str());
    // the row whose tip is up (-1 none), its text, and whether the press held now showed it (a long press: its lift
    // presses nothing, so the page's own presses of a row pass it over too, web/index.html launcherPaneRow)
    const int tip = m.tipRow();
    const std::string tipText = tip >= 0 ? m.rows()[(size_t)tip].tip : std::string();
    EM_ASM({ var p = Module[UTF8ToString($0)]; if (p) { p.tip = $1; p.tipText = UTF8ToString($2); p.longPress = !!$3; } }, name, tip,
           tipText.c_str(), m.longPressed());
}

const Game* pickedOnPage(const std::vector<const Game*>& games) {
    char* k = heldPickTaken();
    if (!k) return nullptr;
    const Game* g = nullptr;
    for (const Game* b : games)
        if (b->key == k) g = b;
    std::free(k);
    return g;
}
#endif

int pickerLabelX(const formats::FntFile& f, const std::string& t, const PickerRect& art) {
    PickerRect ink = textInk(f, t);
    return art.x + (art.w - ink.w) / 2 - ink.x;
}

bool PointerPlace::moved(const Video& video, int& gx, int& gy) {
    int ww = 0, wh = 0, pw = 0, ph = 0;
    SDL_GetWindowSize(video.window(), &ww, &wh);
    SDL_GetWindowSizeInPixels(video.window(), &pw, &ph);
    SDL_FRect r = video.pictureOnOutput();
    char k[160];
    std::snprintf(k, sizeof k, "%d %dx%d %dx%d %g %g %g %g", (int)video.scaling(), ww, wh, pw, ph, r.x, r.y, r.w, r.h);
    bool changed = !placed_.empty() && placed_ != k;
    placed_ = k;
    if (!changed || !have_ || touch_) return false;
#ifndef __EMSCRIPTEN__
    // the system's pointer where it is now: the window may have moved under it
    if (SDL_GetMouseFocus() == video.window()) SDL_GetMouseState(&x_, &y_);
#endif
    // over the bars too, past 0 or the size, as a move there gives it
    video.toGame(x_, y_, gx, gy);
    return true;
}

SettingsLayout settingsLayout(const formats::FntFile& f, size_t rows, int pictureW, int pictureH) {
    return modalLayout(f, "settings", rows, pictureW, pictureH);
}

SettingsLayout modalLayout(const formats::FntFile& f, const std::string& title, size_t rows, int pictureW, int pictureH) {
    return modalLayoutPx(f, title, (int)rows * kSettingsRowH, pictureW, pictureH);
}

SettingsLayout modalLayoutPx(const formats::FntFile& f, const std::string& title, int rowsH, int pictureW, int pictureH) {
    SettingsLayout l;
    const int paneW = 640, paneH = 56 + rowsH + 8;
    l.pane = {(pictureW - paneW) / 2, (pictureH - paneH) / 2, paneW, paneH};
    l.titleX = l.pane.x + 16, l.titleY = l.pane.y + 14;
    // the close button, top right, 18 px: its x as far down from the pane's top as the title's letters are
    // (the first row of their ink), 2 px right of where it first was (pane.x + pane.w - 32): its ink ends 5 px
    // past the values', 15 px in from the pane's right
    int inkTop = l.titleY + textInk(f, title).y;
    l.close = {l.pane.x + l.pane.w - 30, inkTop - kCloseIn, 18, 18};
    return l;
}

// each row's line: the next one's, or the one before's for a row beside it
static std::vector<int> linesOf(const std::vector<ModalRow>& rows) {
    std::vector<int> out;
    int at = -1;
    for (auto& r : rows) out.push_back(r.beside && at >= 0 ? at : ++at);
    return out;
}

std::vector<ModalRow> messageRows(const formats::FntFile& font, const std::string& text, std::function<void()> close,
                                  const std::string& closeLabel) {
    std::vector<ModalRow> rows;
    for (auto& l : MsgBoxPane::lines(font, text, 640 - 24 - 16)) rows.push_back({l, nullptr, nullptr});
    rows.push_back({closeLabel, nullptr, std::move(close), 0, kLauncherYellow});
    return rows;
}

Modal::Modal(const formats::FntFile& font, std::string title, std::vector<ModalRow> rows, int pictureW, int pictureH)
    : font_(font), title_(std::move(title)), rows_(std::move(rows)), line_(linesOf(rows_)),
      lay_(modalLayout(font_, title_, line_.empty() ? 0 : (size_t)line_.back() + 1, pictureW, pictureH)), pictureW_(pictureW),
      pictureH_(pictureH) {}

void Modal::setList(size_t first, int viewH, size_t end) {
    if (first >= rows_.size()) return;
    listFirst_ = first;
    listEnd_ = std::max(first + 1, std::min(end, rows_.size()));
    listViewH_ = std::max(0, viewH);
    // the lines under the list's region
    const int after = listEnd_ < rows_.size() ? line_.back() + 1 - line_[listEnd_] : 0;
    lay_ = modalLayoutPx(font_, title_, (line_[first] + after) * kSettingsRowH + listViewH_, pictureW_, pictureH_);
    setScroll(scroll_);
}

PickerRect Modal::listRect() const {
    if (!hasList()) return {};
    return PickerRect{lay_.pane.x + 1, lay_.pane.y + 48 + line_[listFirst_] * kSettingsRowH, lay_.pane.w - 2, listViewH_};
}

int Modal::maxScroll() const {
    if (!hasList()) return 0;
    // the list's lines whole, the gap under its last one too
    return std::max(0, (line_[std::min(listEnd_, rows_.size()) - 1] + 1 - line_[listFirst_]) * kSettingsRowH - listViewH_);
}

void Modal::setScroll(int px) { scroll_ = std::clamp(px, 0, maxScroll()); }

bool Modal::visible(size_t i) const {
    if (!inList(i)) return true;
    const PickerRect r = rowAt(i), l = listRect();
    return r.y + r.h > l.y && r.y < l.y + l.h;
}

void Modal::rehover(int x, int y) {
    int row = -1;
    if (!lay_.close.has((float)x, (float)y) && !dragging_ && !barDrag_)
        for (size_t i = 0; i < rows_.size(); i++)
            if (rows_[i].act && rowAt(i).has((float)x, (float)y) && (!inList(i) || listRect().has((float)x, (float)y))) row = (int)i;
    hover_ = row;
    noteHover();
}

void Modal::wheel(float dy, int x, int y) {
    if (!open_ || !hasList()) return;
    // whole pixels; what is left goes with the next turn (a trackpad's small ones add up)
    wheelRest_ -= dy * kWheelPx;
    const int px = (int)wheelRest_;
    wheelRest_ -= (float)px;
    if (!px) return;
    setScroll(scroll_ + px);
    mx_ = x, my_ = y;
    // the mouse's, as a move is (navgrid.h)
    owner_.mouseButton(x, y);
    keyCol_ = -1;
    rehover(x, y);
}

void Modal::showHover() {
    if (hover_ < 0 || !inList((size_t)hover_)) return;
    const PickerRect r = rowAt((size_t)hover_), l = listRect();
    // its line whole in view, the 4 px under it too, and a line above it that only tells something (a slot's line
    // with its picture) when the list goes up
    int top = r.y;
    for (size_t i = listFirst_; i < std::min(listEnd_, rows_.size()); i++)
        if (line_[i] == line_[(size_t)hover_] - 1 && !rows_[i].act) top = std::min(top, rowAt(i).y);
    if (top < l.y) setScroll(scroll_ - (l.y - top));
    else if (r.y + r.h + 4 > l.y + l.h) setScroll(scroll_ + (r.y + r.h + 4 - (l.y + l.h)));
}

PickerRect Modal::picAt(size_t i) const {
    if (!rows_[i].pic) return {};
    const PickerRect r = rowAt(i);
    // the label's ink, drawn at the row's text line (draw)
    const int top = r.y + (r.h - font_.h) / 2 + textInk(font_, rows_[i].label).y;
    // the last pixel row of the next line's rows, or of this one when it is the last
    int bottom = r.y + r.h - 1;
    for (size_t k = i + 1; k < rows_.size() && line_[k] <= line_[i] + 1; k++)
        if (line_[k] == line_[i] + 1) bottom = std::max(bottom, rowAt(k).y + rowAt(k).h - 1);
    const int h = rows_[i].pic->h, gap = (bottom - top + 1 - h) / 2;
    return PickerRect{lay_.pane.x + 12, top + gap, rows_[i].pic->w, h};
}

PickerRect Modal::rowAt(size_t i) const {
    // a row under the list's region: its line counted from the region's bottom
    const int y = hasList() && i >= listEnd_ ? lay_.pane.y + 48 + line_[listFirst_] * kSettingsRowH + listViewH_ + (line_[i] - line_[listEnd_]) * kSettingsRowH
                                             : lay_.pane.y + 48 + line_[i] * kSettingsRowH - (inList(i) ? scroll_ : 0);
    PickerRect r{lay_.pane.x + 12, y + rows_[i].nudge, lay_.pane.w - 24, kSettingsRowH - 4};
    // the rows of its line, and which of them it is
    size_t first = i, last = i;
    while (first > 0 && line_[first - 1] == line_[i]) first--;
    while (last + 1 < rows_.size() && line_[last + 1] == line_[i]) last++;
    const int n = (int)(last - first + 1), k = (int)(i - first), indent = rows_[first].indent;
    if (n == 1 && indent == 0) return r;
    // a 4 px gap between the parts, as between the lines
    const int w = r.w - indent, x0 = r.x + indent + k * (w + 4) / n, x1 = r.x + indent + (k + 1) * (w + 4) / n - 4;
    return PickerRect{x0, r.y, x1 - x0, r.h};
}

void Modal::open() {
    open_ = true;
    // the mouse's at first: where the pointer is decides
    owner_ = HoverOwner();
    keyCol_ = -1;
    pressed_ = listPress_ = dragging_ = barDrag_ = false;
    tipHeld_ = pressRow_ = -1, longPressed_ = false;
    unhover();
}

void Modal::close() {
    if (!open_) return;
    open_ = pressed_ = listPress_ = dragging_ = barDrag_ = false;
    tipHeld_ = pressRow_ = -1, longPressed_ = false;
    unhover();
    if (onClose) onClose();
}

Modal::Outcome Modal::pointer(int kind, int x, int y) {
    if (!open_) {
        unhover();
        return None;
    }
    mx_ = x, my_ = y;
    // a move that does not move the pointer leaves the keys' hover as it is (navgrid.h); a real one, a press or a
    // lift is the mouse's
    if (kind == 0 && !owner_.mouseMove(x, y)) return Took;
    if (kind != 0) owner_.mouseButton(x, y);
    keyCol_ = -1;
    // the bar's thumb held: the list follows it, no hover, no sound, its lift presses nothing
    if (kind == 1 && barStrip().has((float)x, (float)y)) {
        const PickerRect t = barThumb(), l = listRect();
        const int travel = l.h - t.h;
        // on the track: the thumb's middle under the pointer first
        if (travel > 0 && (y < t.y || y >= t.y + t.h)) setScroll((int)std::lround((double)(y - t.h / 2 - l.y) * maxScroll() / travel));
        barDrag_ = true;
        pressed_ = listPress_ = dragging_ = false;
        pressY_ = y, pressScroll_ = scroll_;
        hover_ = -1, closeHover_ = false;
        return Took;
    }
    if (barDrag_) {
        const int travel = listRect().h - barThumb().h;
        if (travel > 0) setScroll(pressScroll_ + (int)std::lround((double)(y - pressY_) * maxScroll() / travel));
        if (kind == 2) {
            barDrag_ = false;
            rehover(x, y);
        }
        return Took;
    }
    // a press in the list that moved far enough drags it: no hover, no sound, its lift presses nothing
    if (kind == 1) {
        listPress_ = hasList() && listRect().has((float)x, (float)y);
        dragging_ = false;
        pressY_ = y, pressScroll_ = scroll_;
    }
    if (listPress_ && pressed_ && kind != 1 && !dragging_ && std::abs(y - pressY_) > kDragPx && maxScroll() > 0) {
        dragging_ = true;
        hover_ = -1;
    }
    if (dragging_) {
        setScroll(pressScroll_ - (y - pressY_));
        if (kind == 2) {
            pressed_ = listPress_ = dragging_ = false;
            rehover(x, y);
        }
        return Took;
    }
    bool onClose = !noX && lay_.close.has((float)x, (float)y);
    if (onClose && !closeHover_ && onHover) onHover();
    closeHover_ = onClose;
    int row = -1;
    if (!onClose)
        for (size_t i = 0; i < rows_.size(); i++)
            if (rows_[i].act && rowAt(i).has((float)x, (float)y) && (!inList(i) || listRect().has((float)x, (float)y))) row = (int)i;
    if (row >= 0 && row != hover_ && onHover) onHover();
    hover_ = row;
    noteHover();
    if (kind == 1) {
        pressed_ = true;
        // a press on a row whose tip is not up yet shows it when held (tick); a new press takes a held tip away
        pressAt_ = now_, pressRow_ = row;
        tipAtPress_ = row >= 0 && tipRow() == row;
        longPressed_ = false;
        tipHeld_ = -1;
    }
    if (kind != 2) return Took;
    listPress_ = false;
    // a lift whose press the pane never saw (the press opened it) does nothing
    if (!pressed_) return Took;
    pressed_ = false;
    pressRow_ = -1;
    // the press showed its row's tip (a touch's long press): its lift presses nothing, the tip stays up
    if (longPressed_) {
        longPressed_ = false;
        return Took;
    }
    // the click sound before what the button does (rikn's ONCLICKED, after the ONFOCUSON a tap's hover gave)
    if (onClose) {
        if (onClick) onClick();
        close();
        return Closed;
    }
    if (row >= 0) {
        if (onClick) onClick();
        rows_[(size_t)row].act();
        return Acted;
    }
    if (!lay_.pane.has((float)x, (float)y)) {
        close();
        return Closed;
    }
    return Took;
}

bool Modal::pressRow(const std::string& label) {
    for (size_t i = 0; i < rows_.size(); i++)
        if (rows_[i].label == label && rows_[i].act) {
            hover_ = (int)i;
            return key(SDLK_RETURN) == Acted;
        }
    return false;
}

Modal::Outcome Modal::key(SDL_Keycode k) {
    if (!open_) return None;
    if (k == SDLK_ESCAPE || k == SDLK_AC_BACK) {
        close();
        return Closed;
    }
    if (k == SDLK_UP || k == SDLK_DOWN || k == SDLK_LEFT || k == SDLK_RIGHT) {
        // a line of buttons at a time, the column kept; left and right on the line (navgrid.h navLines)
        const NavDir d = k == SDLK_UP ? NavDir::Up : k == SDLK_DOWN ? NavDir::Down : k == SDLK_LEFT ? NavDir::Left : NavDir::Right;
        std::vector<bool> button;
        for (auto& r : rows_) button.push_back(r.act != nullptr);
        owner_.key();
        const int at = navLines(line_, button, hover_, d, keyCol_);
        if (at >= 0) {
            if (at != hover_ && onHover) onHover();
            hover_ = at, closeHover_ = false;
            noteHover();
            showHover();
        }
        return Took;
    }
    if ((k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_SPACE) && hover_ >= 0 && rows_[(size_t)hover_].act) {
        if (onClick) onClick();
        rows_[(size_t)hover_].act();
        return Acted;
    }
    return Took;
}

void Modal::draw(gfx::Surface& screen) const {
    if (!open_) return;
    const PickerRect& pane = lay_.pane;
    const PickerRect& closeAt = lay_.close;
    darken(screen);
    // 0x172030 and 0xe6e6e6 at 1.05 the brightness, 12% of the way to their grey
    fillRect(screen, pane, to565(0x19, 0x21, 0x30));
    frameRect(screen, pane, to565(0xf2, 0xf2, 0xf2));
    // the close button, top right: an x of two 2 px lines, light red, white under the pointer
    uint16_t xc = closeHover_ ? 0xffff : to565(0xff, 0x80, 0x80);
    for (int i = 0; i < (noX ? 0 : kCloseInk); i++)
        for (int k = 0; k < 2; k++) {
            fillRect(screen, {closeAt.x + kCloseIn + i + k, closeAt.y + kCloseIn + i, 1, 1}, xc);
            fillRect(screen, {closeAt.x + kCloseIn + kCloseInk - 1 - i + k, closeAt.y + kCloseIn + i, 1, 1}, xc);
        }
    drawShadowed(screen, font_, lay_.titleX, lay_.titleY, title_, 0xffff);
    // the list drawn on a copy, of which only its region goes onto the picture (its rows, pictures, text and frames
    // cut at its edges)
    const PickerRect list = listRect();
    gfx::Surface listed;
    if (hasList()) listed = screen;
    for (size_t i = 0; i < rows_.size(); i++) {
        // a list row out of view (its picture too, which reaches into the line under it) is not drawn
        if (inList(i)) {
            const PickerRect r = rowAt(i);
            const PickerRect p = picAt(i);
            const int bottom = std::max(r.y + r.h, p.y + p.h);
            if (bottom <= list.y || r.y >= list.y + list.h) continue;
        }
        drawRow(inList(i) ? listed : screen, i);
    }
    if (!hasList()) {
        drawTip(screen);
        return;
    }
    for (int y = std::max(list.y, 0); y < std::min(list.y + list.h, screen.h); y++)
        for (int x = std::max(list.x, 0); x < std::min(list.x + list.w, screen.w); x++) screen.px[(size_t)y * screen.w + x] = listed.px[(size_t)y * screen.w + x];
    // a slim bar at the region's right when there is more than it shows (the page's list scrolls with the browser's
    // own): grey, its thumb as much of its height as is in view
    if (const PickerRect t = barThumb(); t.h > 0) fillRect(screen, t, to565(0x80, 0x80, 0x80));
    drawTip(screen);
}

void Modal::tick(uint64_t nowMs) {
    now_ = nowMs;
    // a press held kTipMs on a row with a tip that was not up when it began: the tip, and its lift presses nothing
    if (open_ && pressed_ && !longPressed_ && !dragging_ && pressRow_ >= 0 && hover_ == pressRow_ && !tipAtPress_ &&
        !rows_[(size_t)pressRow_].tip.empty() && nowMs - pressAt_ >= kTipMs) {
        longPressed_ = true;
        tipHeld_ = pressRow_;
    }
}

int Modal::tipRow() const {
    if (!open_) return -1;
    if (tipHeld_ >= 0 && (size_t)tipHeld_ < rows_.size()) return tipHeld_;
    if (hover_ >= 0 && !rows_[(size_t)hover_].tip.empty() && now_ >= hoverSince_ + kTipMs && hoverFor_ == hover_) return hover_;
    return -1;
}

// the text no wider than this, in the launcher's font
static constexpr int kTipTextW = 400, kTipPad = 8;

std::vector<std::string> Modal::tipLines(size_t i) const {
    if (i >= rows_.size() || rows_[i].tip.empty()) return {};
    return MsgBoxPane::lines(font_, rows_[i].tip, kTipTextW);
}

PickerRect Modal::tipAt(size_t i) const {
    const auto lines = tipLines(i);
    if (lines.empty()) return {};
    int w = 0;
    for (auto& l : lines) {
        const PickerRect ink = textInk(font_, l);
        w = std::max(w, ink.x + ink.w);
    }
    const int lineH = font_.h + 2;
    w += 2 * kTipPad;
    const int h = (int)lines.size() * lineH + kTipPad;
    const PickerRect r = rowAt(i);
    // under the row from its label on, inside the picture; above it when there is no room under it
    int x = std::clamp(r.x + 8, 4, std::max(4, pictureW_ - 4 - w));
    int y = r.y + r.h + 2;
    if (y + h > pictureH_ - 4) y = std::max(4, r.y - 2 - h);
    return PickerRect{x, y, w, h};
}

void Modal::drawTip(gfx::Surface& screen) const {
    const int i = tipRow();
    if (i < 0) return;
    const PickerRect t = tipAt((size_t)i);
    if (t.w <= 0) return;
    // the pane's own colours, a shade lighter, framed as the pane is
    fillRect(screen, t, to565(0x24, 0x30, 0x46));
    frameRect(screen, t, to565(0xf2, 0xf2, 0xf2));
    const int lineH = font_.h + 2;
    int y = t.y + kTipPad / 2 + 1;
    for (auto& l : tipLines((size_t)i)) {
        drawShadowed(screen, font_, t.x + kTipPad, y, l, to565(0xe6, 0xe6, 0xe6));
        y += lineH;
    }
}

PickerRect Modal::barStrip() const {
    if (maxScroll() <= 0) return {};
    // from the rows' right edge to the pane's frame
    const PickerRect l = listRect();
    return PickerRect{l.x + l.w - kBarHitW, l.y, kBarHitW, l.h};
}

PickerRect Modal::barThumb() const {
    const int max = maxScroll();
    if (max <= 0) return {};
    const PickerRect l = listRect();
    const int total = l.h + max, th = std::max(12, l.h * l.h / total), ty = l.y + (l.h - th) * scroll_ / max;
    return PickerRect{l.x + l.w - 5, ty, 3, th};
}

void Modal::drawRow(gfx::Surface& screen, size_t i) const {
    {
        PickerRect r = rowAt(i);
        if (rows_[i].pic && !rows_[i].pic->px.empty()) {
            const PickerRect p = picAt(i);
            gfx::blit(screen, *rows_[i].pic, p.x, p.y, 255);
        }
        if ((int)i == hover_) fillRect(screen, r, to565(0x30, 0x48, 0x70));
        // a slot's load / download / delete: a white frame at half
        if (rows_[i].framed) frameHalf(screen, r, 0xffff);
        int ty = r.y + (r.h - font_.h) / 2;
        drawShadowed(screen, font_, r.x + 8, ty, rows_[i].label, rows_[i].labelColor ? rows_[i].labelColor : 0xffff);
        std::string v = rows_[i].value ? rows_[i].value() : std::string();
        // the ink's right end, not the advance's, on the margin; or its middle on the row's
        PickerRect ink = textInk(font_, v);
        // a button's value yellow, a row that only tells something grey (190, 190, 190)
        uint16_t vc = rows_[i].color ? rows_[i].color : rows_[i].act ? kLauncherYellow : to565(190, 190, 190);
        const int vx = rows_[i].centered ? r.x + (r.w - ink.w) / 2 - ink.x : r.x + r.w - 8 - (ink.x + ink.w);
        drawShadowed(screen, font_, vx, ty, v, vc);
    }
}

#ifdef __EMSCRIPTEN__
void webAudio(audio::Mixer& mixer);  // app_main.cpp
#endif

const Game* pickGame(Video& video, audio::Mixer& mixer, const std::vector<const Game*>& games, const PickerOptions& opt) {
    constexpr int kW = 800, kH = 600;
    auto& entries = launcherEntries();
    LauncherFiles files{opt.dataRoot, {}};
    if (!files.load()) {
        std::fprintf(stderr, "launcher files not found in %s/launcher\n", opt.dataRoot.c_str());
        return nullptr;
    }
    std::vector<bool> enabled;
    std::vector<const Game*> gameOf;
    std::vector<formats::Bitmap> normal, big;
    auto art = [&](const std::string& name) {
#ifdef __EMSCRIPTEN__
        int wh[2] = {0, 0};
        if (int n = keptArtSize(name.c_str(), wh)) {
            formats::Bitmap b;
            b.w = wh[0], b.h = wh[1];
            b.px.resize((size_t)n);
            keptArtCopy(name.c_str(), b.px.data());
            return b;
        }
        formats::Bitmap b = decodeWebp(files.read(name));
        if (!b.px.empty()) keepArt(name.c_str(), b.px.data(), b.w, b.h);
        return b;
#else
        return decodeWebp(files.read(name));
#endif
    };
    for (auto& e : entries) {
        const Game* g = nullptr;
        for (const Game* b : games)
            if (b->key == e.game) g = b;
        enabled.push_back(g != nullptr);
        gameOf.push_back(g);
        formats::Bitmap full = art(std::string(e.art) + ".webp");
        if (full.px.empty()) {
            std::fprintf(stderr, "launcher: %s.webp is missing or broken\n", e.art);
            return nullptr;
        }
        // the same shape as the drawn size: cut, not stretched
        normal.push_back(scaled(cutTo(full, kArtW, kArtH), kArtW, kArtH));
        if (!g) greyed(normal.back());
        big.push_back(std::move(full));
    }
    formats::Bitmap bg = art("bg.webp");
    auto font = formats::loadFnt(files.read("font.fnt"));
    if (!font) {
        std::fprintf(stderr, "launcher: font.fnt is missing or broken\n");
        return nullptr;
    }
    gfx::Surface screen;
    screen.resize(kW, kH);
    // the hand the game draws itself (clscursor.class): event std the white one, active the orange
    struct Hand {
        formats::Bitmap bmp;
        int x = 0, y = 0;
    } hand[2];
    if (auto ann = formats::loadAnn(files.read("cursor.ann"))) {
        auto frames = formats::decodeAnnImages(*ann);
        for (auto& e : ann->events) {
            int which = e.name == "std" || e.name == "STD" ? 0 : e.name == "active" || e.name == "ACTIVE" ? 1 : -1;
            if (which < 0 || e.imageIndex.empty() || e.frames.empty()) continue;
            size_t im = (size_t)e.imageIndex[0];
            hand[which] = {frames[im], ann->images[im].x + e.frames[0].dx, ann->images[im].y + e.frames[0].dy};
        }
    }
    auto drawHand = [&](bool active, int x, int y) {
        Hand& h = hand[active ? 1 : 0];
        if (!h.bmp.px.empty()) gfx::blit(screen, h.bmp, x + h.x, y + h.y, 255);
    };
    if (!mixer.active()) mixer.open();
    std::shared_ptr<const audio::Pcm> hoverSound = audio::decodeSound(files.read("hover.ogg"));
    // a button's press (Modal::onClick, the gear's), at the hover's volume and pan
    std::shared_ptr<const audio::Pcm> clickSound = audio::decodeSound(files.read("click.ogg"));
    // asked for while the page's sound still waits for the gesture that wakes it: a first tap's hover and click
    // come before its touchend has resumed the context (web/index.html unlockAudio). played once it runs, the hover
    // first, if that is within 600 ms; a hover long before any tap (a mouse over the page) is not played late at
    // the click
    uint64_t hoverWaiting = 0, clickWaiting = 0;
    int hovers = 0, clicks = 0;
    auto hoverPlay = [&] {
#ifdef __EMSCRIPTEN__
        if (!soundCanPlay()) {
            hoverWaiting = SDL_GetTicks() + 1;
            return;
        }
        // what the page's checks count (tests/web/launcher_e2e.js tapSound)
        EM_ASM({ Module.launcherSounds = (Module.launcherSounds || 0) + 1; });
#endif
        hoverWaiting = 0;
        hovers++;
        if (mixer.active() && hoverSound) mixer.play(hoverSound, 0, 0, false);
    };
    auto clickPlay = [&] {
#ifdef __EMSCRIPTEN__
        if (!soundCanPlay()) {
            clickWaiting = SDL_GetTicks() + 1;
            return;
        }
        EM_ASM({ Module.launcherClicks = (Module.launcherClicks || 0) + 1; });
#endif
        clickWaiting = 0;
        clicks++;
        if (mixer.active() && clickSound) mixer.play(clickSound, 0, 0, false);
    };

    // the settings: rikn's own options button (common/ppmg_opcje.ann, a gear, still and turned) at the
    // bottom right opens them over the arts, a row is a switch, a click outside closes them
    formats::Bitmap gear[2];
    if (auto ann = formats::loadAnn(files.read("gear.ann"))) {
        auto frames = formats::decodeAnnImages(*ann);
        for (size_t i = 0; i < 2 && i < frames.size(); i++) gear[i] = frames[i];
        if (gear[1].px.empty()) gear[1] = gear[0];
    }
    const PickerRect gearAt{kW - 18 - std::max(gear[0].w, 1), kH - 16 - std::max(gear[0].h, 1), std::max(gear[0].w, 1), std::max(gear[0].h, 1)};
    // the turned frame is bigger: both centred on the still one's middle
    auto drawGear = [&](int i) {
        const formats::Bitmap& g = gear[i];
        gfx::blit(screen, g, gearAt.x + (gearAt.w - g.w) / 2, gearAt.y + (gearAt.h - g.h) / 2, 255);
    };
    std::vector<ModalRow> rows;
    auto onOff = [](bool b) { return std::string(b ? "on" : "off"); };
    Settings& set = settings();
    // a switch of the settings is written down at once
    auto flip = [](std::function<void()> f) {
        return [f] {
            f();
            saveSettings();
        };
    };
#ifdef __EMSCRIPTEN__
    rows.push_back({"mix music", [&] { return onOff(set.mix); }, flip([&] { set.mix = !set.mix; })});
    rows.back().tip = "on: plays along with other apps' music, silent with the ringer off\noff: plays even with the ringer off, "
                      "stops other apps' music";
#endif
    // nearest, bilinear, mitchell, b-spline, catmull-rom and round again
    rows.push_back({"aliasing", [&] { return std::string(filterName((Filter)set.aliasing)); }, flip([&] {
        set.aliasing = (set.aliasing + 1) % 5;
        set.aliasingSet = true;
        video.setFilter((Filter)set.aliasing);
    })});
    rows.back().tip = "smoothing when the picture is scaled\nnearest: sharp pixels\nbilinear / mitchell / b-spline / "
                      "catmull-rom: smoother";
    // integer, fit, stretch and round again; auto shows what it is here
    rows.push_back({"scaling", [&] {
        static const char* names[] = {"integer", "fit", "stretch"};
        return std::string(names[(int)scalingFor(set.scaling)]);
    }, flip([&] {
        set.scaling = ((int)scalingFor(set.scaling) + 1) % 3;
        video.setScaling(scalingFor(set.scaling));
    })});
    rows.back().tip = "integer: whole multiples, sharpest\nfit: as big as fits, keeps the shape\nstretch: fills the "
                      "whole window";
    // fullscreen, on a desktop only (a touch screen has its own way, the pinch, and no row for it). it shows the
    // window as it is: F11, alt or cmd + enter, the window's button and on the web Esc say the same. kept in the
    // settings' fullscreen as before (the video's watch, or the page's fullscreenchange), never the size
    if (!touchScreen()) {
        rows.push_back({"fullscreen", [&] { return onOff(video.fullscreenNow()); }, flip([&] {
#ifdef __EMSCRIPTEN__
            // the page switched it inside the click itself (web/index.html), where every browser allows it; else
            // asked now, still within the click's activation. a refusal leaves it off, the row with it
            EM_ASM({ if (Module.launcherFullscreenFlip) Module.launcherFullscreenFlip(); });
#else
            video.setFullscreen(!video.fullscreen());
#endif
        })});
        rows.back().tip = "launcher and games fill the screen\nf11 or alt+enter (cmd+enter on mac)";
    }
#ifdef __EMSCRIPTEN__
    rows.push_back({"haptics", [&] { return onOff(set.haptics); }, flip([&] { set.haptics = !set.haptics; })});
    rows.back().tip = "vibrates when you touch the on-screen controls";
    // the page's top left corner naming the file on its way (index.html #dl), on by default; every browser,
    // the desktop app shows no such corner
    rows.push_back({"show downloading files", [&] { return onOff(set.showDownloads); }, flip([&] { set.showDownloads = !set.showDownloads; })});
    rows.back().tip = "shows each game file in the top left while it downloads";
    // auto (as the page finds the browser), force or off, in turn; the page takes it at the next visit
    rows.push_back({"threads", [&] { return std::string(set.threads < 0 ? "auto" : set.threads ? "force" : "off"); },
                    flip([&] { set.threads = set.threads < 0 ? 1 : set.threads ? 0 : -1; })});
    rows.back().tip = "runs background work on separate threads\nauto: when the browser allows it\nforce: always\noff: never\n"
                      "changing it reloads the page";
#endif
    rows.push_back({"background pause", [&] { return onOff(set.pauseUnfocused); }, flip([&] { set.pauseUnfocused = !set.pauseUnfocused; })});
    rows.back().tip = "pauses the game when its window isn't in front";
    // enhanced mode (on by default): off runs the next game in strict mode, the original engine's own
    // behaviour (settings.h enhanced, applied as the game starts)
    rows.push_back({"enhanced mode", [&] { return onOff(set.enhanced); }, flip([&] { set.enhanced = !set.enhanced; })});
    rows.back().tip = kEnhancedTip;
    // longest label first
    std::stable_sort(rows.begin(), rows.end(), [](const ModalRow& a, const ModalRow& b) { return a.label.size() > b.label.size(); });
    // at the very bottom, after the sort: every game's saves, the settings and the play records as one zip, out and
    // back in (datamenu.h)
    setDialogWindow(video.window());
    // every game of the build, also one whose data is not here: its saves are still the player's
    DataMenu dataMenu(builtGames());
    dataMenu.onSettingsLoaded = [&] {
        video.setFilter((Filter)set.aliasing);
        video.setScaling(scalingFor(set.scaling));
    };
    for (auto& r : dataMenu.rows()) rows.push_back(std::move(r));
    // the tas tools' "play tas recording..." here too, as the game's menu and the game box have it: the
    // open dialog at once, the movie's header picks the game as a drop does (fileDropped: the play anyway box with it)
    std::shared_ptr<FileAsk> tasAnyAsk;
    // (shift held as the row was pressed: the movie plays in enhanced mode)
    bool tasAnyEnhanced = false;
    if (opt.onTas && !builtGames().empty()) {
        rows.push_back({"play tas recording...", [] { return std::string("open"); }, [&] {
            tasAnyEnhanced = tas::shiftHeld();
#ifndef __EMSCRIPTEN__
            // the folder of the tas-<game> folders, or the one the last movie came from
            tasAnyAsk = askOpenTas(!tasAnyLast().empty() ? tasAnyLast()
                                                         : hostPathText(hostFsPath(stateslots::tasDir(*builtGames().front(), "")).parent_path()));
#else
            // the page's picker (web/index.html: a press it saw itself opens it, the id "tas-any"); a key's press
            // asks it here (the engine's own press of a click, a frame after the page opened it, is passed over)
            EM_ASM({ if (Module.tasPick && !(performance.now() - (Module.tasAnyAt || 0) < 1500)) Module.tasPick(null, 'any', !!$0); }, tasAnyEnhanced ? 1 : 0);
#endif
        }});
        rows.back().tip = "play a tas movie of any game: its header picks the game (shift: in enhanced mode)";
    }
    // the very last: a game's own disc image (discid.h), as a drop on the window does
    std::shared_ptr<FileAsk> isoAsk;
    // (on the web the page opens its file picker inside the press: web/index.html launcherDiscPress)
    if (opt.disc) {
        rows.push_back({"load custom iso", [] { return std::string("choose"); }, [&] { isoAsk = askOpenIso(); }});
        rows.back().tip = "play from your own iso of the original cd";
    }
#ifndef __EMSCRIPTEN__
    // and under it on the desktop "exit game": its label in the launcher's yellow, no value; it quits
    // the way the window's close does (sdl's quit, the launcher ends with no game, the play time saved on the way
    // out). a page has no exit: the web build has no such row
    rows.push_back({"exit game", nullptr, [] {
        SDL_Event q{};
        q.type = SDL_EVENT_QUIT;
        q.common.timestamp = SDL_GetTicksNS();
        SDL_PushEvent(&q);
    }, 0, kLauncherYellow});
    rows.back().tip = "quits";
#endif
#ifdef __EMSCRIPTEN__
    // the web: the disc that ran last, kept in the page's own storage (web/disc.js keep)
    // each disc kept (its game's files) or run this session, most recent first, a row each: four at
    // most, the pane's height
    if (opt.disc) {
        std::istringstream kept(takeJs(keptListJs()));
        int shown = 0;
        for (std::string line; std::getline(kept, line) && shown < 4;) {
            const size_t t1 = line.find('\t');
            if (t1 == std::string::npos) continue;
            const std::string key = line.substr(0, t1), label = line.substr(t1 + 1, line.find('\t', t1 + 1) - t1 - 1);
            rows.push_back({cp1250OfUtf8(label), [key] { return takeJs(keptNoteJs(key.c_str())); },
                            [key] { EM_ASM({ if (Module.disc) Module.disc.openKept(UTF8ToString($0)); }, key.c_str()); }});
            rows.back().tip = "play this disc image again\nkept in the browser";
            shown++;
        }
        // copies a visit before this one left unfinished: gone, and said so
        if (int n = EM_ASM_INT({ return Module.disc && Module.disc.cleaned ? Module.disc.cleaned() : 0; }))
            rows.push_back({"unfinished iso copy", [n] { return "removed " + std::to_string(n); }, nullptr});
    }
#endif
    Modal settingsPane(*font, "settings", std::move(rows), kW, kH);
    settingsPane.onHover = hoverPlay;
    settingsPane.onClick = clickPlay;
    // web: threads need the other build, so a change of them reloads the page once the settings close
    int threadsOpened = set.threads;
    settingsPane.onClose = [&] {
        dataMenu.closed();
#ifdef __EMSCRIPTEN__
        if (set.threads != threadsOpened) EM_ASM({ if (Module.reloadForSettings) Module.reloadForSettings(); });
#endif
    };
    auto openSettings = [&] {
        settingsPane.open();
        dataMenu.opened();
        dataMenu.tick(SDL_GetTicks());
        threadsOpened = set.threads;
    };
    if (opt.settingsOpen) openSettings();
    // a button's picked file (a game's "load save", "load all data"): the drop's own pane, set below
    std::function<void(const std::string& buf, dropzip::Where::Mode mode, const std::string& game)> pickedZip;
    dataMenu.onPicked = [&](const std::string& buf) {
        if (pickedZip) pickedZip(buf, dropzip::Where::DataLoad, std::string());
    };
    // a game's own menu (tilemenu.h): the same pane, made when it opens, over the arts as the settings are
    std::unique_ptr<TileMenu> tileMenu;
    std::unique_ptr<Modal> tilePane;
    // the tas tools': the game a tas starts in (returned as a pick), the open dialog of "play tas recording..."
    const Game* tasGame = nullptr;
    std::shared_ptr<FileAsk> tasDialog;
    bool tasDialogEnhanced = false;  // its row pressed with shift held
    std::function<void(const std::string&, const std::string&, const std::string&, bool)> tasStart = [&](const std::string& mode, const std::string& path,
                                                                                                         const std::string& key, bool enhanced) {
        const Game* g = findGame(key);
        if (!g || !opt.onTas) return;
        opt.onTas(mode, path, key, enhanced);
        tasGame = g;
    };
    auto openMenu = [&](int art) {
        if (art < 0 || art >= (int)gameOf.size() || !gameOf[(size_t)art] || settingsPane.isOpen()) return;
        // the last one goes first: its going closes the page's half, which the new one opens
        tilePane.reset();
        tileMenu.reset();
        tileMenu = std::make_unique<TileMenu>(*gameOf[(size_t)art]);
        tileMenu->onPicked = [&, key = gameOf[(size_t)art]->key](const std::string& buf) {
            if (pickedZip) pickedZip(buf, dropzip::Where::GameLoad, key);
        };
        std::vector<ModalRow> menuRows = tileMenu->rows();
        if (opt.onTas) {
            const std::string key = gameOf[(size_t)art]->key;
            // (as the saves' rows: the label, its button's word in the launcher's yellow)
            menuRows.push_back({"new tas from start", [] { return std::string("start"); }, [&, key] { tasStart("start", "", key, false); }});
            menuRows.push_back({"play tas recording...", [] { return std::string("open"); }, [&, key] {
                tasDialogEnhanced = tas::shiftHeld();
#ifndef __EMSCRIPTEN__
                tasDialog = askOpenTas(stateslots::tasDir(*gameOf[(size_t)art], ""));
#else
                // the page's file picker (web/tilemenu.js: a press the page saw itself is passed over here)
                (void)key;
                EM_ASM({ if (Module.tileMenu) Module.tileMenu.act('tasPlay', !!$0); }, tasDialogEnhanced ? 1 : 0);
#endif
            }});
        }
        tilePane = std::make_unique<Modal>(*font, entries[(size_t)art].title, std::move(menuRows), kW, kH);
        tilePane->onHover = hoverPlay;
        tilePane->onClick = clickPlay;
        tilePane->onClose = [&] {
            if (tileMenu) tileMenu->closed();
        };
        tileMenu->tick(SDL_GetTicks());
        tilePane->open();
    };
    if (opt.menuOpen >= 0) openMenu(opt.menuOpen);
    auto menuUp = [&] { return tilePane && tilePane->isOpen(); };
    // a disc image: identified (discid.h), then a pane in the menu's place (the settings' look): the game, the
    // engine build the disc has, then our ports to run it on, the best one for it in yellow and under the pointer;
    // nothing runs by itself. a disc with no ann file at all says it is not supported
    const Game* discGame = nullptr;
    auto discChosen = [&](const std::string& path) {
        if (!opt.disc || path.empty()) return;
        if (settingsPane.isOpen()) settingsPane.close();
        std::string why;
        iso::Image img;
        auto src = iso::openFile(path, why);
        discid::Result r;
        if (src && img.open(std::move(src), why)) r = discid::identify(discid::ofImage(img));
        const std::string build = r.build ? discid::buildText(*r.build) : r.engine.empty() ? "unknown" : r.engine;
        std::fprintf(stderr, "disc %s: game %s (%.2f), engine %s%s, %zu ann files (%zu in cabinets), best port %s\n", path.c_str(),
                     r.game.empty() ? "?" : r.game.c_str(), r.score, build.c_str(), r.portBuild ? " (the port's)" : "", r.anns, r.cabAnns,
                     r.best.empty() ? "-" : r.best.c_str());
        // the launcher's own titles: cp1250, as the font has its letters
        auto titleOf = [&](const Game* g) {
            for (const LauncherEntry& e : entries)
                if (e.game && g->key == e.game) return std::string(e.title);
            return g->key;
        };
        std::vector<ModalRow> rows;
        const Game* named = r.nearest.empty() ? nullptr : findGame(r.nearest);
        rows.push_back({"game", [t = named ? titleOf(named) : std::string(why.empty() ? (r.app.empty() ? "unknown" : r.app) : why)] { return t; }, nullptr});
        rows.push_back({"disc engine", [build] { return build; }, nullptr});
        int bestRow = -1;
        if (r.verdict == discid::Verdict::Pick) {
            const uint16_t yellow = kLauncherYellow, plain = to565(0xe6, 0xe6, 0xe6);
            for (const discid::EngineRow& e : discid::engineRows()) {
                const Game* g = findGame(e.game);
                if (!g || !g->built) continue;
                const bool isBest = e.game == r.best;
                if (isBest) bestRow = (int)rows.size();
                rows.push_back({e.label, [isBest] { return std::string(isBest ? "best engine" : "run"); },
                                [&, g, path] {
                                    *opt.disc = path;
                                    discGame = g;
                                    if (tilePane) tilePane->close();
                                },
                                isBest ? yellow : plain, isBest ? yellow : (uint16_t)0});
            }
        } else {
            rows.push_back({"not supported", [] { return std::string("no ann files"); }, nullptr});
        }
        tilePane.reset();
        tileMenu.reset();
        tilePane = std::make_unique<Modal>(*font, "custom iso", std::move(rows), kW, kH);
        tilePane->onHover = hoverPlay;
        tilePane->onClick = clickPlay;
        tilePane->open();
        if (bestRow >= 0) tilePane->setHover(bestRow);
    };
    if (!opt.discAtStart.empty()) discChosen(opt.discAtStart);
    // a zip dropped (dropzip.h): its pane in the menu's place, nothing done before "load"
    const Game* dropGame = nullptr;
    // the load's answer, what the result pane shows ("" while the page works)
    auto dropResult = std::make_shared<std::string>();
    [[maybe_unused]] bool dropWaiting = false;
    auto dropPane = [&](const std::string& title, std::vector<ModalRow> rows, int hover) {
        if (settingsPane.isOpen()) settingsPane.close();
        tilePane.reset();
        tileMenu.reset();
        tilePane = std::make_unique<Modal>(*font, title, std::move(rows), kW, kH);
        tilePane->onHover = hoverPlay;
        tilePane->onClick = clickPlay;
        tilePane->open();
        if (hover >= 0) tilePane->setHover(hover);
    };
    auto closePane = [&] {
        if (tilePane) tilePane->close();
    };
    // the pane after a replace (dropzip.h kReplacedTitle): its row what went in, no close row, gone by itself at
    // kReplacedMs from its result (a key, a click or the x sooner); replacedUntil 0: not up or still waiting
    uint64_t replacedUntil = 0;
    bool replacedUp = false;
    // it went (by itself, the x, a key, a click): the hover is the mouse's again at once, not at its next move
    bool replacedGone = false;
    auto loadedPane = [&](const std::string& title) {
        (void)title;
        dropPane(dropzip::kReplacedTitle, dropzip::replacedRows([dropResult] { return dropResult->empty() ? std::string("loading...") : *dropResult; }), -1);
        replacedUp = true;
        tilePane->onClose = [&] { replacedUp = false, replacedUntil = 0, replacedGone = true; };
        if (!dropResult->empty()) replacedUntil = SDL_GetTicks() + dropzip::kReplacedMs;
    };
    // a failed load: its reason in the drop's refusal pane
    auto failedPane = [&](const std::string& title, const std::string& why) {
        replacedUp = false, replacedUntil = 0;
        dropzip::Ask a;
        a.title = title;
        a.note = why;
        int yesRow = -1;
        auto rows = dropzip::askRows(a, nullptr, closePane, &yesRow);
        const int last = (int)rows.size() - 1;
        dropPane(a.title, std::move(rows), last);
    };
    // a tas movie that cannot play: its reason as a plain message, one yellow "close", no x
    auto tasPane = [&](const std::string& why) {
        replacedUp = false, replacedUntil = 0;
        auto rows = messageRows(*font, why, closePane);
        const int last = (int)rows.size() - 1;
        dropPane("tas movie", std::move(rows), last);
        tilePane->noX = true;
    };
    auto zipDropped = [&](const std::string& buf, dropzip::Where::Mode mode, const std::string& forGame) {
        std::vector<std::string> built;
        for (const Game* b : games) built.push_back(b->key);
        dropzip::Where w;
        w.mode = mode;
        w.forGame = forGame;
        w.release = "packed";
        w.built = built;
        dropzip::Found f = dropzip::forButton(dropzip::classify(buf, built), w);
        dropzip::Ask a = dropzip::decide(f, w);
        replacedUp = false, replacedUntil = 0;
        std::fprintf(stderr, "drop: %s%s\n", a.title.c_str(), a.note.empty() ? "" : (": " + a.note).c_str());
        std::function<void()> yes;
        if (a.act == dropzip::Act::StartState && opt.stateZip) {
            const Game* g = findGame(a.game);
            yes = [&, g, zip = f.zip] {
                *opt.stateZip = zip;
                dropGame = g;
                closePane();
            };
        } else if (a.act == dropzip::Act::ReplaceGame || a.act == dropzip::Act::LoadAll) {
            savezip::Data d = f.data;
            if (a.act == dropzip::Act::ReplaceGame) {
                d = {};
                d.games[a.game] = f.files;
                d.only = a.game;
                d.play = f.play;
                if (f.states.has) d.states[a.game] = f.states.files;
            }
            const std::string title = a.act == dropzip::Act::LoadAll ? "all data" : a.game + "'s saves";
            yes = [&, d, title] {
                dropResult->clear();
#ifdef __EMSCRIPTEN__
                // the page writes the stores: the zip it holds, read again there the same way (saves.js dataOf)
                std::string list;
                for (const Game* b : builtGames()) list += b->key + " " + b->webSaveDir + "\n";
                dropZipLoad(list.c_str(), d.only.c_str());
                dropWaiting = true;
#else
                std::string why;
                if (!dataMenu.apply(d, why)) {
                    std::fprintf(stderr, "drop: %s\n", savezip::shortWhy(why).c_str());
                    return failedPane(title, savezip::shortWhy(why));
                }
                if (d.hasSettings && dataMenu.onSettingsLoaded) dataMenu.onSettingsLoaded();
                size_t n = 0;
                long st = -1;
                for (auto& [k, l] : d.games) n += l.size();
                for (auto& [k, l] : d.discs) n += l.size();
                for (auto& [k, l] : d.states) st = (st < 0 ? 0 : st) + (long)l.size();
                *dropResult = dropzip::loadedText(n, st);
                std::fprintf(stderr, "drop: %s\n", dropResult->c_str());
#endif
                loadedPane(title);
            };
        }
        if (!yes && a.act != dropzip::Act::None) {
            a.note = a.act == dropzip::Act::OpenDisc ? "this launcher opens no game's data" : "a state cannot start a game here";
            a.act = dropzip::Act::None;
        }
        int yesRow = -1;
        auto rows = dropzip::askRows(a, yes, closePane, &yesRow);
        // enter loads at once; a refusal's enter closes
        const int last = (int)rows.size() - 1;
        dropPane(a.title, std::move(rows), yesRow >= 0 ? yesRow : last);
    };
    // a file dropped: a zip by its first bytes, else a disc image as before
    // enhanced: shift held on the row or the drop (a .tas plays in enhanced mode)
    auto fileDropped = [&](const std::string& path, bool enhanced) {
        // a tas movie: it plays in the game its header names (that game's data and build warned of when they differ)
        if (opt.onTas && path.size() > 4 && (path.compare(path.size() - 4, 4, ".tas") == 0 || path.compare(path.size() - 4, 4, ".TAS") == 0)) {
            tas::Movie m;
            int64_t pre = 0;
            std::string why;
            if (!tas::readMovie(path, m, pre, why)) return tasPane(why);
            const Game* g = findGame(m.game);
            bool built = false;
            for (const Game* b : builtGames()) built = built || b == g;
            if (!g || !built) return tasPane("this movie is of " + m.game + ", which this launcher does not have: it cannot play");
            // a build, game data or tick step other than the recording's: said, and played when asked (enter: play anyway)
            const std::string w = tas::mismatch(m, opt.dataRoot);
            if (w.empty()) return tasStart("play", path, m.game, enhanced);
            std::fprintf(stderr, "tas: %s\n", w.c_str());
            // the message, "play anyway" framed, then the one way out in yellow as the error's "close" (no x)
            std::vector<ModalRow> rows = messageRows(*font, w + "\n\nplay it anyway?", [&] { closePane(); }, "cancel");
            const int yesRow = (int)rows.size() - 1;
            ModalRow yes{"", [] { return std::string("play anyway"); }, [&, path, game = m.game, enhanced] {
                closePane();
                tasStart("play", path, game, enhanced);
            }};
            yes.centered = yes.framed = true;
            rows.insert(rows.begin() + yesRow, yes);
            dropPane("tas movie", std::move(rows), yesRow);
            tilePane->noX = true;
            return;
        }
        std::string head;
        if (FILE* fp = openHostFile(path, "rb")) {
            char b[4];
            head.assign(b, std::fread(b, 1, sizeof b, fp));
            std::fclose(fp);
        }
        if (!dropzip::looksLikeZip(head)) return discChosen(path);
        // a zip of a game's data (dropzip.h isGameData, the marks of a saves zip, a state and all data first): the
        // disc's way, opened in place as an image
        if (opt.disc && dropzip::isGameDataFile(path)) return discChosen(path);
        std::string buf;
        savezip::readFile(path, buf, savezip::kMaxTotal);
        zipDropped(buf, dropzip::Where::Drop, std::string());
    };
    pickedZip = zipDropped;
    if (!opt.dropAtStart.empty()) {
        fileDropped(opt.dropAtStart, false);
        if (!opt.dropAnswer.empty()) {
            SDL_Event k{};
            k.type = SDL_EVENT_KEY_DOWN;
            k.key.key = opt.dropAnswer == "yes" ? SDLK_RETURN : SDLK_ESCAPE;
            SDL_PushEvent(&k);
        }
    }
#ifdef __EMSCRIPTEN__
    zipDropSay(1);
#endif
#ifdef __EMSCRIPTEN__
    discOpenSay(opt.disc ? 1 : 0);
#endif
    // the pane that is up, if one is
    auto pane = [&]() -> Modal* { return menuUp() ? tilePane.get() : settingsPane.isOpen() ? &settingsPane : nullptr; };
    bool gearHover = false, pressedSettings = false, bare = false;
    auto drawSettings = [&] {
        // the picture with nothing over it (the page's copy)
        if (bare) {
            if (!gear[0].px.empty()) drawGear(0);
            return;
        }
        if (!gear[0].px.empty() && !settingsPane.isOpen()) drawGear(gearHover && !menuUp() ? 1 : 0);
        if (menuUp()) tilePane->draw(screen);
        if (!settingsPane.isOpen()) return;
        settingsPane.draw(screen);
        if (!gear[0].px.empty()) drawGear(1);
    };
    // the pointer on the panes and the gear: true when they took it (the arts then never see it)
    auto settingsPointer = [&](int kind, int x, int y) {
        // the replaced pane: a click anywhere closes it
        if (menuUp() && replacedUp && kind == 2) {
            closePane();
            return true;
        }
        if (menuUp()) {
            gearHover = false;
            tilePane->pointer(kind, x, y);
            return true;
        }
        bool onGear = gearAt.has((float)x, (float)y);
        if (onGear && !gearHover) hoverPlay();
        gearHover = onGear;
        bool open = settingsPane.isOpen();
        settingsPane.pointer(kind, x, y);
        if (kind == 1) {
            pressedSettings = onGear || open;
            return pressedSettings;
        }
        if (kind == 2) {
            if (!pressedSettings) return false;
            pressedSettings = false;
            // the gear's lift opens them; a lift on it with them up is one outside the pane, which closes them
            if (!open && onGear) {
                clickPlay();
                openSettings();
            }
            return true;
        }
        return open || onGear;
    };

    Picker picker(enabled, kW, kH);
    auto draw = [&](int hovered) {
        screen.fill(0);
        // centred at its own size, what lies outside stays black
        gfx::blit(screen, bg, (kW - bg.w) / 2, (kH - bg.h) / 2, 255);
        auto& l = picker.layout();
        for (size_t i = 0; i < entries.size(); i++) {
            std::string title = entries[i].title;
            auto& a = l.arts[i];
            drawShadowed(screen, *font, pickerLabelX(*font, title, a), a.y + a.h + l.labelGap, title,
                         enabled[i] ? 0xffff : to565(0xa0, 0xa0, 0xa0));
            if ((int)i != hovered) gfx::blit(screen, normal[i], a.x, a.y, 255);
        }
        // over its neighbours' labels if it comes to that
        if (hovered >= 0) {
            PickerRect h = pickerHovered(l.arts[(size_t)hovered]);
            gfx::blit(screen, big[(size_t)hovered], h.x, h.y, 255);
        }
        drawLauncherCorners(screen, *font);
        drawSettings();
    };
    if (!opt.shotFile.empty()) {
        draw(opt.hoverInShot);
        int cx = 400, cy = 20;
        if (opt.hoverInShot >= 0) {
            auto& a = picker.layout().arts[(size_t)opt.hoverInShot];
            cx = a.x + a.w / 2, cy = a.y + a.h / 2;
        }
        drawHand(opt.hoverInShot >= 0, cx, cy);
        std::string png = formats::encodePng(kW, kH, formats::toRgba(screen.px, {}));
        if (FILE* f = openHostFile(opt.shotFile, "wb")) {
            std::fwrite(png.data(), 1, png.size(), f);
            std::fclose(f);
        }
        return nullptr;
    }
    if (opt.pressKey) {
        SDL_Event k{};
        k.type = SDL_EVENT_KEY_DOWN;
        k.key.key = (SDL_Keycode)opt.pressKey;
        SDL_PushEvent(&k);
    }
    const Game* out = nullptr;
    // gamepads, for the panes only (the game has none of its own): opened as they come, closed when a game is picked
    std::vector<SDL_Gamepad*> pads;
    bool padsUp = SDL_InitSubSystem(SDL_INIT_GAMEPAD);
    bool open = true;
    // the system's goes, as in the game (MOUSE^HIDE); no hand before there is a mouse (a phone)
    SDL_HideCursor();
    // off the picture until the mouse says where it is (sdl's state is 0,0 before its first event)
    int mouseX = -1000, mouseY = -1000;
    if (opt.startX >= 0) {
        mouseX = opt.startX, mouseY = opt.startY;
        picker.pointerMove((float)mouseX, (float)mouseY);
        picker.takeHoverEntered();
    }
    // --launcher-hover in a shown window: that art looks hovered until the mouse says otherwise
    int forced = opt.hoverInShot;
    if (forced >= 0) {
        auto& a = picker.layout().arts[(size_t)forced];
        mouseX = a.x + a.w / 2, mouseY = a.y + a.h / 2;
    }
#ifdef __EMSCRIPTEN__
    // -2: none told yet, so the first frame tells the page its hover even when it is none (-1)
    int shownToPage = -2, frames = 0;
    int toldMouseX = -1001, toldMouseY = -1001;
#endif
    PointerPlace pointerAt;
    // the checks' keys (opt.keys), one a frame, and the frames shown
    size_t keyAt = 0;
    int shown = 0;
    // a mouse's hover where it is, as a move to the same spot would give it: the settings' row under it, nothing behind
    // them lit (escape's settings kept the art or the gear under the pointer lit until a move)
    auto hoverWhereMouse = [&] {
        if (!pointerAt.isMouse() || mouseX <= -1000) return;
        if (settingsPointer(0, mouseX, mouseY)) picker.pointerMove(-1, -1);
        else picker.pointerMove((float)mouseX, (float)mouseY);
    };
    while (open) {
#ifdef __EMSCRIPTEN__
        // a tap on the page's copy of this picture before this one was up
        if (!frames) {
            if ((out = pickedOnPage(games))) break;
            if (heldSettingsTaken() && !settingsPane.isOpen()) openSettings();
            // held on an art of the page's copy: its menu
            if (char* k = heldMenuTaken()) {
                for (size_t i = 0; i < gameOf.size(); i++)
                    if (gameOf[i] && gameOf[i]->key == k) openMenu((int)i);
                std::free(k);
            }
        }
        // once a page, a few frames in: the picture bare, for the page to show when a game ends
        if (++frames == 3 && launcherPictureWanted()) {
            bare = true;
            draw(-1);
            bare = false;
            std::vector<int> r;
            std::string keys;
            auto& l = picker.layout();
            for (size_t i = 0; i < entries.size(); i++)
                if (gameOf[i]) {
                    r.insert(r.end(), {l.arts[i].x, l.arts[i].y, l.arts[i].w, l.arts[i].h});
                    keys += gameOf[i]->key + "\n";
                }
            r.insert(r.end(), {gearAt.x, gearAt.y, gearAt.w, gearAt.h});
            const formats::Bitmap& hb = hand[0].bmp;
            std::vector<uint8_t> h = hb.px.empty() ? std::vector<uint8_t>() : formats::toRgba(hb.px, hb.alpha);
            keepLauncherPicture(screen.px.data(), kW, kH, r.data(), (int)r.size() / 4, keys.c_str(), h.data(), h.empty() ? 0 : hb.w, hb.h,
                                hand[0].x, hand[0].y);
        }
#endif
        // the picture's place as this frame has it (a row's scaling, a resize, another density, fullscreen): the hand
        // goes back under the mouse before anything is drawn, as a move to the same spot would put it (after a
        // finger it stays where it is in the picture)
        video.updateLayout();
        if (replacedGone) {
            replacedGone = false;
            // a mouse's hover where it is (the moves over the pane were the pane's); on the desktop the window's
            // cursor and the real pointer too, as after a dialog (pointerback.h). a finger has lifted: nothing hovers
            hoverWhereMouse();
#ifndef __EMSCRIPTEN__
            if (!opt.pointers || !pointerAt.isTouch()) pointerBack({false, true});
#endif
        }
        if (int gx = mouseX, gy = mouseY; mouseX > -1000 && pointerAt.moved(video, gx, gy)) {
            mouseX = gx, mouseY = gy;
            if (settingsPointer(0, gx, gy)) picker.pointerMove(-1, -1);
            else picker.pointerMove((float)gx, (float)gy);
        }
        int shownHover = picker.hover() >= 0 ? picker.hover() : forced;
        draw(shownHover);
        // anywhere the mouse is, past the picture's left or top edge too: drawn clipped (-1000 is no mouse yet)
        // the active hand over what reacts: an art, the gear, a row, the close button
        Modal* up = pane();
        if (mouseX > -1000) drawHand(shownHover >= 0 || gearHover || (up && (up->hover() >= 0 || up->closeHover())), mouseX, mouseY);
        // no debug overlay over the launcher; it stays the game's
        if (opt.overlay) opt.overlay->tick(SDL_GetTicks());
        video.present(screen);
        if (opt.onFrame) opt.onFrame(settingsPane, screen);
#ifdef __EMSCRIPTEN__
        // the launcher's sounds go out the same way as a game's (app_main.cpp)
        if (mixer.active()) webAudio(mixer);
#endif
#ifdef __EMSCRIPTEN__
        // the page's start up text goes with the first picture
        static bool told = false;
        if (!told) {
            told = true;
            EM_ASM({ if (Module.firstPicture) Module.firstPicture(); });
        }
#endif
        if (++shown == 1 && opt.closeAfterFrames >= 0) std::fprintf(stderr, "launcher: first frame\n");
        // BLOOMOO_LAUNCHER_ROW=LABEL (checks): once the settings are open (the keys' escape), that row pressed as enter
        // presses it, once
        if (static bool rowDone = false; !rowDone && settingsPane.isOpen())
            if (const char* r = std::getenv("BLOOMOO_LAUNCHER_ROW")) {
                rowDone = true;
                // BLOOMOO_LAUNCHER_SHIFT=1 (checks): shift held as it is pressed
                const bool shift = std::getenv("BLOOMOO_LAUNCHER_SHIFT") != nullptr;
                if (shift) SDL_SetModState(SDL_KMOD_LSHIFT);
                std::fprintf(stderr, "launcher: row %s %s%s\n", r, settingsPane.pressRow(r) ? "pressed" : "not there", shift ? " with shift" : "");
                if (shift) SDL_SetModState(SDL_KMOD_NONE);
            }
        if (keyAt < opt.keys.size()) {
            SDL_Event k{};
            k.type = SDL_EVENT_KEY_DOWN;
            k.key.key = opt.keys[keyAt++];
            k.common.timestamp = SDL_GetTicksNS();
            SDL_PushEvent(&k);
        }
        if (opt.closeAfterFrames >= 0 && shown > opt.closeAfterFrames) {
            std::fprintf(stderr, "launcher: closed after %d frames\n", opt.closeAfterFrames);
            break;
        }
        SDL_Event ev;
        bool got;
        if (opt.nextFrame) {
            opt.nextFrame();
            got = SDL_PollEvent(&ev);
        } else {
            got = SDL_WaitEventTimeout(&ev, 100);
        }
        while (open && got) {
#ifdef __EMSCRIPTEN__
            webEscAlias(ev);  // § and ` are escape (esckey.h)
#endif
            if (ev.type == SDL_EVENT_KEY_DOWN && isFullscreenKey(ev.key.key, ev.key.mod)) {
#ifndef __EMSCRIPTEN__
                video.toggleFullscreen();
#endif
#ifndef __EMSCRIPTEN__
            } else if (ev.type == SDL_EVENT_WINDOW_FOCUS_GAINED) {
                // back from another app (alt tab): the pointer's moves meanwhile went elsewhere, one move at it now
                // (pointerback.h)
                pointerBack({false, true});
#endif
            } else if (opt.pointers && opt.pointers->finger(ev, video, mouseX, mouseY)) {
                // a finger landing while a press is held makes it no long press: the player is doing something else
                if (ev.type == SDL_EVENT_FINGER_DOWN && ev.tfinger.touchID != SDL_MOUSE_TOUCHID && ev.tfinger.touchID != SDL_PEN_TOUCHID) picker.noLongPress();
                // the gesture code, below; the hand is a finger's now, kept in the picture when the picture moves
                if ((ev.type == SDL_EVENT_FINGER_DOWN || ev.type == SDL_EVENT_FINGER_MOTION) && ev.tfinger.touchID != SDL_MOUSE_TOUCHID &&
                    ev.tfinger.touchID != SDL_PEN_TOUCHID) {
                    int ww = 0, wh = 0;
                    SDL_GetWindowSize(video.window(), &ww, &wh);
                    float wx = 0, wy = 0;
                    Pointers::fingerAt(ev, ww, wh, wx, wy);
                    pointerAt.finger(wx, wy);
                }
            } else if (!opt.pointers || opt.pointers->mouseAllowed(ev)) {
                // into picture coordinates, the way the game takes them (app_main.cpp): over the bars too,
                // past 0 or the size, where nothing is hit. no picture yet: where it was
                int gx = mouseX, gy = mouseY;
                bool took = false;
                if (ev.type == SDL_EVENT_MOUSE_MOTION) {
                    pointerAt.mouse(ev.motion.x, ev.motion.y);
                    video.toGame(ev.motion.x, ev.motion.y, gx, gy);
                    ev.motion.x = (float)gx, ev.motion.y = (float)gy;
                    mouseX = gx, mouseY = gy;
                    forced = -1;
                    took = settingsPointer(0, gx, gy);
                    if (took) picker.pointerMove(-1, -1);
                } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev.type == SDL_EVENT_MOUSE_BUTTON_UP) {
                    pointerAt.mouse(ev.button.x, ev.button.y);
                    video.toGame(ev.button.x, ev.button.y, gx, gy);
                    ev.button.x = (float)gx, ev.button.y = (float)gy;
                    if (ev.button.button == SDL_BUTTON_LEFT)
                        took = settingsPointer(ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN ? 1 : 2, gx, gy);
                    // the other buttons reach no art behind a pane
                    else took = pane() != nullptr;
                } else if (ev.type == SDL_EVENT_DROP_FILE) {
                    if (ev.drop.data) fileDropped(fromSdlPath(ev.drop.data), tas::shiftHeld());
                    took = true;
                } else if (ev.type == SDL_EVENT_GAMEPAD_ADDED) {
                    if (SDL_Gamepad* p = SDL_OpenGamepad(ev.gdevice.which)) pads.push_back(p);
                } else if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                    // a gamepad on a pane: the pad's arrows, a (south) presses, b (east), back or start closes; with no
                    // pane up its arrows go over the arts and a picks the one lit, as the keys do
                    SDL_Keycode k = 0;
                    switch (ev.gbutton.button) {
                    case SDL_GAMEPAD_BUTTON_DPAD_UP: k = SDLK_UP; break;
                    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: k = SDLK_DOWN; break;
                    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: k = SDLK_LEFT; break;
                    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: k = SDLK_RIGHT; break;
                    case SDL_GAMEPAD_BUTTON_SOUTH: k = SDLK_RETURN; break;
                    case SDL_GAMEPAD_BUTTON_EAST:
                    case SDL_GAMEPAD_BUTTON_BACK:
                    case SDL_GAMEPAD_BUTTON_START: k = SDLK_ESCAPE; break;
                    default: break;
                    }
                    if (Modal* up = pane(); up && k) up->key(k);
                    else if (k == SDLK_RETURN && picker.hover() >= 0) {
                        SDL_Event kev{};
                        kev.type = SDL_EVENT_KEY_DOWN;
                        kev.key.key = SDLK_RETURN;
                        if (picker.handle(kev) == Picker::Chosen) {
                            out = gameOf[(size_t)picker.chosen()];
                            open = false;
                        }
                    } else if (k) picker.arrow(k);
                    took = true;
                }
                // keys go to the pane that is up: they pick no game behind it
                if (ev.type == SDL_EVENT_KEY_DOWN) {
                    // escape (on the page § and ` too, webEscAlias) with nothing up opens the settings, with them up
                    // closes them (Modal::key), with another pane up closes that one, as before: it never closes the
                    // launcher
                    if (ev.key.key == SDLK_ESCAPE && (ev.key.repeat || !pane())) {
                        // (a held key's repeats toggle nothing)
                        if (!ev.key.repeat) {
                            openSettings();
                            hoverWhereMouse();
                        }
                        took = true;
                    } else if (menuUp() && replacedUp) {
                        closePane();
                        took = true;
                    } else if (Modal* up = pane()) {
                        up->key(ev.key.key);
                        took = true;
                    }
                }
                Picker::Outcome o = took ? Picker::None : picker.handle(ev);
                if (o == Picker::Menu) {
                    openMenu(picker.menu());
                    picker.pointerMove(-1, -1);
                } else if (o == Picker::Chosen) {
                    out = gameOf[(size_t)picker.chosen()];
                    open = false;
                } else if (o == Picker::Closed) {
                    open = false;
                }
            }
            got = open && SDL_PollEvent(&ev);
        }
        // the game's touch code: a tap is a click with its hover before it, a held finger hovers
        if (opt.pointers && open) {
            for (auto& g : opt.pointers->take((uint32_t)SDL_GetTicks())) {
                if (opt.overlay && opt.pointers->common(g, video, *opt.overlay)) continue;
                if (g.type == GestureEvent::MouseMove) {
                    bool took = settingsPointer(0, g.x, g.y);
                    picker.pointerMove(took ? -1.f : (float)g.x, took ? -1.f : (float)g.y);
                    mouseX = g.x, mouseY = g.y;
                    forced = -1;
                } else if (g.type == GestureEvent::MouseDown) {
                    if (!settingsPointer(1, g.x, g.y)) picker.pointerDown((float)g.x, (float)g.y, SDL_GetTicks());
                } else if (g.type == GestureEvent::MouseUp) {
                    if (!settingsPointer(2, g.x, g.y) && picker.pointerUp((float)g.x, (float)g.y) == Picker::Chosen) {
                        out = gameOf[(size_t)picker.chosen()];
                        open = false;
                    }
                    // a lifted finger is over nothing: the next tap on the same option enters it again and
                    // sounds as a mouse entering it does (it kept the option hovered, and a second tap was silent)
                    gearHover = false;
                    if (Modal* up = pane()) up->unhover();
                }
            }
            // the two finger joystick: the page's element over the canvas (web/joystick.js), as in a game
            opt.pointers->showJoystick(kW, kH);
        }
#ifdef __EMSCRIPTEN__
        // what the page's checks read (tests/web/launcher_e2e.js)
        if (picker.hover() != shownToPage) {
            shownToPage = picker.hover();
            EM_ASM({ Module.launcherHover = $0; }, shownToPage);
        }
        // where the hand is, in picture pixels (-1000: no mouse yet)
        if (mouseX != toldMouseX || mouseY != toldMouseY) {
            toldMouseX = mouseX, toldMouseY = mouseY;
            EM_ASM({ var m = Module.launcherMouse = []; m.push($0); m.push($1); }, mouseX, mouseY);
        }
        // the panes as the checks find them (and the page, for the rows that act inside the click: web/index.html):
        // open, the row under the pointer, where the gear and rows are, what each row shows
        tellPane("launcherSettings", settingsPane, gearHover, {gearAt.x, gearAt.y, gearAt.w, gearAt.h}, "");
        if (tilePane) tellPane("launcherMenu", *tilePane, false, {}, tileMenu ? tileMenu->game().key : "");
#endif
        // a press held on an art: its menu, and the press goes (its lift picks nothing)
        if (open && picker.tick(SDL_GetTicks()) == Picker::Menu) {
            openMenu(picker.menu());
            picker.pointerMove(-1, -1);
        }
        if (menuUp() && tileMenu) tileMenu->tick(SDL_GetTicks());
        if (settingsPane.isOpen()) dataMenu.tick(SDL_GetTicks());
        // the rows' tips (a rest of the pointer, a held press)
        settingsPane.tick(SDL_GetTicks());
        if (tilePane) tilePane->tick(SDL_GetTicks());
        if (isoAsk)
            if (auto p = isoAsk->take()) {
                isoAsk.reset();
                discChosen(*p);
            }
#ifdef __EMSCRIPTEN__
        if (opt.disc)
            if (char* d = convertTaken()) {
                std::string p = d;
                std::free(d);
                convertKept(p);
            }
        if (opt.disc)
            if (char* d = discTaken()) {
                std::string p = d;
                std::free(d);
                discChosen(p);
            }
#endif
        if (discGame) {
            out = discGame;
            open = false;
        }
        if (dropGame) {
            out = dropGame;
            open = false;
        }
        if (tasDialog)
            if (auto p = tasDialog->take()) {
                tasDialog.reset();
                if (!p->empty()) fileDropped(*p, tasDialogEnhanced);
            }
        if (tasAnyAsk)
            if (auto p = tasAnyAsk->take()) {
                tasAnyAsk.reset();
                if (!p->empty()) {
                    tasAnyLast() = hostPathText(hostFsPath(*p).parent_path());
                    fileDropped(*p, tasAnyEnhanced);
                }
            }
        // the page's .tas drop (web/index.html tasOpen)
        if (std::string& d = tas::webDrop(); !d.empty()) {
            const std::string p = d;
            d.clear();
            const bool enh = tas::webDropEnhanced();
            tas::webDropEnhanced() = false;
            fileDropped(p, enh);
        }
        if (tasGame) {
            out = tasGame;
            open = false;
        }
        if (replacedUp && replacedUntil && SDL_GetTicks() >= replacedUntil) closePane();
#ifdef __EMSCRIPTEN__
        if (int n = dropZipSize(); n >= 0) {
            std::string buf((size_t)n, '\0');
            dropZipCopy(buf.data());
            const std::string by = takeJs(dropZipFor());
            if (by.rfind("game ", 0) == 0) zipDropped(buf, dropzip::Where::GameLoad, by.substr(5));
            else zipDropped(buf, by == "data" ? dropzip::Where::DataLoad : dropzip::Where::Drop, std::string());
        }
        if (dropWaiting) {
            char* r = dropZipResult();
            if (*r) {
                *dropResult = r;
                dropWaiting = false;
                // a failure: its reason in the refusal pane; else the replaced pane's clock runs from now
                if (dropResult->rfind("loaded ", 0) != 0) failedPane("saves", *dropResult);
                else replacedUntil = SDL_GetTicks() + dropzip::kReplacedMs;
                // the settings the zip had: the window takes them (the page wrote them)
                loadSettings();
                if (dataMenu.onSettingsLoaded) dataMenu.onSettingsLoaded();
            }
            std::free(r);
        }
#endif
        if (picker.takeHoverEntered()) hoverPlay();
#ifdef __EMSCRIPTEN__
        // the waking tap's sound, once the context runs
        if (hoverWaiting && soundCanPlay()) {
            if (SDL_GetTicks() + 1 - hoverWaiting < 600) hoverPlay();
            hoverWaiting = 0;
        }
        if (clickWaiting && soundCanPlay()) {
            if (SDL_GetTicks() + 1 - clickWaiting < 600) clickPlay();
            clickWaiting = 0;
        }
#endif
    }
    video.forgetLast();
#ifndef __EMSCRIPTEN__
    // what the checks count (tests/shell/dropzip_test.sh); the page counts them itself (Module.launcherSounds, launcherClicks)
    std::fprintf(stderr, "launcher: sounds hover %d click %d\n", hovers, clicks);
#endif
#ifdef __EMSCRIPTEN__
    // the page's switch of the fullscreen row (web/index.html) acts only while the settings are up, its menu
    // rows only while a menu is
    discOpenSay(0);
    zipDropSay(0);
    EM_ASM({
        if (Module.launcherSettings) Module.launcherSettings.open = false;
        if (Module.launcherMenu) Module.launcherMenu.open = false;
    });
#endif
    tilePane.reset();
    tileMenu.reset();
    if (out && opt.pickX && opt.pickY) *opt.pickX = picker.pickX(), *opt.pickY = picker.pickY();
    if (out && opt.pickHand && picker.pickX() >= 0) {
        // the picked art was under it, so the active one
        *opt.pickHand = hand[1].bmp, *opt.pickHandX = hand[1].x, *opt.pickHandY = hand[1].y;
        if (opt.pickHandDrawn) *opt.pickHandDrawn = mouseX > -1000;
    }
    // a press on the picked art may still have its lift and motions on the way; none is for the game
    for (SDL_Gamepad* p : pads) SDL_CloseGamepad(p);
    if (padsUp) SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    if (opt.pointers) {
        opt.pointers->drop((uint32_t)SDL_GetTicks());
        opt.pointers->showJoystick(kW, kH);
    }
    return out;
}

bool loadLauncherLook(const std::string& dataRoot, LauncherLook& out) {
    LauncherFiles files{dataRoot, {}};
    if (!files.load()) return false;
    out.font = formats::loadFnt(files.read("font.fnt"));
    if (auto ann = formats::loadAnn(files.read("cursor.ann"))) {
        auto frames = formats::decodeAnnImages(*ann);
        for (auto& e : ann->events) {
            int which = e.name == "std" || e.name == "STD" ? 0 : e.name == "active" || e.name == "ACTIVE" ? 1 : -1;
            if (which < 0 || e.imageIndex.empty() || e.frames.empty()) continue;
            size_t im = (size_t)e.imageIndex[0];
            out.hand[which] = frames[im];
            out.handX[which] = ann->images[im].x + e.frames[0].dx;
            out.handY[which] = ann->images[im].y + e.frames[0].dy;
        }
    }
    out.hoverSound = files.read("hover.ogg");
    out.clickSound = files.read("click.ogg");
    return out.font.has_value();
}

}
