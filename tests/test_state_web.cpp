// w4 web: a save state's thumb.webp (engine/state/thumb.h) and the one StateIo a class has (registry.h)
#include <doctest.h>

#include "engine/state/registry.h"
#include "engine/state/thumb.h"

#include <webp/decode.h>

using namespace bloomoo;
using namespace bloomoo::engine::state;

TEST_CASE("state thumb: the picture boxed down to 200x150 as a webp, the same bytes each time") {
    gfx::Surface s;
    s.resize(800, 600);
    // the left half red, the right half blue
    for (int y = 0; y < 600; y++)
        for (int x = 0; x < 800; x++) s.px[(size_t)y * 800 + x] = x < 400 ? 0xf800 : 0x001f;
    std::string t = thumbOf(s);
    REQUIRE(t.size() > 12);
    CHECK(t.substr(0, 4) == "RIFF");
    CHECK(t.substr(8, 4) == "WEBP");
    CHECK(t == thumbOf(s));
    int w = 0, h = 0;
    uint8_t* rgb = WebPDecodeRGB((const uint8_t*)t.data(), t.size(), &w, &h);
    REQUIRE(rgb);
    CHECK(w == kThumbW);
    CHECK(h == kThumbH);
    // lossy: near the colours, on their sides
    const uint8_t* l = rgb + (75 * w + 40) * 3;
    const uint8_t* r = rgb + (75 * w + 160) * 3;
    CHECK(l[0] > 200);
    CHECK(l[2] < 60);
    CHECK(r[2] > 200);
    CHECK(r[0] < 60);
    WebPFree(rgb);
}

TEST_CASE("state thumb: no picture, no thumb") {
    gfx::Surface none;
    CHECK(thumbOf(none).empty());
}

TEST_CASE("state registry: every type's name is one class's") {
    // (a class registered twice aborts in Registry::addType; two classes under one name would load each other's blocks)
    const Registry& reg = Registry::get();
    for (const char* name : {"CANVAS_OBSERVER", "STATICFILTER", "DIALOG"}) CHECK(reg.typeNamed(name) != nullptr);
}
