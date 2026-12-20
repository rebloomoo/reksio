#pragma once
// window + presentation: the 16 bit screen as a texture, nearest scaling, letterboxed. the gpu
// scales and presents (metal, direct3d, vulkan, opengl; webgl in a browser, web/present.js), with
// software as the fallback. what goes into the picture stays on the cpu: the game's compositing
// has to match the original's software blits bit for bit
#include "gfx/surface.h"

#include <SDL3/SDL_render.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace bloomoo::platform {

// --renderer / BLOOMOO_RENDERER, before Video::open: auto (the gpu, else software), gpu (a gpu or
// no window), software. false for anything else; web also takes webgl1 and webgl2
bool setRendererChoice(const std::string& choice);

// the filter of the scaling (the launcher's settings, aliasing). the bicubics are one kernel with
// mitchell-netravali's b and c, run in a shader; where there is none, bilinear stands in
enum class Filter { Nearest = 0, Bilinear = 1, Mitchell = 2, BSpline = 3, CatmullRom = 4 };
// "nearest", "bilinear", "mitchell", "b-spline", "catmull-rom"
const char* filterName(Filter f);
// the kernel's b and c; false for nearest and bilinear
bool bicubicBC(Filter f, float& b, float& c);

// how the picture fills the window (the launcher's settings, scaling): the largest whole multiple,
// the largest fit keeping the shape, or the whole window
enum class Scaling { Integer = 0, Fit = 1, Stretch = 2 };
// the setting's value (-1 auto): auto is integer on a desktop, fit on a touch screen
Scaling scalingFor(int setting);
// a touch screen: on the web ?touchkeys, or touch points with a coarse pointer (web/joystick.js); never native
bool touchScreen();

class Video {
public:
    // hidden: no window on the screen (tests)
    bool open(int w, int h, const char* title, bool hidden = false);
    void close();
    ~Video() { close(); }

    // a picture of another size than the last (a race's two games side by side, 1600 x 600: tasrace.h raceSplit) is
    // taken as it is: the texture follows it, the scaling fits it to the window and the mappings below are of it
    void present(const gfx::Surface& s, const gfx::Surface* overlay = nullptr);
    // the size of the picture shown now (the game's, or a race's two side by side)
    int pictureW() const { return w_; }
    int pictureH() const { return h_; }
    // a frame with no new picture: what is up stays (black when nothing was), at the same pace as present
    void presentHeld();
    // the next present draws even when the picture looks the same (the canvas may not hold it)
    void invalidate() { shownValid_ = false; }
    // the last picture's surfaces are going away: a live resize has nothing to show again
    void forgetLast() { last_ = lastOverlay_ = nullptr; }
    // F11: windowed <-> fullscreen; leaving fullscreen restores the windowed size
    void toggleFullscreen();
    void setFullscreen(bool on);
    bool fullscreen() const { return fullscreen_; }
    // as it is now: the window's own state; on the web the page's (Esc, F11 and the browser enter or leave it
    // without the engine)
    bool fullscreenNow() const;
    // the filter of the scaling to the window; the launcher's settings
    void setFilter(Filter f);
    Filter filter() const { return filter_; }
    // integer, fit or stretch; the next present and every mapping below take it
    void setScaling(Scaling s);
    Scaling scaling() const { return scaling_; }
    // window pixel -> game pixel, false when outside the letterboxed picture. gx, gy are set either way
    // (outside: past 0 or the size, the way the game takes a mouse over the bars); untouched only with no picture
    bool toGame(float wx, float wy, int& gx, int& gy) const;
    // the other way: a game point to window coordinates (for a cursor warp)
    bool toWindow(int gx, int gy, float& wx, float& wy) const;
    // a move of the window's pointer (window coordinates) as game pixels, for a locked pointer's relative moves
    bool moveToGame(float dx, float dy, float& gdx, float& gdy) const;

    SDL_Window* window() const { return win_; }
    // the driver in use: metal, opengl, software... on the web webgl2, webgl1 or 2d
    const std::string& rendererName() const { return driver_; }
    // checks: the output as rgba bytes without showing it, size in pw x ph; false without a renderer
    bool readBack(std::vector<uint8_t>& rgba, int& pw, int& ph);
    SDL_FRect pictureOnOutput() const { return dst_; }
    // the window's size (the page's, on the web) and the picture's place taken now, as the next present would
    void updateLayout() {
        if (win_) updatePresentation();
    }
    // what was last presented, drawn again
    void redrawPicture();
    // the renderer (native) for the checks that the launcher's window goes on as the game's; null on the web
    SDL_Renderer* renderer() const { return ren_; }
    // BLOOMOO_TRACE: a line with the window's id, the renderer and where it is, tagged with what
    void traceWindow(const char* what) const;

private:
    void updatePresentation();
    // the texture (the page's presenter) at a new picture size
    void resizePicture(int w, int h);
    bool outputSize(int& pw, int& ph) const;
    bool createRenderer();
    void destroyRenderer();
    void waitForRefresh();
    void reportPerf();
    static bool SDLCALL onEvent(void* self, SDL_Event* ev);
    SDL_FRect dst_{};          // the picture on the render output, physical pixels
    SDL_Window* win_ = nullptr;
    SDL_Renderer* ren_ = nullptr;
    SDL_Texture* tex_ = nullptr;
    int w_ = 0, h_ = 0;
    int openW_ = 0, openH_ = 0;  // the game's picture size the window was opened for (its default size, its minimum)
    int outW_ = 0, outH_ = 0;  // render output in physical pixels
    bool fullscreen_ = false;
    Filter filter_ = Filter::Nearest;
    bool smooth() const { return filter_ != Filter::Nearest; }
    // the bicubic shader on sdl's gpu renderer (mac: metal); null where there is none
    SDL_GPURenderState* bicubic_ = nullptr;
    SDL_GPUShader* bicubicShader_ = nullptr;
    void createBicubic();
    bool bicubicOn() const;
    Scaling scaling_ = Scaling::Integer;
    // the window's size at the start (points), and the display's scale changed under it
    void defaultWindowSize(SDL_DisplayID d, int& ww, int& wh) const;
    int defaultW_ = 0, defaultH_ = 0;
    bool scaleChanged_ = false;
    SDL_Texture* scaled_ = nullptr;  // filtered at 16 bits: the scaled picture on 565 levels
    // the picture last drawn; an unchanged one is not drawn again, only what changed is uploaded
    std::vector<uint16_t> shown_;
    bool shownValid_ = false;
    // the texture holds shown_ (uploaded since it was made), whether or not the window shows it now
    bool texHeld_ = false;
    // macos runs a live resize inside the event pump: the watch shows this one again at the new size
    const gfx::Surface* last_ = nullptr;
    const gfx::Surface* lastOverlay_ = nullptr;
    bool presenting_ = false;
    int sameFrames_ = 0;
    std::string driver_;
    bool deviceLost_ = false, textureLost_ = false;  // set from the event watch, seen by present
    uint64_t nextRefreshNs_ = 0, refreshNs_ = 16666667;
    // BLOOMOO_PERF
    double perfDiff_ = 0, perfUpload_ = 0, perfDraw_ = 0;
    int perfPresents_ = 0, perfDrawn_ = 0;
    uint64_t perfRows_ = 0;
};

// how many os windows and renderers (the page's presenters on the web) this process has made, for the
// checks: launcher, game and the way back are one of each
int windowsMade();
int renderersMade();

// the parts of a w x h picture that differ from shown, at most maxBands rectangles from top to
// bottom; shown then holds px. all: everything counts as changed. returns how many
struct DirtyBand {
    int x, y, w, h;
};
size_t diffPicture(std::vector<uint16_t>& shown, const uint16_t* px, int w, int h, bool all, DirtyBand* bands, size_t maxBands);
// a GL_RENDERER string of a gl that runs on the cpu (no gpu in the machine)
bool softwareGLRenderer(const char* name);

// the default window's scale S: the display's (displayScale, its pixels per point times its content scale)
// when it is whole, else 1; less while w x h times S (density pixels a point) is past the usable area.
// the window is then w x h times S physical pixels, w * S / density points
int windowScaleFor(float displayScale, float density, int usableW, int usableH, int w, int h);
// that window's size in points (what SDL_CreateWindow takes)
void windowSizeFor(float displayScale, float density, int usableW, int usableH, int w, int h, int& ww, int& wh);
// where the w x h picture goes inside a pw x ph output, by the scaling; centred
SDL_FRect pictureRect(int pw, int ph, int w, int h, Scaling mode);
// a point of a ww x wh window (logical, as events give it) -> a pixel of the w x h picture, through the
// pw x ph output (physical pixels: ww x wh times the display's density) and the scaling. true inside the
// picture; outside, over the bars, gx, gy go past 0 or the size as they are. what Video::toGame does
bool windowToPicture(float wx, float wy, int ww, int wh, int pw, int ph, int w, int h, Scaling mode, int& gx, int& gy);
// the other way, the middle of game pixel gx, gy in window points: where a cursor warp goes (Video::toWindow)
void pictureToWindow(int gx, int gy, int ww, int wh, int pw, int ph, int w, int h, Scaling mode, float& wx, float& wy);
// F11, alt + enter, cmd + enter: for the window, never for the game
bool isFullscreenKey(SDL_Keycode key, SDL_Keymod mod);

}
