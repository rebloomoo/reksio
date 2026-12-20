#include "platform/settings.h"

#include "platform/hostpath.h"
#include "platform/tilemenu.h"

#include <SDL3/SDL.h>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <sstream>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

namespace bloomoo::platform {

Settings& settings() {
    static Settings s;
    return s;
}

// key=value lines, the same keys as the page's json
std::string settingsText(const Settings& s) {
    std::ostringstream o;
    o << "mix=" << (s.mix ? 1 : 0) << "\n";
    o << "aliasing=" << s.aliasing << "\n";
    o << "aliasingSet=" << (s.aliasingSet ? 1 : 0) << "\n";
    o << "scaling=" << s.scaling << "\n";
    o << "haptics=" << (s.haptics ? 1 : 0) << "\n";
    o << "showDownloads=" << (s.showDownloads ? 1 : 0) << "\n";
    o << "threads=" << s.threads << "\n";
    o << "pauseUnfocused=" << (s.pauseUnfocused ? 1 : 0) << "\n";
    o << "enhanced=" << (s.enhanced ? 1 : 0) << "\n";
    o << "fullscreen=" << (s.fullscreen ? 1 : 0) << "\n";
    o << "overlay=" << s.overlay << "\n";
    for (auto& [game, p] : s.play) {
        if (p.seconds) o << "played." << game << "=" << p.seconds << "\n";
        if (p.last) o << "lastPlayed." << game << "=" << p.last << "\n";
    }
    return o.str();
}

Settings settingsFromText(const std::string& t) {
    Settings s;
    int aliasing = -1, smooth = -1;
    bool smoothSet = false, aliasingSet = false, marked = false;
    std::istringstream in(t);
    std::string line;
    while (std::getline(in, line)) {
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq);
        // no number (the page's NaN): passed over, the default stays
        char* end = nullptr;
        long n = std::strtol(line.c_str() + eq + 1, &end, 10);
        if (end == line.c_str() + eq + 1) continue;
        // the play records, whole 64 bit numbers (a long is 32 bits in the wasm), never below 0
        if (k.rfind("played.", 0) == 0 || k.rfind("lastPlayed.", 0) == 0) {
            bool played = k[0] == 'p';
            std::string game = k.substr(played ? 7 : 11);
            long long big = std::strtoll(line.c_str() + eq + 1, nullptr, 10);
            if (!game.empty() && big > 0) (played ? s.play[game].seconds : s.play[game].last) = big;
            continue;
        }
        int v = n < -1 ? -1 : n > 1 ? 1 : (int)n;
        if (k == "scaling") s.scaling = n < -1 ? -1 : n > 2 ? 2 : (int)n;
        else if (k == "aliasing") aliasing = n < 0 ? 0 : n > 4 ? 4 : (int)n;
        else if (k == "smooth") smooth = v != 0;
        else if (k == "smoothSet") smoothSet = v != 0;
        else if (k == "aliasingSet") aliasingSet = v != 0, marked = true;
        else if (k == "mix") s.mix = v != 0;
        else if (k == "haptics") s.haptics = v != 0;
        else if (k == "showDownloads") s.showDownloads = v != 0;
        // -1 auto, 0 off, 1 force. the old on was 1 too: it was set where the page ran without threads, to have them
        else if (k == "threads") s.threads = v;
        else if (k == "pauseUnfocused") s.pauseUnfocused = v != 0;
        else if (k == "enhanced") s.enhanced = v != 0;
        else if (k == "fullscreen") s.fullscreen = v != 0;
        else if (k == "overlay") s.overlay = n < 0 ? 0 : n > 3 ? 3 : (int)n;
    }
    // a file with the mark says it: chosen, or the default. older ones: below. a file from before aliasing:
    // smooth=1 was chosen (bilinear), smooth=0 only when smoothSet says so (nearest); the old default pixels,
    // written with any other change, is the new default
    if (marked) s.aliasing = aliasingSet && aliasing >= 0 ? aliasing : Settings{}.aliasing;
    // a file from before the mark: anything but the old default mitchell was chosen
    else if (aliasing >= 0 && aliasing != 2) s.aliasing = aliasing, aliasingSet = true;
    else if (aliasing < 0 && smooth == 1) s.aliasing = 1, aliasingSet = true;
    else if (aliasing < 0 && smooth == 0 && smoothSet) s.aliasing = 0, aliasingSet = true;
    s.aliasingSet = aliasingSet;
    return s;
}

#ifdef __EMSCRIPTEN__
EM_JS(char*, settingsRead, (), {
    var t = '';
    try {
        var j = JSON.parse(localStorage.getItem('bloomooSettings') || '{}');
        for (var k in j) t += k + '=' + (+j[k]) + '\n';
    } catch (e) {}
    return stringToNewUTF8(t);
});
EM_JS(void, settingsWrite, (const char* text, int tell), {
    var j = {};
    UTF8ToString(text).split('\n').forEach(function (l) {
        var i = l.indexOf('=');
        if (i > 0) j[l.slice(0, i)] = +l.slice(i + 1);
    });
    // fullscreen is the page's (web/index.html, on fullscreenchange): as it stands, never the engine's copy
    delete j.fullscreen;
    try { var was = JSON.parse(localStorage.getItem('bloomooSettings') || '{}'); if ('fullscreen' in was) j.fullscreen = was.fullscreen; } catch (e) {}
    try { localStorage.setItem('bloomooSettings', JSON.stringify(j)); } catch (e) {}
    // the page's own share of them (sound mix, haptics, the downloads' corner), at once
    if (tell) try { window.dispatchEvent(new CustomEvent('bloomoo-settings', { detail: j })); } catch (e) {}
});
#else
static std::string settingsFile() {
    if (const char* f = std::getenv("BLOOMOO_SETTINGS")) return f;
    // a check's run (tilemenu.h setDesktopSaveRoot): beside its save folders, never the pref path
    if (!desktopSaveRoot().empty()) {
        std::error_code ec;
        std::filesystem::create_directories(hostFsPath(desktopSaveRoot() + "/settings"), ec);
        return desktopSaveRoot() + "/settings/settings.ini";
    }
    std::string p = prefPath("settings");
    return p.empty() ? std::string("settings.ini") : p + "settings.ini";
}
#endif

void loadSettings() {
#ifdef __EMSCRIPTEN__
    char* t = settingsRead();
    settings() = settingsFromText(t);
    free(t);
#else
    std::string text;
    if (FILE* f = openHostFile(settingsFile(), "rb")) {
        char buf[512];
        size_t n;
        while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) text.append(buf, n);
        std::fclose(f);
    }
    settings() = settingsFromText(text);
#endif
}

void saveSettings(bool tellPage) {
    std::string t = settingsText(settings());
#ifdef __EMSCRIPTEN__
    settingsWrite(t.c_str(), tellPage ? 1 : 0);
#else
    (void)tellPage;
    std::string path = settingsFile(), tmp = path + ".tmp";
    if (FILE* f = openHostFile(tmp, "wb")) {
        std::fwrite(t.data(), 1, t.size(), f);
        std::fclose(f);
        // takes the old file's place (the c runtime's rename does not on windows)
        std::error_code ec;
        std::filesystem::rename(hostFsPath(tmp), hostFsPath(path), ec);
    }
#endif
}

}
