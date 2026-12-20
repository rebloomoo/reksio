// the presentation layer: what changed goes up, and what the output shows is the screen
#include "doctest.h"

#include "formats/png.h"
#include "platform/video.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

using bloomoo::platform::diffPicture;
using bloomoo::platform::DirtyBand;
using bloomoo::platform::Video;

namespace {

struct Picture {
    int w, h;
    std::vector<uint16_t> px;
    Picture(int w_, int h_) : w(w_), h(h_), px((size_t)w_ * h_, 0) {}
    uint16_t& at(int x, int y) { return px[(size_t)y * w + x]; }
};

// the bands cover every change and shown ends up the same as the picture
void checkBands(std::vector<uint16_t> shown, const Picture& p, size_t maxBands) {
    std::vector<uint16_t> before = shown;
    std::vector<DirtyBand> bands(maxBands);
    size_t n = diffPicture(shown, p.px.data(), p.w, p.h, false, bands.data(), maxBands);
    CHECK(shown == p.px);
    CHECK(n <= maxBands);
    // the old picture with only the bands put on it is the new one
    for (size_t i = 0; i < n; i++)
        for (int y = bands[i].y; y < bands[i].y + bands[i].h; y++)
            for (int x = bands[i].x; x < bands[i].x + bands[i].w; x++) before[(size_t)y * p.w + x] = p.px[(size_t)y * p.w + x];
    CHECK(before == p.px);
}

}  // namespace

TEST_CASE("present: an unchanged picture has no dirty band") {
    Picture p(64, 48);
    std::vector<uint16_t> shown = p.px;
    DirtyBand b[4];
    CHECK(diffPicture(shown, p.px.data(), p.w, p.h, false, b, 4) == 0);
}

TEST_CASE("present: all and a new size send the whole picture") {
    Picture p(64, 48);
    std::vector<uint16_t> shown = p.px;
    DirtyBand b[4];
    REQUIRE(diffPicture(shown, p.px.data(), p.w, p.h, true, b, 4) == 1);
    CHECK((b[0].x == 0 && b[0].y == 0 && b[0].w == 64 && b[0].h == 48));
    shown.clear();
    REQUIRE(diffPicture(shown, p.px.data(), p.w, p.h, false, b, 4) == 1);
    CHECK((b[0].w == 64 && b[0].h == 48));
}

TEST_CASE("present: a changed spot is a small band, far apart ones are several") {
    Picture p(64, 48);
    std::vector<uint16_t> shown = p.px;
    p.at(10, 5) = 0xffff;
    p.at(20, 6) = 0x1234;
    DirtyBand b[4];
    std::vector<uint16_t> s = shown;
    REQUIRE(diffPicture(s, p.px.data(), p.w, p.h, false, b, 4) == 1);
    CHECK((b[0].x == 10 && b[0].y == 5 && b[0].w == 11 && b[0].h == 2));
    p.at(0, 40) = 1;
    s = shown;
    REQUIRE(diffPicture(s, p.px.data(), p.w, p.h, false, b, 4) == 2);
    CHECK((b[1].x == 0 && b[1].y == 40 && b[1].w == 1 && b[1].h == 1));
}

TEST_CASE("present: random changes are all covered, however few bands there may be") {
    uint32_t r = 12345;
    auto next = [&] { return r = r * 1664525u + 1013904223u, r >> 8; };
    for (int round = 0; round < 200; round++) {
        Picture p(37, 200);
        for (auto& v : p.px) v = (uint16_t)next();
        std::vector<uint16_t> shown = p.px;
        int changes = (int)(next() % 40);
        for (int i = 0; i < changes; i++) p.at((int)(next() % 37), (int)(next() % 200)) ^= 0x0801;
        checkBands(shown, p, 1 + round % 4);
    }
}

TEST_CASE("present: a gl on the cpu is not a gpu") {
    using bloomoo::platform::softwareGLRenderer;
    CHECK(softwareGLRenderer("llvmpipe (LLVM 15.0.7, 256 bits)"));
    CHECK(softwareGLRenderer("Apple Software Renderer"));
    CHECK(softwareGLRenderer("GDI Generic"));
    CHECK(!softwareGLRenderer("Apple M1 Pro"));
    CHECK(!softwareGLRenderer("NVIDIA GeForce RTX 3080/PCIe/SSE2"));
    CHECK(!softwareGLRenderer(nullptr));
}

namespace {

// the bytes a frame dump has for a 565 value
void expand(uint16_t v, int& r, int& g, int& b) {
    int r5 = v >> 11 & 31, g6 = v >> 5 & 63, b5 = v & 31;
    r = r5 << 3 | r5 >> 2;
    g = g6 << 2 | g6 >> 4;
    b = b5 << 3 | b5 >> 2;
}

// the output's pixel at the middle of every game pixel; levels: how far off a byte may be
void checkOutput(Video& v, const bloomoo::gfx::Surface& s, int levels) {
    std::vector<uint8_t> rgba;
    int pw = 0, ph = 0;
    REQUIRE(v.readBack(rgba, pw, ph));
    SDL_FRect d = v.pictureOnOutput();
    REQUIRE(d.w > 0);
    int bad = 0;
    for (int y = 0; y < s.h; y++)
        for (int x = 0; x < s.w; x++) {
            int ox = (int)(d.x + (x + 0.5f) * d.w / s.w), oy = (int)(d.y + (y + 0.5f) * d.h / s.h);
            const uint8_t* o = &rgba[((size_t)oy * pw + ox) * 4];
            int r, g, b;
            expand(s.px[(size_t)y * s.w + x], r, g, b);
            if (std::abs(o[0] - r) > levels || std::abs(o[1] - g) > levels || std::abs(o[2] - b) > levels) bad++;
        }
    CHECK(bad == 0);
}

void playFrames(Video& v, int levels) {
    bloomoo::gfx::Surface s;
    s.w = 160;
    s.h = 120;
    s.px.resize((size_t)s.w * s.h);
    uint32_t r = 99;
    auto next = [&] { return r = r * 1664525u + 1013904223u, r >> 8; };
    for (auto& p : s.px) p = (uint16_t)next();
    v.present(s);
    checkOutput(v, s, levels);
    // small changes here and there go up as parts; the texture keeps up with them
    for (int f = 0; f < 20; f++) {
        for (int i = 0; i < 30; i++) s.px[next() % s.px.size()] = (uint16_t)next();
        v.present(s);
        checkOutput(v, s, levels);
    }
    v.present(s);  // no change
    checkOutput(v, s, levels);
    v.invalidate();
    v.present(s);
    checkOutput(v, s, levels);
}

}  // namespace

TEST_CASE("present: software draws the screen's own bytes through dirty uploads") {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    REQUIRE(SDL_Init(SDL_INIT_VIDEO));
    {
        bloomoo::platform::setRendererChoice("software");
        Video v;
        REQUIRE(v.open(160, 120, "test", true));
        CHECK(v.rendererName() == "software");
        playFrames(v, 0);
    }
    SDL_Quit();
    SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
    bloomoo::platform::setRendererChoice("auto");
}

TEST_CASE("present: no gpu falls back to software, unless a gpu was asked for") {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    REQUIRE(SDL_Init(SDL_INIT_VIDEO));
    {
        bloomoo::platform::setRendererChoice("auto");
        Video v;
        REQUIRE(v.open(160, 120, "test", true));
        CHECK(v.rendererName() == "software");
    }
    SDL_Quit();
    SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
    CHECK(!bloomoo::platform::setRendererChoice("nonsense"));
}

#ifdef __APPLE__
// the real thing, in a hidden window; a mac with no window server skips it
TEST_CASE("present: the gpu shows the screen through dirty uploads") {
    if (!SDL_Init(SDL_INIT_VIDEO)) return;
    {
        bloomoo::platform::setRendererChoice("gpu");
        Video v;
        if (v.open(160, 120, "test", true)) {
            MESSAGE("driver ", v.rendererName());
            CHECK(v.rendererName() != "software");
            // the driver's own widening of 5 and 6 bits is up to one level from the dump's
            playFrames(v, 1);
        }
    }
    SDL_Quit();
    bloomoo::platform::setRendererChoice("auto");
}

namespace {

// scale.py's resampling: per axis the kernel's weights at (x + 0.5) / s - 0.5,
// over their sum, the texels clamped to the edge; rounded at the end. b < 0: the triangle (bilinear)
std::vector<uint8_t> scalePy(const std::vector<double>& rgb, int w, int h, int s, double b, double c) {
    auto k = [&](double x) {
        x = std::fabs(x);
        if (b < 0) return std::max(0.0, 1 - x);
        if (x < 1) return ((12 - 9 * b - 6 * c) * x * x * x + (-18 + 12 * b + 6 * c) * x * x + (6 - 2 * b)) / 6;
        if (x < 2) return ((-b - 6 * c) * x * x * x + (6 * b + 30 * c) * x * x + (-12 * b - 48 * c) * x + (8 * b + 24 * c)) / 6;
        return 0.0;
    };
    int r = b < 0 ? 1 : 2;
    auto weights = [&](int n, std::vector<std::vector<std::pair<int, double>>>& m) {
        m.assign((size_t)n * s, {});
        for (int o = 0; o < n * s; o++) {
            double at = (o + 0.5) / s - 0.5, sum = 0;
            int base = (int)std::floor(at);
            for (int t = -r + 1; t <= r; t++) sum += k(at - (base + t));
            for (int t = -r + 1; t <= r; t++) m[(size_t)o].push_back({std::clamp(base + t, 0, n - 1), k(at - (base + t)) / sum});
        }
    };
    std::vector<std::vector<std::pair<int, double>>> my, mx;
    weights(h, my);
    weights(w, mx);
    std::vector<double> rows((size_t)h * s * w * 3, 0.0);
    for (int y = 0; y < h * s; y++)
        for (auto [i, wt] : my[(size_t)y])
            for (int x = 0; x < w * 3; x++) rows[(size_t)y * w * 3 + x] += wt * rgb[(size_t)i * w * 3 + x];
    std::vector<uint8_t> out((size_t)h * s * w * s * 3);
    for (int y = 0; y < h * s; y++)
        for (int x = 0; x < w * s; x++)
            for (int ch = 0; ch < 3; ch++) {
                double v = 0;
                for (auto [j, wt] : mx[(size_t)x]) v += wt * rows[((size_t)y * w + j) * 3 + ch];
                out[((size_t)y * w * s + x) * 3 + ch] = (uint8_t)std::clamp(std::nearbyint(v), 0.0, 255.0);
            }
    return out;
}

}  // namespace

// each aliasing filter against scale.py's 4x of a 200x150 crop of the game's screen (k_<filter>.png).
// its src.png widens the 565 levels as c * 255 / 31, the gpu as the frame dumps do (c << 3 | c >> 2),
// up to one level apart. the blend is put on the 565 levels (the only way there is since the colorspace setting
// went): against scale.py's own sums over the gpu's widening (scalePy) put on the levels the same way, at most a
// level of 5 bits off where a sum sits on a rounding edge, and most pixels the same; against k_*.png on the
// levels too, within a level. the picture filling an 800x600 output exactly. no reference pictures or no gpu
// renderer: skipped
TEST_CASE("present: nearest, bilinear and the bicubics as scale.py has them") {
    std::string dir = std::getenv("BLOOMOO_SCALECMP") ? std::getenv("BLOOMOO_SCALECMP") : BLOOMOO_SCALECMP_DIR;
    SDL_Surface* src = SDL_LoadPNG((dir + "/src.png").c_str());
    if (!src) {
        MESSAGE("no reference pictures in ", dir);
        return;
    }
    SDL_Surface* srcRgb = SDL_ConvertSurface(src, SDL_PIXELFORMAT_RGB24);
    SDL_DestroySurface(src);
    REQUIRE(srcRgb);
    const int X0 = 20, Y0 = 225, CW = 200, CH = 150;
    bloomoo::gfx::Surface s;
    s.w = CW;
    s.h = CH;
    s.px.resize((size_t)CW * CH);
    for (int y = 0; y < CH; y++)
        for (int x = 0; x < CW; x++) {
            const uint8_t* p = (const uint8_t*)srcRgb->pixels + (size_t)(Y0 + y) * srcRgb->pitch + (X0 + x) * 3;
            int r = (p[0] * 31 + 127) / 255, g = (p[1] * 63 + 127) / 255, b = (p[2] * 31 + 127) / 255;
            s.px[(size_t)y * CW + x] = (uint16_t)(r << 11 | g << 5 | b);
        }
    SDL_DestroySurface(srcRgb);
    // the crop as the gpu widens it, for scalePy
    std::vector<double> wide((size_t)CW * CH * 3);
    for (size_t i = 0; i < s.px.size(); i++) {
        int r, g, b;
        expand(s.px[i], r, g, b);
        wide[i * 3] = r, wide[i * 3 + 1] = g, wide[i * 3 + 2] = b;
    }
    const double kernels[5][2] = {{0, 0}, {-1, 0}, {1.0 / 3, 1.0 / 3}, {1, 0}, {0, 0.5}};
    if (!SDL_Init(SDL_INIT_VIDEO)) return;
    {
        bloomoo::platform::setRendererChoice("gpu");
        Video v;
        if (v.open(CW, CH, "test", true)) {
            MESSAGE("driver ", v.rendererName());
            CHECK(v.rendererName() == "gpu");
            float d = SDL_GetWindowPixelDensity(v.window());
            SDL_SetWindowSize(v.window(), (int)(4 * CW / d), (int)(4 * CH / d));
            SDL_SyncWindow(v.window());
            v.setScaling(bloomoo::platform::Scaling::Integer);
            // a full colour value on the 565 levels and widened as the shaders and the frame dumps do
            auto level = [](int c, int bits) {
                const int top = (1 << bits) - 1, n = (int)std::floor(c * top / 255.0 + 0.5);
                return bits == 5 ? n * 8 + n / 4 : n * 4 + n / 16;
            };
            const char* refs[] = {"nearest", "bilinear", "mitchell-netravali", "b-spline", "catmull-rom"};
            for (int f = 0; f < 5; f++) {
                v.setFilter((bloomoo::platform::Filter)f);
                v.present(s);
                std::vector<uint8_t> rgba;
                int pw = 0, ph = 0;
                REQUIRE(v.readBack(rgba, pw, ph));
                REQUIRE(pw == 4 * CW);
                REQUIRE(ph == 4 * CH);
                SDL_Surface* k = SDL_LoadPNG((dir + "/k_" + refs[f] + ".png").c_str());
                REQUIRE(k);
                SDL_Surface* kr = SDL_ConvertSurface(k, SDL_PIXELFORMAT_RGB24);
                SDL_DestroySurface(k);
                REQUIRE(kr);
                // nearest is the crop itself, 4x4 each
                std::vector<uint8_t> own;
                if (f == 0) {
                    own.resize((size_t)pw * ph * 3);
                    for (int y = 0; y < ph; y++)
                        for (int x = 0; x < pw; x++)
                            for (int ch = 0; ch < 3; ch++) own[((size_t)y * pw + x) * 3 + ch] = (uint8_t)wide[((size_t)(y / 4) * CW + x / 4) * 3 + ch];
                } else {
                    own = scalePy(wide, CW, CH, 4, kernels[f][0], kernels[f][1]);
                }
                int worst = 0, worstOwn = 0;
                size_t apart = 0;
                for (int y = 0; y < ph; y++)
                    for (int x = 0; x < pw; x++) {
                        const uint8_t* o = &rgba[((size_t)y * pw + x) * 4];
                        const uint8_t* r = (const uint8_t*)kr->pixels + (size_t)y * kr->pitch + x * 3;
                        const uint8_t* m = &own[((size_t)y * pw + x) * 3];
                        bool same = true;
                        for (int ch = 0; ch < 3; ch++) {
                            const int bits = ch == 1 ? 6 : 5;
                            worst = std::max(worst, std::abs(o[ch] - level(r[ch], bits)));
                            const int d = std::abs(o[ch] - (f == 0 ? m[ch] : level(m[ch], bits)));
                            worstOwn = std::max(worstOwn, d);
                            same = same && d == 0;
                        }
                        apart += !same;
                    }
                SDL_DestroySurface(kr);
                // BLOOMOO_SCALECMP_OUT=dir: what the gpu made, to look at
                if (const char* out = std::getenv("BLOOMOO_SCALECMP_OUT")) {
                    std::string png = bloomoo::formats::encodePng(pw, ph, rgba);
                    if (FILE* fo = std::fopen((std::string(out) + "/gpu_" + refs[f] + ".png").c_str(), "wb")) {
                        std::fwrite(png.data(), 1, png.size(), fo);
                        std::fclose(fo);
                    }
                }
                MESSAGE(std::string(bloomoo::platform::filterName((bloomoo::platform::Filter)f)), ": most off k_*.png ", worst,
                        ", scale.py's sums ", worstOwn, ", pixels apart ", apart, " of ", (size_t)pw * ph);
                // nearest: the crop's own levels, as the references within two; a blend: within a level of 5 bits
                CHECK(worst <= (f == 0 ? 2 : 9));
                CHECK(worstOwn <= (f == 0 ? 1 : 9));
                // a sum one off before the levels is a level off after them where it sits on an edge: about one
                // pixel in ten (bilinear 45891 of 480000 on the mac's metal)
                CHECK(apart * 5 <= (size_t)pw * ph);
            }
        }
    }
    SDL_Quit();
    bloomoo::platform::setRendererChoice("auto");
}

// BLOOMOO_FILTER_BENCH=1: the filters' gpu time at 3840x2160 (the picture stretched over it), each a
// draw and a read back that waits for it; nearest's time is the draw and the read alone
TEST_CASE("present: the filters' time at 3840x2160") {
    if (!std::getenv("BLOOMOO_FILTER_BENCH") || !SDL_Init(SDL_INIT_VIDEO)) return;
    {
        bloomoo::platform::setRendererChoice("gpu");
        Video v;
        if (v.open(800, 600, "bench", true)) {
            float d = SDL_GetWindowPixelDensity(v.window());
            SDL_SetWindowSize(v.window(), (int)(3840 / d), (int)(2160 / d));
            SDL_SyncWindow(v.window());
            v.setScaling(bloomoo::platform::Scaling::Stretch);
            bloomoo::gfx::Surface s;
            s.w = 800;
            s.h = 600;
            s.px.assign((size_t)800 * 600, 0);
            uint32_t r = 7;
            for (auto& p : s.px) p = (uint16_t)(r = r * 1664525u + 1013904223u, r >> 8);
            {
                for (int f = 0; f < 5; f++) {
                    v.setFilter((bloomoo::platform::Filter)f);
                    v.present(s);
                    std::vector<uint8_t> rgba;
                    int pw = 0, ph = 0;
                    REQUIRE(v.readBack(rgba, pw, ph));
                    // n draws queued, then one read back that waits for them all; less one read alone
                    const int n = 200;
                    uint64_t t0 = SDL_GetTicksNS();
                    v.readBack(rgba, pw, ph);
                    uint64_t one = SDL_GetTicksNS() - t0;
                    t0 = SDL_GetTicksNS();
                    for (int i = 0; i < n; i++) v.redrawPicture();
                    v.readBack(rgba, pw, ph);
                    double ms = ((double)(SDL_GetTicksNS() - t0) - (double)one) / 1e6 / n;
                    MESSAGE(pw, "x", ph, " ", std::string(bloomoo::platform::filterName((bloomoo::platform::Filter)f)), ": ", ms, " ms a frame");
                }
            }
        }
    }
    SDL_Quit();
    bloomoo::platform::setRendererChoice("auto");
}
#endif
