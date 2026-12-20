#include "platform/video.h"

#include "formats/png.h"
#include "platform/hostpath.h"
#include "platform/settings.h"

#include <SDL3/SDL.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

namespace bloomoo::platform {

static std::string gChoice = "auto";
static int gWindowsMade = 0, gRenderersMade = 0;
static bool gTrace = std::getenv("BLOOMOO_TRACE") != nullptr;

int windowsMade() { return gWindowsMade; }
int renderersMade() { return gRenderersMade; }

void Video::traceWindow(const char* what) const {
    if (!gTrace) return;
    int x = 0, y = 0, w = 0, h = 0;
    if (win_) {
        SDL_GetWindowPosition(win_, &x, &y);
        SDL_GetWindowSize(win_, &w, &h);
    }
    std::fprintf(stderr, "video: %s window %u renderer %p %dx%d at %d,%d%s (windows %d renderers %d)\n", what, win_ ? SDL_GetWindowID(win_) : 0,
                 (void*)ren_, w, h, x, y, fullscreen_ ? " fullscreen" : "", gWindowsMade, gRenderersMade);
}

bool setRendererChoice(const std::string& choice) {
    bool ok = choice == "auto" || choice == "gpu" || choice == "software";
#ifdef __EMSCRIPTEN__
    ok = ok || choice == "webgl1" || choice == "webgl2";
#endif
    if (ok) gChoice = choice;
    else std::fprintf(stderr, "video: unknown renderer %s, using %s\n", choice.c_str(), gChoice.c_str());
    return ok;
}

bool softwareGLRenderer(const char* name) {
    if (!name) return false;
    std::string s = name;
    for (char& c : s) c = (char)SDL_tolower((unsigned char)c);
    for (const char* cpu : {"llvmpipe", "softpipe", "swrast", "swiftshader", "software", "gdi generic", "basic render"})
        if (s.find(cpu) != std::string::npos) return true;
    return false;
}

bool Video::open(int w, int h, const char* title, bool hidden) {
    w_ = openW_ = w;
    h_ = openH_ = h;
    SDL_WindowFlags more = hidden ? SDL_WINDOW_HIDDEN : 0;
#ifdef __EMSCRIPTEN__
    // the page works out the full size of the screen it may use (Module.viewW / viewH,
    // web/index.html; ios home screen apps leave the home indicator strip out of innerHeight)
    // and the window follows it every frame; sdl keeps the backing store at that size x
    // devicePixelRatio, so scaling happens once, in physical pixels.
    // sdl writes the window title into document.title; the page's own title (the game's name,
    // what the share sheet and the home screen show) stays
    std::string page = emscripten_run_script_string("document.title");
    win_ = SDL_CreateWindow(page.empty() ? title : page.c_str(), w, h, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | more);
#else
    // windowed at the display's scale (a retina mac: 1600x1200 pixels for 800x600 points), the picture
    // at that whole multiple and no bars. no window size is kept between runs, so this is every start
    int ww = w, wh = h;
    defaultWindowSize(SDL_GetPrimaryDisplay(), ww, wh);
    win_ = SDL_CreateWindow(title, ww, wh, SDL_WINDOW_FILL_DOCUMENT | SDL_WINDOW_HIGH_PIXEL_DENSITY | more | SDL_WINDOW_RESIZABLE);
    defaultW_ = ww, defaultH_ = wh;
    // never smaller than the picture, or than the default window (a fractional density's 1:1 picture)
    if (win_) SDL_SetWindowMinimumSize(win_, SDL_min(w, ww), SDL_min(h, wh));
#endif
    if (!win_) return false;
    gWindowsMade++;
    if (!createRenderer()) return false;
    std::fprintf(stderr, "video: renderer %s (%s)\n", driver_.c_str(), gChoice.c_str());
    updatePresentation();
    SDL_AddEventWatch(onEvent, this);
    traceWindow("opened");
    return true;
}

#ifdef __EMSCRIPTEN__
// web: the page's own presenter (web/present.js), sdl only keeps the canvas's size. the main loop
// waits for the browser's frame (app_main.cpp), nothing here waits at all: no renderer means no
// faked vsync in SDL_RenderPresent, which spun on the clock until a 60 hz tick
bool Video::createRenderer() {
    int want = gChoice == "gpu" ? 1 : gChoice == "software" ? 2 : gChoice == "webgl1" ? 3 : gChoice == "webgl2" ? 4 : 0;
    int kind = EM_ASM_INT({
        // the last instance's presenter on the same canvas (web/index.html newInstance keeps it): its context goes on
        if (Module.present && Module.present.release) Module.present.release();
        Module.present = Module.makePresenter(Module.canvas, $0, $1, ['auto', 'gpu', 'software', 'webgl1', 'webgl2'][$2]);
        return (['2d', 'webgl1', 'webgl2']).indexOf(Module.present.kind());
    }, w_, h_, want);
    driver_ = kind == 2 ? "webgl2" : kind == 1 ? "webgl1" : "2d";
    gRenderersMade++;
    EM_ASM({ Module.present.filter($0); }, (int)filter_);
    return true;
}

void Video::destroyRenderer() {}
#else
// the gpu ones in sdl's order (metal first on a mac, then direct3d, opengl, vulkan as built in),
// then software unless a gpu was asked for. a gl that runs on the cpu is no gpu
bool Video::createRenderer() {
    std::vector<std::string> names;
    if (gChoice != "software") {
        const char* hint = SDL_GetHint(SDL_HINT_RENDER_DRIVER);
        if (hint && *hint) names.push_back(hint);
        // sdl's gpu renderer first (metal on a mac): the bicubic filters are a shader there
        for (int i = 0; i < SDL_GetNumRenderDrivers(); i++)
            if (!std::strcmp(SDL_GetRenderDriver(i), "gpu")) names.push_back("gpu");
        for (int i = 0; i < SDL_GetNumRenderDrivers(); i++)
            if (std::strcmp(SDL_GetRenderDriver(i), SDL_SOFTWARE_RENDERER) && std::strcmp(SDL_GetRenderDriver(i), "gpu"))
                names.push_back(SDL_GetRenderDriver(i));
    }
    if (gChoice != "gpu") names.push_back(SDL_SOFTWARE_RENDERER);
    for (const std::string& name : names) {
        ren_ = SDL_CreateRenderer(win_, name.c_str());
        if (!ren_) continue;
        if (name.rfind("opengl", 0) == 0 && gChoice != "gpu") {
            using GetString = const unsigned char*(SDLCALL*)(unsigned int);
            auto get = (GetString)SDL_GL_GetProcAddress("glGetString");
            const unsigned kGlRenderer = 0x1F01;
            if (get && softwareGLRenderer((const char*)get(kGlRenderer))) {
                destroyRenderer();
                continue;
            }
        }
        tex_ = SDL_CreateTexture(ren_, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, w_, h_);
        texHeld_ = false;
        if (!tex_) {
            destroyRenderer();
            continue;
        }
        SDL_SetRenderVSync(ren_, 1);
        gRenderersMade++;
        driver_ = name;
        if (name == "gpu") createBicubic();
        setFilter(filter_);
        return true;
    }
    std::fprintf(stderr, "video: no renderer: %s\n", SDL_GetError());
    return false;
}

// the filters, one kernel with mitchell-netravali's b and c (b < 0: bilinear, one linear fetch): the
// 4x4 texels' weights, each axis's over their sum, the texels clamped to the edge (the sampler's), the
// output pixel's middle at (x + 0.5) / scale - 0.5 of the texels: what sdl's quad hands over as uv.
// fetched on the sampler's linear filter, 4 for b-spline and 9 for mitchell and catmull-rom (axisTaps).
// the blend is put on the 565 levels and widened as a frame dump, the same as web/present.js's
static const char kBicubicMsl[] = R"(#include <metal_stdlib>
using namespace metal;
struct Ctx { float2 size; float b; float c; };
struct In { float4 color [[user(locn0)]]; float2 uv [[user(locn1)]]; };
struct Out { float4 color [[color(0)]]; };
static float kernelAt(float x, float B, float C) {
    x = abs(x);
    if (B < 0.0) return max(0.0, 1.0 - x);
    if (x < 1.0) return ((12.0 - 9.0 * B - 6.0 * C) * x * x * x + (-18.0 + 12.0 * B + 6.0 * C) * x * x + (6.0 - 2.0 * B)) / 6.0;
    if (x < 2.0) return ((-B - 6.0 * C) * x * x * x + (6.0 * B + 30.0 * C) * x * x + (-12.0 * B - 48.0 * C) * x + (8.0 * B + 24.0 * C)) / 6.0;
    return 0.0;
}
// one axis's taps as linear fetches: where (texel units) and how much. b-spline's four weights are all
// positive, two fetches carry them; mitchell's and catmull-rom's outer two are negative, the middle pair
// is one fetch between its texels and the outer ones their own: three
static int axisTaps(float t, float f, float B, float C, thread float* at, thread float* w) {
    float k[4], sum = 0.0;
    for (int i = 0; i < 4; i++) {
        k[i] = kernelAt(t - float(i - 1), B, C);
        sum += k[i];
    }
    for (int i = 0; i < 4; i++) k[i] /= sum;
    if (k[0] >= 0.0 && k[3] >= 0.0) {
        w[0] = k[0] + k[1], at[0] = f - 1.0 + k[1] / max(w[0], 1e-6);
        w[1] = k[2] + k[3], at[1] = f + 1.0 + k[3] / max(w[1], 1e-6);
        return 2;
    }
    w[0] = k[0], at[0] = f - 1.0;
    w[1] = k[1] + k[2], at[1] = f + k[2] / w[1];
    w[2] = k[3], at[2] = f + 2.0;
    return 3;
}
fragment Out main0(In in [[stage_in]], constant Ctx& u [[buffer(0)]], texture2d<float> tex [[texture(0)]], sampler smp [[sampler(0)]]) {
    float3 c;
    if (u.b < 0.0) {
        c = tex.sample(smp, in.uv).rgb;
    } else {
        float2 p = in.uv * u.size - 0.5;
        float2 f = floor(p), t = p - f;
        float ax[3], wx[3], ay[3], wy[3];
        int nx = axisTaps(t.x, f.x, u.b, u.c, ax, wx), ny = axisTaps(t.y, f.y, u.b, u.c, ay, wy);
        c = float3(0.0);
        for (int j = 0; j < ny; j++)
            for (int i = 0; i < nx; i++) c += wx[i] * wy[j] * tex.sample(smp, (float2(ax[i], ay[j]) + 0.5) / u.size).rgb;
    }
    c = clamp(c, 0.0, 1.0);
    float3 n = floor(c * float3(31.0, 63.0, 31.0) + 0.5);
    c = float3(n.r * 8.0 + floor(n.r / 4.0), n.g * 4.0 + floor(n.g / 16.0), n.b * 8.0 + floor(n.b / 4.0)) / 255.0;
    Out o;
    o.color = float4(c, 1.0) * in.color;
    return o;
}
)";

void Video::createBicubic() {
    SDL_GPUDevice* dev = SDL_GetGPURendererDevice(ren_);
    if (!dev || !(SDL_GetGPUShaderFormats(dev) & SDL_GPU_SHADERFORMAT_MSL)) return;
    SDL_GPUShaderCreateInfo info{};
    info.code = (const Uint8*)kBicubicMsl;
    info.code_size = sizeof kBicubicMsl - 1;
    info.entrypoint = "main0";
    info.format = SDL_GPU_SHADERFORMAT_MSL;
    info.stage = SDL_GPU_SHADERSTAGE_FRAGMENT;
    info.num_samplers = 1;
    info.num_uniform_buffers = 1;
    bicubicShader_ = SDL_CreateGPUShader(dev, &info);
    if (!bicubicShader_) {
        std::fprintf(stderr, "video: no bicubic shader, bilinear instead: %s\n", SDL_GetError());
        return;
    }
    SDL_GPURenderStateCreateInfo state{};
    state.fragment_shader = bicubicShader_;
    bicubic_ = SDL_CreateGPURenderState(ren_, &state);
    if (!bicubic_) std::fprintf(stderr, "video: no bicubic render state, bilinear instead: %s\n", SDL_GetError());
}

bool Video::bicubicOn() const { return bicubic_ != nullptr; }

void Video::destroyRenderer() {
    if (bicubic_) SDL_DestroyGPURenderState(bicubic_);
    if (bicubicShader_) SDL_ReleaseGPUShader(SDL_GetGPURendererDevice(ren_), bicubicShader_);
    bicubic_ = nullptr;
    bicubicShader_ = nullptr;
    if (scaled_) SDL_DestroyTexture(scaled_);
    scaled_ = nullptr;
    if (tex_) SDL_DestroyTexture(tex_);
    if (ren_) SDL_DestroyRenderer(ren_);
    tex_ = nullptr;
    ren_ = nullptr;
}
#endif

// a driver's device can go away (d3d, vulkan): reset wants new textures, lost a new renderer. the
// picture is gone from the window when it is covered up or moved, on some systems
bool SDLCALL Video::onEvent(void* self, SDL_Event* ev) {
    Video* v = (Video*)self;
    if (gTrace && ev->type >= SDL_EVENT_WINDOW_FIRST && ev->type <= SDL_EVENT_WINDOW_LAST && ev->type != SDL_EVENT_WINDOW_EXPOSED)
        std::fprintf(stderr, "video: event 0x%x window %u %d %d\n", (unsigned)ev->type, ev->window.windowID, ev->window.data1, ev->window.data2);
    switch (ev->type) {
    case SDL_EVENT_RENDER_DEVICE_LOST: v->deviceLost_ = true; break;
    case SDL_EVENT_RENDER_DEVICE_RESET: v->textureLost_ = true; break;
    case SDL_EVENT_WINDOW_EXPOSED:
    case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
    case SDL_EVENT_WINDOW_RESTORED: v->shownValid_ = false; break;
#ifndef __EMSCRIPTEN__
    case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED: v->scaleChanged_ = true; break;
    // however it went (F11, the window's own button): kept for the next start, the size never is
    case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
    case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN: {
        bool on = ev->type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN;
        v->fullscreen_ = on;
        if (settings().fullscreen != on) {
            settings().fullscreen = on;
            saveSettings();
        }
        break;
    }
    case SDL_EVENT_WINDOW_RESIZED:
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        v->shownValid_ = false;
        if (v->last_ && !v->presenting_) v->present(*v->last_, v->lastOverlay_);
        break;
#endif
    default: break;
    }
    return true;
}

void Video::close() {
    if (win_) traceWindow("closed");
    if (win_) SDL_RemoveEventWatch(onEvent, this);
    destroyRenderer();
    if (win_) SDL_DestroyWindow(win_);
    win_ = nullptr;
}

bool Video::outputSize(int& pw, int& ph) const {
#ifdef __EMSCRIPTEN__
    return win_ && SDL_GetWindowSizeInPixels(win_, &pw, &ph) && pw > 0 && ph > 0;
#else
    return ren_ && SDL_GetRenderOutputSize(ren_, &pw, &ph) && pw > 0 && ph > 0;
#endif
}

// physical pixels, by the scaling setting (pictureRect). the picture may reach the screen's edges;
// the notch and the home bar may lie over it
void Video::updatePresentation() {
#ifdef __EMSCRIPTEN__
    // measured again every frame: ios gives stale sizes for a while after a cold start or a
    // rotation and does not always say when they change
    EM_ASM({ if (Module.measure) Module.measure(); });
    int vw = EM_ASM_INT({ return Module.viewW | 0; }), vh = EM_ASM_INT({ return Module.viewH | 0; });
    int cw = 0, ch = 0;
    SDL_GetWindowSize(win_, &cw, &ch);
    if (vw > 0 && vh > 0 && (vw != cw || vh != ch)) SDL_SetWindowSize(win_, vw, vh);
#else
    // onto a display of another scale: a window still at its default size takes that display's
    if (scaleChanged_) {
        scaleChanged_ = false;
        int cw = 0, ch = 0, nw = openW_, nh = openH_;
        if (!fullscreen_ && SDL_GetWindowSize(win_, &cw, &ch) && cw == defaultW_ && ch == defaultH_) {
            defaultWindowSize(SDL_GetDisplayForWindow(win_), nw, nh);
            SDL_SetWindowMinimumSize(win_, SDL_min(openW_, nw), SDL_min(openH_, nh));
            if (nw != cw || nh != ch) SDL_SetWindowSize(win_, nw, nh);
            defaultW_ = nw, defaultH_ = nh;
        }
    }
#endif
    int pw = 0, ph = 0;
    if (!outputSize(pw, ph)) return;
    if (pw == outW_ && ph == outH_) return;
    shownValid_ = false;  // a resized canvas starts out blank
    outW_ = pw;
    outH_ = ph;
    dst_ = pictureRect(pw, ph, w_, h_, scaling_);
#ifdef __EMSCRIPTEN__
    // for the page's diagnostics panel; and the picture's own size (a race's two games side by side are twice the
    // game's width: web/joystick.js mapper)
    EM_ASM({
        var p = Module.picture = [];
        p.push($0); p.push($1); p.push($2); p.push($3); p.push($4); p.push($5);
        Module.pictureSize = Array.of($6, $7);
    }, dst_.x, dst_.y, dst_.w, dst_.h, pw, ph, w_, h_);
#endif
}

bool isFullscreenKey(SDL_Keycode key, SDL_Keymod mod) {
    if (key == SDLK_F11) return true;
    return (key == SDLK_RETURN || key == SDLK_KP_ENTER) && (mod & (SDL_KMOD_ALT | SDL_KMOD_GUI));
}

int windowScaleFor(float displayScale, float density, int usableW, int usableH, int w, int h) {
    if (density <= 0) density = 1;
    // only a whole scale (2x, 3x, ...) scales the window; 110%, 150%, 160% stay at 1, the picture one
    // pixel of the screen for each of the game's, nothing resampled
    float whole = SDL_roundf(displayScale);
    int s = whole >= 1 && SDL_fabsf(displayScale - whole) < 0.01f ? (int)whole : 1;
    while (s > 1 && (w * s / density > usableW || h * s / density > usableH)) s--;
    return s;
}

#ifndef __EMSCRIPTEN__
void Video::defaultWindowSize(SDL_DisplayID d, int& ww, int& wh) const {
    const SDL_DisplayMode* dm = SDL_GetDesktopDisplayMode(d);
    float density = dm && dm->pixel_density > 0 ? dm->pixel_density : 1;
    float content = SDL_GetDisplayContentScale(d);
    SDL_Rect r{};
    int uw = INT32_MAX, uh = INT32_MAX;
    if (SDL_GetDisplayUsableBounds(d, &r) && r.w > 0 && r.h > 0) uw = r.w, uh = r.h;
    windowSizeFor(density * (content > 0 ? content : 1), density, uw, uh, openW_, openH_, ww, wh);
}
#endif

void windowSizeFor(float displayScale, float density, int usableW, int usableH, int w, int h, int& ww, int& wh) {
    if (density <= 0) density = 1;
    int s = windowScaleFor(displayScale, density, usableW, usableH, w, h);
    ww = (int)SDL_lroundf(w * s / density);
    wh = (int)SDL_lroundf(h * s / density);
}

bool touchScreen() {
#ifdef __EMSCRIPTEN__
    // as the on screen controls find one (web/joystick.js)
    return EM_ASM_INT({ return Module.touchScreen && Module.touchScreen() ? 1 : 0; }) != 0;
#else
    return false;
#endif
}

// a setting never chosen (-1) is fit everywhere (integer on a desktop and fit on a touch screen
// before); a chosen one stays
Scaling scalingFor(int setting) {
    if (setting >= 0 && setting <= 2) return (Scaling)setting;
    return Scaling::Fit;
}

// centred in the output. integer: the largest whole multiple that fits; an output smaller than the
// picture has none, so it falls back to fit. fit: the largest scale that keeps the shape, fractional
// too. stretch: the whole output, the shape not kept
SDL_FRect pictureRect(int pw, int ph, int w, int h, Scaling mode) {
    if (mode == Scaling::Stretch) return SDL_FRect{0, 0, (float)pw, (float)ph};
    float scale = SDL_min((float)pw / w, (float)ph / h);
    int whole = SDL_min(pw / w, ph / h);
    if (mode == Scaling::Integer && whole >= 1) scale = (float)whole;
    float dw = SDL_roundf(w * scale), dh = SDL_roundf(h * scale);
    return SDL_FRect{SDL_floorf((pw - dw) / 2), SDL_floorf((ph - dh) / 2), dw, dh};
}

bool windowToPicture(float wx, float wy, int ww, int wh, int pw, int ph, int w, int h, Scaling mode, int& gx, int& gy) {
    SDL_FRect dst = pictureRect(pw, ph, w, h, mode);
    float x = wx * pw / ww, y = wy * ph / wh;
    gx = (int)SDL_floorf((x - dst.x) * w / dst.w);
    gy = (int)SDL_floorf((y - dst.y) * h / dst.h);
    return gx >= 0 && gy >= 0 && gx < w && gy < h;
}

// rows are compared whole, a changed one narrowed down to what changed in it. rows close to each
// other go into one band: a band is one upload, and a few clean rows cost less than another
size_t diffPicture(std::vector<uint16_t>& shown, const uint16_t* px, int w, int h, bool all, DirtyBand* bands, size_t maxBands) {
    const size_t n = (size_t)w * h;
    if (shown.size() != n) {
        shown.assign(n, 0);
        all = true;
    }
    const int kGapRows = 16;
    size_t count = 0;
    int lastRow = -1 - kGapRows;
    int x0 = 0, x1 = 0, top = 0;
    for (int y = 0; y < h; y++) {
        const uint16_t* a = px + (size_t)y * w;
        uint16_t* b = shown.data() + (size_t)y * w;
        int left = 0, right = w;
        if (!all) {
            if (!std::memcmp(a, b, (size_t)w * 2)) continue;
            while (a[left] == b[left]) left++;
            while (a[right - 1] == b[right - 1]) right--;
        }
        std::memcpy(b + left, a + left, (size_t)(right - left) * 2);
        // a new band while there is room and the last one ended far enough up
        if (count == 0 || (y - lastRow > kGapRows && count < maxBands)) {
            count++;
            top = y;
            x0 = left;
            x1 = right;
        } else {
            x0 = SDL_min(x0, left);
            x1 = SDL_max(x1, right);
        }
        bands[count - 1] = DirtyBand{x0, top, x1 - x0, y - top + 1};
        lastRow = y;
    }
    return count;
}

static const bool gPerf = std::getenv("BLOOMOO_PERF") != nullptr;
static double perfNow() { return (double)SDL_GetTicksNS() / 1e6; }

void Video::reportPerf() {
    if (++perfPresents_ < 300) return;
    std::fprintf(stderr, "perf: present %s at %.0f hz: %d drawn of %d, %.1f%% of the rows, per present diff %.3f ms upload %.3f ms draw %.3f ms\n",
                 driver_.c_str(), 1e9 / (double)refreshNs_, perfDrawn_, perfPresents_, perfRows_ * 100.0 / (perfPresents_ * (double)h_),
                 perfDiff_ / perfPresents_, perfUpload_ / perfPresents_, perfDraw_ / perfPresents_);
    perfDiff_ = perfUpload_ = perfDraw_ = 0;
    perfPresents_ = perfDrawn_ = 0;
    perfRows_ = 0;
}

// the main loop takes its pace from the present (vsync): one with nothing to draw waits the same
void Video::waitForRefresh() {
#ifndef __EMSCRIPTEN__
    uint64_t now = SDL_GetTicksNS();
    if (now < nextRefreshNs_) SDL_DelayNS(nextRefreshNs_ - now);
    nextRefreshNs_ = SDL_max(nextRefreshNs_ + refreshNs_, now);
#endif
}

void Video::redrawPicture() {
#ifdef __EMSCRIPTEN__
    EM_ASM({ Module.present.draw($0, $1, $2, $3, $4, $5); }, (int)dst_.x, (int)dst_.y, (int)dst_.w, (int)dst_.h, outW_, outH_);
#else
    const SDL_Texture* from = tex_;
    int dw = (int)dst_.w, dh = (int)dst_.h;
    // with the filter shader (sdl's gpu renderer) every filter but nearest is the one draw that scales,
    // the blend put on the 565 levels in it at 16 bits
    float kb = -1, kc = 0;
    bool shade = bicubicOn() && filter_ != Filter::Nearest;
    if (shade) {
        bicubicBC(filter_, kb, kc);
        struct {
            float w, h, b, c;
        } u{(float)w_, (float)h_, kb, kc};
        SDL_SetGPURenderStateFragmentUniforms(bicubic_, 0, &u, sizeof u);
    }
    // without it, bilinear at 16 bits: scaled into a 565 picture first, which puts the blend back on the
    // game's levels; a gpu that has no such target shows the full colour blend
    if (!shade && smooth() && dw > 0 && dh > 0) {
        float tw = 0, th = 0;
        if (scaled_ && (!SDL_GetTextureSize(scaled_, &tw, &th) || (int)tw != dw || (int)th != dh)) {
            SDL_DestroyTexture(scaled_);
            scaled_ = nullptr;
        }
        if (!scaled_) scaled_ = SDL_CreateTexture(ren_, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_TARGET, dw, dh);
        if (scaled_ && SDL_SetRenderTarget(ren_, scaled_)) {
            SDL_SetTextureScaleMode(scaled_, SDL_SCALEMODE_NEAREST);
            SDL_RenderTexture(ren_, tex_, nullptr, nullptr);
            SDL_SetRenderTarget(ren_, nullptr);
            from = scaled_;
        }
    }
    SDL_SetRenderDrawColor(ren_, 0, 0, 0, 255);
    SDL_RenderClear(ren_);
    if (shade) SDL_SetGPURenderState(ren_, bicubic_);
    SDL_RenderTexture(ren_, (SDL_Texture*)from, nullptr, &dst_);
    if (shade) SDL_SetGPURenderState(ren_, nullptr);
#endif
}

// BLOOMOO_PRESENTTRACE (checks, tests/shell/loadflash_test.sh): a line per picture that goes to the window, the
// game's picture drawn again or the window cleared, with the mean brightness of what it shows (0 to 255)
[[maybe_unused]] static void tracePresented(const char* what, const std::vector<uint16_t>* px) {
    static const bool on = std::getenv("BLOOMOO_PRESENTTRACE") != nullptr;
    if (!on) return;
    uint64_t sum = 0, n = 0;
    if (px)
        for (size_t i = 0; i < px->size(); i += 7, n++) {
            const uint16_t p = (*px)[i];
            sum += ((p >> 11) * 255 / 31 * 299 + ((p >> 5) & 63) * 255 / 63 * 587 + (p & 31) * 255 / 31 * 114) / 1000;
        }
    std::fprintf(stderr, "video: presented %s luma %d\n", what, n ? (int)(sum / n) : 0);
}

void Video::resizePicture(int w, int h) {
    w_ = w, h_ = h;
    // placed again and drawn whole at the next present (the bars cleared with it)
    outW_ = outH_ = 0;
    shownValid_ = false;
    shown_.clear();
#ifdef __EMSCRIPTEN__
    if (win_) EM_ASM({ if (Module.present && Module.present.resize) Module.present.resize($0, $1); }, w, h);
#else
    if (!ren_) return;
    if (tex_) SDL_DestroyTexture(tex_);
    tex_ = SDL_CreateTexture(ren_, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, w_, h_);
    texHeld_ = false;
    if (!tex_) {
        deviceLost_ = true;
        return;
    }
    setFilter(filter_);
#endif
    std::fprintf(stderr, "video: the picture %dx%d\n", w, h);
}

void Video::present(const gfx::Surface& s, const gfx::Surface* overlay) {
    struct Busy {
        bool& b;
        explicit Busy(bool& f) : b(f) { b = true; }
        ~Busy() { b = false; }
    } busy(presenting_);
    last_ = &s;
    lastOverlay_ = overlay;
    {
        // a picture of another size: the texture follows it (a race's two games side by side, and back)
        const gfx::Surface& in = overlay ? *overlay : s;
        if (in.w > 0 && in.h > 0 && in.px.size() == (size_t)in.w * in.h && (in.w != w_ || in.h != h_)) resizePicture(in.w, in.h);
    }
#ifndef __EMSCRIPTEN__
    if (deviceLost_) {
        deviceLost_ = textureLost_ = false;
        destroyRenderer();
        // the next present tries again when nothing can be had right now
        if (!createRenderer()) deviceLost_ = true;
        else std::fprintf(stderr, "video: renderer %s after a lost device\n", driver_.c_str());
        shownValid_ = false;
        outW_ = outH_ = 0;
    }
    if (!ren_) return;
    if (textureLost_) {
        textureLost_ = false;
        SDL_DestroyTexture(tex_);
        tex_ = SDL_CreateTexture(ren_, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, w_, h_);
        texHeld_ = false;
        if (!tex_) {
            deviceLost_ = true;
            return;
        }
        setFilter(filter_);
    }
#else
    if (!win_) return;
    if (EM_ASM_INT({ return Module.present.takeRedraw(); })) shownValid_ = false;
#endif
    updatePresentation();
    const gfx::Surface& src = overlay ? *overlay : s;
    const bool fits = src.w == w_ && src.h == h_;
    double t0 = gPerf ? perfNow() : 0;
    const size_t kMaxBands = 4;
    DirtyBand bands[kMaxBands];
    size_t n = fits ? diffPicture(shown_, src.px.data(), w_, h_, !shownValid_, bands, kMaxBands) : 0;
    double t1 = gPerf ? perfNow() : 0;
    if (gPerf) perfDiff_ += t1 - t0;
    // most refreshes bring no new picture (a 4 ms pass grid, animations at a few frames a second),
    // and an undrawn frame costs no upload or compositing. once a second it is drawn anyway,
    // should the browser or the window system have dropped the contents
    if (n == 0 && shownValid_ && ++sameFrames_ < 60) {
        waitForRefresh();
        if (gPerf) reportPerf();
        return;
    }
    sameFrames_ = 0;
    shownValid_ = true;
#ifdef __EMSCRIPTEN__
    if (n > 0) {
        // the view is made here: a growing memory can leave older ones behind
        EM_ASM({ Module.presentPixels = new Uint16Array(wasmMemory.buffer, $0, $1); }, src.px.data(), (int)src.px.size());
        for (size_t i = 0; i < n; i++)
            EM_ASM({ Module.present.upload(Module.presentPixels, $0, $1, $2, $3); }, bands[i].x, bands[i].y, bands[i].w, bands[i].h);
    }
#else
    for (size_t i = 0; i < n; i++) {
        const DirtyBand& b = bands[i];
        SDL_Rect r{b.x, b.y, b.w, b.h};
        SDL_UpdateTexture(tex_, &r, src.px.data() + (size_t)b.y * w_ + b.x, w_ * 2);
    }
    if (n > 0) texHeld_ = true;
#endif
    double t2 = gPerf ? perfNow() : 0;
    redrawPicture();
#ifndef __EMSCRIPTEN__
    // BLOOMOO_PRESENTSHOTS=DIR (checks): every picture that really goes to the window, numbered, the frames
    // around a switch of games one by one (tests/shell/launcher_frames_test.sh)
    static const char* shots = std::getenv("BLOOMOO_PRESENTSHOTS");
    if (shots && n > 0) {
        static int shot = 0;
        std::string png = formats::encodePng(src.w, src.h, formats::toRgba(src.px, {}));
        std::string file = std::string(shots) + "/" + std::to_string(shot++) + ".png";
        if (FILE* f = openHostFile(file, "wb")) {
            std::fwrite(png.data(), 1, png.size(), f);
            std::fclose(f);
        }
    }
    SDL_RenderPresent(ren_);
    tracePresented("picture", &shown_);
    // the refresh rate of the screen the window is on now. a driver with a free drawable does not
    // block, and after an undrawn frame it often has one: that would be two frames in one refresh
    if (const SDL_DisplayMode* dm = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(win_)))
        if (dm->refresh_rate > 1) refreshNs_ = (uint64_t)(1e9 / dm->refresh_rate);
    waitForRefresh();
#endif
    if (gPerf) {
        double t3 = perfNow();
        perfUpload_ += t2 - t1;
        perfDraw_ += t3 - t2;
        perfDrawn_++;
        for (size_t i = 0; i < n; i++) perfRows_ += bands[i].h;
        reportPerf();
    }
}

void Video::presentHeld() {
#ifndef __EMSCRIPTEN__
    if (ren_ && !deviceLost_ && !textureLost_) {
        updatePresentation();
        // the last picture again while the texture has it, though the window wants it drawn anew (a filter or
        // scaling set, as a game that starts again in the window does, the window exposed): cleared, the window
        // showed one black frame between a state's loading picture and the started game's first
        // (when that game's first frame had no picture)
        const bool again = shownValid_ || texHeld_;
        if (again) redrawPicture();
        else {
            SDL_SetRenderDrawColor(ren_, 0, 0, 0, 255);
            SDL_RenderClear(ren_);
        }
        SDL_RenderPresent(ren_);
        tracePresented(again ? "held" : "cleared", again ? &shown_ : nullptr);
    }
    waitForRefresh();
#endif
}

bool Video::readBack(std::vector<uint8_t>& rgba, int& pw, int& ph) {
#ifdef __EMSCRIPTEN__
    (void)rgba, (void)pw, (void)ph;
    return false;
#else
    if (!ren_ || !outputSize(pw, ph)) return false;
    redrawPicture();
    SDL_Surface* got = SDL_RenderReadPixels(ren_, nullptr);
    if (!got) return false;
    SDL_Surface* conv = SDL_ConvertSurface(got, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(got);
    if (!conv) return false;
    pw = conv->w;
    ph = conv->h;
    rgba.resize((size_t)pw * ph * 4);
    for (int y = 0; y < ph; y++)
        std::memcpy(rgba.data() + (size_t)y * pw * 4, (const uint8_t*)conv->pixels + (size_t)y * conv->pitch, (size_t)pw * 4);
    SDL_DestroySurface(conv);
    return true;
#endif
}

void Video::setFullscreen(bool on) {
#ifdef __EMSCRIPTEN__
    // browsers only allow fullscreen from inside an input handler: the page asks for it on
    // the next touchend / keydown / mouseup (see web/index.html)
    if (on) EM_ASM({ if (!document.fullscreenElement) Module.wantFullscreen = 1; });
    else EM_ASM({ if (document.fullscreenElement) document.exitFullscreen(); });
    fullscreen_ = on;
#else
    if (!win_ || on == fullscreen_) return;
    fullscreen_ = on;
    SDL_SetWindowFullscreen(win_, on);
#endif
}

void Video::toggleFullscreen() { setFullscreen(!fullscreen_); }

bool Video::fullscreenNow() const {
#ifdef __EMSCRIPTEN__
    return EM_ASM_INT({ return document.fullscreenElement || document.webkitFullscreenElement ? 1 : 0; }) != 0;
#else
    return fullscreen_;
#endif
}

// the picture where it is now, not where the last frame put it: a cold start's long first
// load queues up input before anything was drawn at the window's real size
void Video::setFilter(Filter f) {
    filter_ = f;
#ifdef __EMSCRIPTEN__
    EM_ASM({ if (Module.present && Module.present.filter) Module.present.filter($0); }, (int)f);
#else
    // the filter shader fetches on the sampler's linear filter too
    if (tex_) SDL_SetTextureScaleMode(tex_, f == Filter::Nearest ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
#endif
    shownValid_ = false;
}

const char* filterName(Filter f) {
    static const char* names[] = {"nearest", "bilinear", "mitchell", "b-spline", "catmull-rom"};
    int i = (int)f;
    return i >= 0 && i < 5 ? names[i] : names[0];
}

bool bicubicBC(Filter f, float& b, float& c) {
    switch (f) {
    case Filter::Mitchell: b = 1.0f / 3, c = 1.0f / 3; return true;
    case Filter::BSpline: b = 1, c = 0; return true;
    case Filter::CatmullRom: b = 0, c = 0.5f; return true;
    default: return false;
    }
}

void Video::setScaling(Scaling s) {
    if (s == scaling_) return;
    scaling_ = s;
    // placed again at the next present, the bars cleared with it
    outW_ = outH_ = 0;
    shownValid_ = false;
}

bool Video::toGame(float wx, float wy, int& gx, int& gy) const {
    int pw = 0, ph = 0, ww = 0, wh = 0;
    if (!win_ || w_ <= 0 || h_ <= 0 || !outputSize(pw, ph) || !SDL_GetWindowSize(win_, &ww, &wh) || ww <= 0 || wh <= 0) return false;
    return windowToPicture(wx, wy, ww, wh, pw, ph, w_, h_, scaling_, gx, gy);
}

bool Video::moveToGame(float dx, float dy, float& gdx, float& gdy) const {
    if (!win_) return false;
    int pw = 0, ph = 0, ww = 0, wh = 0;
    if (!outputSize(pw, ph) || !SDL_GetWindowSize(win_, &ww, &wh) || ww <= 0 || wh <= 0 || w_ <= 0 || h_ <= 0) return false;
    SDL_FRect dst = pictureRect(pw, ph, w_, h_, scaling_);
    if (dst.w <= 0 || dst.h <= 0) return false;
    gdx = dx * pw / ww * w_ / dst.w;
    gdy = dy * ph / wh * h_ / dst.h;
    return true;
}

bool Video::toWindow(int gx, int gy, float& wx, float& wy) const {
    if (!win_) return false;
    SDL_FRect dst = dst_;
    int pw = 0, ph = 0, ww = 0, wh = 0;
    if (outputSize(pw, ph)) dst = pictureRect(pw, ph, w_, h_, scaling_);
    if (dst.w <= 0 || dst.h <= 0 || w_ <= 0 || h_ <= 0 || !SDL_GetWindowSize(win_, &ww, &wh) || pw <= 0 || ph <= 0) return false;
    pictureToWindow(gx, gy, ww, wh, pw, ph, w_, h_, scaling_, wx, wy);
    return true;
}

void pictureToWindow(int gx, int gy, int ww, int wh, int pw, int ph, int w, int h, Scaling mode, float& wx, float& wy) {
    SDL_FRect dst = pictureRect(pw, ph, w, h, mode);
    wx = (dst.x + (gx + 0.5f) * dst.w / w) * ww / pw;
    wy = (dst.y + (gy + 0.5f) * dst.h / h) * wh / ph;
}

}
