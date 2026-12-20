// the launcher's settings: their defaults, the file's text both ways, a file written and read back
#include <doctest.h>

#include "platform/overlay.h"
#include "platform/settings.h"

#include <cstdlib>
#include <filesystem>
#include <unistd.h>

using namespace bloomoo;
using namespace bloomoo::platform;
namespace fs = std::filesystem;

TEST_CASE("settings: the defaults") {
    Settings s;
    CHECK_FALSE(s.mix);
    CHECK(s.aliasing == 4);  // catmull-rom
    CHECK_FALSE(s.aliasingSet);
    CHECK(s.scaling == -1);
    CHECK_FALSE(s.fullscreen);
    CHECK(s.haptics);
    CHECK(s.showDownloads);
    CHECK(s.threads == -1);
    CHECK(s.pauseUnfocused);
    CHECK(s.overlay == 0);
    // an empty or missing file is the defaults
    Settings e = settingsFromText("");
    CHECK(settingsText(e) == settingsText(s));
}

TEST_CASE("settings: every one changed comes back") {
    Settings s;
    s.mix = true;
    s.aliasing = 3;
    s.aliasingSet = true;
    s.scaling = 2;
    s.fullscreen = true;
    s.haptics = false;
    s.showDownloads = false;
    s.threads = 1;
    s.pauseUnfocused = false;
    s.overlay = 3;
    Settings b = settingsFromText(settingsText(s));
    CHECK(b.overlay == 3);
    CHECK(b.mix);
    CHECK(b.aliasing == 3);
    CHECK(b.scaling == 2);
    CHECK(b.fullscreen);
    // only fullscreen of the window is kept, no size or place
    CHECK(settingsText(s).find("width") == std::string::npos);
    CHECK_FALSE(b.haptics);
    CHECK_FALSE(b.showDownloads);
    CHECK(settingsFromText("showDownloads=1\n").showDownloads);
    CHECK(b.threads == 1);
    CHECK_FALSE(b.pauseUnfocused);
    // what it does not know is passed over, a value out of range is taken as near as it goes
    Settings c = settingsFromText("what=3\nthreads=-7\naliasing=9\n");
    CHECK(c.threads == -1);
    CHECK(c.aliasing == 4);
}

TEST_CASE("settings: aliasing nearest, bilinear, mitchell, b-spline or catmull-rom; older files moved over") {
    // chosen (marked): kept, every one
    for (int i = 0; i <= 4; i++) CHECK(settingsFromText("aliasing=" + std::to_string(i) + "\naliasingSet=1\n").aliasing == i);
    // unmarked: mitchell, the old default the file had with any change, becomes the new one; the rest were chosen
    CHECK(settingsFromText("aliasing=2\n").aliasing == 4);
    CHECK_FALSE(settingsFromText("aliasing=2\n").aliasingSet);
    for (int i : {0, 1, 3, 4}) {
        CHECK(settingsFromText("aliasing=" + std::to_string(i) + "\n").aliasing == i);
        CHECK(settingsFromText("aliasing=" + std::to_string(i) + "\n").aliasingSet);
    }
    // mitchell chosen stays mitchell, also through a save
    CHECK(settingsFromText("aliasing=2\naliasingSet=1\n").aliasing == 2);
    Settings m;
    m.aliasing = 2, m.aliasingSet = true;
    CHECK(settingsFromText(settingsText(m)).aliasing == 2);
    // untouched, saved and read again: still the default
    CHECK(settingsFromText(settingsText(Settings{})).aliasing == 4);
    CHECK_FALSE(settingsFromText(settingsText(Settings{})).aliasingSet);
    // smooth=1 was chosen: bilinear, what it was
    CHECK(settingsFromText("smooth=1\n").aliasing == 1);
    CHECK(settingsFromText("smooth=1\nsmoothSet=1\n").aliasing == 1);
    // pixels chosen: nearest
    CHECK(settingsFromText("smooth=0\nsmoothSet=1\n").aliasing == 0);
    // smooth=0 alone went into the file with any other change, the old default: the new one, catmull-rom
    CHECK(settingsFromText("smooth=0\nmix=1\n").aliasing == 4);
    CHECK(settingsFromText("mix=1\n").aliasing == 4);
    // aliasing wins over what is left of the old keys, and they are not written again
    CHECK(settingsFromText("smooth=1\naliasing=0\n").aliasing == 0);
    CHECK(settingsText(Settings{}).find("smooth") == std::string::npos);
}

TEST_CASE("settings: scaling auto, integer, fit or stretch") {
    CHECK(settingsFromText("scaling=-1\n").scaling == -1);
    CHECK(settingsFromText("scaling=0\n").scaling == 0);
    CHECK(settingsFromText("scaling=1\n").scaling == 1);
    CHECK(settingsFromText("scaling=2\n").scaling == 2);
    CHECK(settingsFromText("scaling=5\n").scaling == 2);
    CHECK(settingsFromText("scaling=NaN\n").scaling == -1);
}

TEST_CASE("settings: threads auto, off or force") {
    CHECK(settingsFromText("threads=-1\n").threads == -1);
    CHECK(settingsFromText("threads=0\n").threads == 0);
    CHECK(settingsFromText("threads=1\n").threads == 1);
    CHECK(settingsFromText("threads=2\n").threads == 1);
    // what is no number (the page's NaN) leaves the default, auto
    CHECK(settingsFromText("threads=NaN\n").threads == -1);
    CHECK(settingsFromText("threads=\n").threads == -1);
    Settings s;
    s.threads = 0;
    CHECK(settingsFromText(settingsText(s)).threads == 0);
}

TEST_CASE("settings: saved to the file and loaded from it") {
    fs::path f = fs::temp_directory_path() / ("bloomoo-settings-" + std::to_string(::getpid()) + ".ini");
    setenv("BLOOMOO_SETTINGS", f.string().c_str(), 1);
    settings() = Settings{};
    settings().aliasing = 1;
    settings().aliasingSet = true;
    settings().scaling = 1;
    settings().threads = 0;
    saveSettings();
    settings() = Settings{};
    loadSettings();
    CHECK(settings().aliasing == 1);
    CHECK(settings().scaling == 1);
    CHECK(settings().threads == 0);
    CHECK(settings().haptics);
    fs::remove(f);
    unsetenv("BLOOMOO_SETTINGS");
    settings() = Settings{};
}

TEST_CASE("settings: the debug overlay's mode, off, outlines, all or all + hidden") {
    for (int i = 0; i <= 3; i++) CHECK(settingsFromText("overlay=" + std::to_string(i) + "\n").overlay == i);
    CHECK(settingsFromText("overlay=7\n").overlay == 3);
    CHECK(settingsFromText("overlay=-2\n").overlay == 0);
    CHECK(settingsFromText("overlay=NaN\n").overlay == 0);
    CHECK(settingsText(Settings{}).find("overlay=0\n") != std::string::npos);
}

TEST_CASE("settings: the overlay's toggle keeps its mode in the file when it is the app's") {
    fs::path f = fs::temp_directory_path() / ("bloomoo-settings-ov-" + std::to_string(::getpid()) + ".ini");
    setenv("BLOOMOO_SETTINGS", f.string().c_str(), 1);
    settings() = Settings{};
    platform::DebugOverlay o;
    // the checks' overlay: nothing written
    o.toggle();
    CHECK(!fs::exists(f));
    CHECK(settings().overlay == 0);
    o.remember = true;
    for (int want : {2, 3, 0, 1}) {
        o.toggle();
        CHECK((int)o.mode == want);
        settings() = Settings{};
        loadSettings();
        CHECK(settings().overlay == want);
    }
    fs::remove(f);
    unsetenv("BLOOMOO_SETTINGS");
    settings() = Settings{};
}

TEST_CASE("settings: an older file's color24 is passed over, and never written again") {
    // the colorspace row went: the blend is always put back on the game's 16 bits
    for (const char* t : {"color24=1\n", "color24=0\n", "aliasing=1\naliasingSet=1\ncolor24=1\nhaptics=0\n"}) {
        Settings s = settingsFromText(t);
        CHECK(settingsText(s).find("color24") == std::string::npos);
    }
    Settings s = settingsFromText("aliasing=1\naliasingSet=1\ncolor24=1\nhaptics=0\n");
    CHECK(s.aliasing == 1);
    CHECK_FALSE(s.haptics);
    CHECK(settingsText(settingsFromText("color24=1\n")) == settingsText(Settings{}));
}
