#include "platform/tasrace.h"

#include "gfx/debugfont.h"

#include <SDL3/SDL.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>

#ifndef __EMSCRIPTEN__
#include <SDL3/SDL_process.h>
#else
#include <emscripten.h>
#endif

namespace bloomoo::platform::tas {

namespace {
// a frame on the link: "BGF1", the pass, the size, the mouse, the desync flag, the cursor (its shape, 256 when
// shown), then the screen's 16-bit pixels
struct Header {
    char magic[4];
    int64_t pass;
    int32_t w, h, mouseX, mouseY, desync, cursor;
};
constexpr int kKeep = 8;  // the newest frames kept (the player's game may be a few passes behind)
}

struct Ghost::Impl {
#ifndef __EMSCRIPTEN__
    SDL_Process* proc = nullptr;
    SDL_IOStream* in = nullptr;   // the ghost's standard input: "go N"
    SDL_IOStream* out = nullptr;  // its standard output: the frames
#endif
    std::thread reader;
    std::atomic<bool> alive{false};
    mutable std::mutex m;
    std::vector<GhostFrame> frames;  // the newest last
    int64_t allowed = -1;
    int starts = 0;

#ifndef __EMSCRIPTEN__
    // n bytes, waiting while the pipe has none yet (sdl's process streams do not block); false at its end
    bool readFull(void* p, size_t n) {
        size_t got = 0;
        while (got < n) {
            const size_t r = SDL_ReadIO(out, (uint8_t*)p + got, n - got);
            if (r) {
                got += r;
                continue;
            }
            if (SDL_GetIOStatus(out) != SDL_IO_STATUS_NOT_READY) return false;
            SDL_Delay(1);
        }
        return true;
    }
#endif

    void read() {
#ifndef __EMSCRIPTEN__
        for (;;) {
            Header h{};
            if (!readFull(&h, sizeof h) || std::memcmp(h.magic, "BGF1", 4) != 0 || h.w <= 0 || h.h <= 0 || h.w > 4096 || h.h > 4096) break;
            GhostFrame f;
            f.pass = h.pass, f.mouseX = h.mouseX, f.mouseY = h.mouseY, f.desync = h.desync != 0;
            f.cursorShape = h.cursor & 255, f.cursorVisible = (h.cursor & 256) != 0;
            f.screen.resize(h.w, h.h);
            if (!readFull(f.screen.px.data(), f.screen.px.size() * 2)) break;
            std::lock_guard<std::mutex> l(m);
            frames.push_back(std::move(f));
            if ((int)frames.size() > kKeep) frames.erase(frames.begin());
        }
#endif
        alive = false;
    }
};

Ghost::Ghost() : d_(std::make_unique<Impl>()) {}
Ghost::~Ghost() { stop(); }

bool Ghost::start(const std::vector<std::string>& argv, std::string& why) {
    stop();
#ifdef __EMSCRIPTEN__
    // the page's: this game again in a worker (web/raceghost.js), the files its arguments name copied to its own file
    // system, its frames posted back (Module.raceFrame)
    std::string args = "[";
    for (size_t i = 1; i < argv.size(); i++) {
        std::string a;
        for (char c : argv[i]) a += c == '"' || c == '\\' ? std::string("\\") + c : std::string(1, c);
        args += (i > 1 ? ",\"" : "\"") + a + "\"";
    }
    args += "]";
    const int ok = EM_ASM_INT({
        var args = JSON.parse(UTF8ToString($0));
        var files = {};
        // the movie, the race's state and the checks it is compared with: the files the arguments name
        for (var i = 0; i < args.length - 1; i++)
            if (args[i] === '--tas-play' || args[i] === '--race-ghost' || args[i] === '--tas-verify') {
                try { files[args[i + 1]] = FS.readFile(args[i + 1]); } catch (e) {}
                if (args[i] === '--tas-play') {
                    // (a prefix movie beside it too)
                    var dir = args[i + 1].substring(0, args[i + 1].lastIndexOf('/'));
                    try { FS.readdir(dir).forEach(function (n) { if (n.length > 4 && n.substring(n.length - 4) === '.tas') files[dir + '/' + n] = FS.readFile(dir + '/' + n); }); } catch (e) {}
                }
            }
        if (Module.raceWorker) Module.raceWorker.terminate();
        var w;
        try { w = new Worker('raceghost.js'); } catch (e) { return 0; }
        Module.raceWorker = w;
        Module.raceFrame = null;
        Module.raceAlive = 1;
        Module.raceStarts = (Module.raceStarts || 0) + 1;
        w.onmessage = function (e) {
            var d = e.data;
            if (d.race === 'frame') {
                Module.raceFrame = d;
                // (its check lines, for the page's checks: tests/web/tas_e2e.js --race)
                (Module.raceChecks = Module.raceChecks || {})[Module.raceStarts + ':' + d.pass] = d.check;
            }
            else if (d.race === 'log') console.log('race ghost: ' + d.text);
            else if (d.race === 'end') Module.raceAlive = 0;
        };
        w.onerror = function (e) { console.warn('race ghost: ' + (e.message || e)); Module.raceAlive = 0; };
        w.postMessage({ start: 1, args: args, files: files, game: Module.gameId });
        return 1;
    }, args.c_str());
    if (!ok) return why = "no worker for the ghost", false;
    d_->alive = true;
    d_->allowed = -1;
    d_->starts++;
    return true;
#else
    std::vector<const char*> a;
    for (auto& s : argv) a.push_back(s.c_str());
    a.push_back(nullptr);
    SDL_PropertiesID p = SDL_CreateProperties();
    SDL_SetPointerProperty(p, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void*)a.data());
    SDL_SetNumberProperty(p, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetNumberProperty(p, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
    // (its stderr the parent's: its words, a desync among them, on the same stream)
    SDL_SetNumberProperty(p, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_INHERITED);
    d_->proc = SDL_CreateProcessWithProperties(p);
    SDL_DestroyProperties(p);
    if (!d_->proc) return why = std::string("the ghost did not start: ") + SDL_GetError(), false;
    d_->in = SDL_GetProcessInput(d_->proc);
    d_->out = SDL_GetProcessOutput(d_->proc);
    d_->allowed = -1;
    d_->frames.clear();
    d_->alive = true;
    d_->starts++;
    d_->reader = std::thread([this] { d_->read(); });
    return true;
#endif
}

bool Ghost::running() const {
#ifdef __EMSCRIPTEN__
    return d_->alive && EM_ASM_INT({ return Module.raceAlive ? 1 : 0; });
#else
    return d_->alive;
#endif
}

void Ghost::allow(int64_t pass) {
#ifndef __EMSCRIPTEN__
    if (!d_->proc || pass <= d_->allowed) return;
    d_->allowed = pass;
    char b[48];
    const int n = std::snprintf(b, sizeof b, "go %lld\n", (long long)pass);
    SDL_WriteIO(d_->in, b, (size_t)n);
    SDL_FlushIO(d_->in);
#else
    if (!d_->alive || pass <= d_->allowed) return;
    d_->allowed = pass;
    EM_ASM({ if (Module.raceWorker) Module.raceWorker.postMessage({ go: $0 }); }, (double)pass);
#endif
}

bool Ghost::frameAt(int64_t pass, GhostFrame& out) {
#ifdef __EMSCRIPTEN__
    // the page keeps the newest frame only (the worker runs no further than this game allows)
    const double p = EM_ASM_DOUBLE({ return Module.raceFrame ? Module.raceFrame.pass : -1; });
    if (p < 0 || p > (double)pass) return false;
    const int w = EM_ASM_INT({ return Module.raceFrame.w; }), h = EM_ASM_INT({ return Module.raceFrame.h; });
    if (w <= 0 || h <= 0) return false;
    if (out.pass != (int64_t)p) {
        out.screen.resize(w, h);
        EM_ASM({ HEAPU16.set(new Uint16Array(Module.raceFrame.px), $0 >> 1); }, out.screen.px.data());
        out.pass = (int64_t)p;
        out.mouseX = EM_ASM_INT({ return Module.raceFrame.mx; });
        out.mouseY = EM_ASM_INT({ return Module.raceFrame.my; });
        out.desync = EM_ASM_INT({ return Module.raceFrame.desync; }) != 0;
        const int cs = EM_ASM_INT({ return Module.raceFrame.cs | 0; });
        out.cursorShape = cs & 255, out.cursorVisible = (cs & 256) != 0;
    }
    return true;
#endif
    std::lock_guard<std::mutex> l(d_->m);
    for (auto it = d_->frames.rbegin(); it != d_->frames.rend(); ++it)
        if (it->pass <= pass) {
            out = *it;
            return true;
        }
    return false;
}

int Ghost::starts() const { return d_->starts; }

int64_t Ghost::newest() const {
#ifdef __EMSCRIPTEN__
    return (int64_t)EM_ASM_DOUBLE({ return Module.raceFrame ? Module.raceFrame.pass : -1; });
#endif
    std::lock_guard<std::mutex> l(d_->m);
    return d_->frames.empty() ? -1 : d_->frames.back().pass;
}

void Ghost::stop() {
#ifndef __EMSCRIPTEN__
    if (d_->proc) {
        // its input closed: it runs what it was allowed and ends at its next wait as a run ends (its checks written);
        // one that has not in 30 s, for good
        SDL_CloseIO(d_->in);
        bool ended = false;
        for (int i = 0; i < 3000 && !ended; i++) {
            ended = SDL_WaitProcess(d_->proc, false, nullptr);
            if (!ended) SDL_Delay(10);
        }
        if (!ended) {
            SDL_KillProcess(d_->proc, true);
            SDL_WaitProcess(d_->proc, true, nullptr);
        }
        if (d_->reader.joinable()) d_->reader.join();
        SDL_DestroyProcess(d_->proc);
        d_->proc = nullptr;
        d_->in = d_->out = nullptr;
    }
#else
    if (d_->alive)
        EM_ASM({
            // (told to end: its checks said on its way out; the worker goes once it says it ended, or in 5 s)
            var w = Module.raceWorker;
            if (!w) return;
            w.postMessage({ quit: 1 });
            setTimeout(function () { w.terminate(); }, 5000);
            Module.raceWorker = null;
            Module.raceFrame = null;
            Module.raceAlive = 0;
        });
#endif
    if (d_->reader.joinable()) d_->reader.join();
    d_->alive = false;
    std::lock_guard<std::mutex> l(d_->m);
    d_->frames.clear();
}

bool ghostWait(int64_t pass) {
#ifdef __EMSCRIPTEN__
    // the page's worker: its parent's word comes as a message (web/raceghost.js Module.raceAllowed)
    while (EM_ASM_DOUBLE({ return Module.raceAllowed === undefined ? -1 : Module.raceAllowed; }) < (double)pass) {
        if (EM_ASM_INT({ return Module.raceQuit ? 1 : 0; })) return false;
        emscripten_sleep(1);
    }
    return true;
#endif
    static int64_t allowed = -1;
    char line[64];
    while (allowed < pass) {
        if (!std::fgets(line, sizeof line, stdin)) return false;
        long long n = 0;
        if (std::sscanf(line, "go %lld", &n) == 1) allowed = n;
    }
    return true;
}

void ghostSend(int64_t pass, const gfx::Surface& screen, int mouseX, int mouseY, int cursorShape, bool cursorVisible, bool desync,
               const std::string& check) {
    if (screen.px.empty()) return;
    const int cursor = (cursorShape & 255) | (cursorVisible ? 256 : 0);
#ifdef __EMSCRIPTEN__
    EM_ASM({
        var px = HEAPU16.slice($1 >> 1, ($1 >> 1) + $2 * $3);
        postMessage({ race: 'frame', pass: $0, w: $2, h: $3, mx: $4, my: $5, desync: $6, check: UTF8ToString($7), cs: $8, px: px.buffer }, [px.buffer]);
    }, (double)pass, screen.px.data(), screen.w, screen.h, mouseX, mouseY, desync ? 1 : 0, check.c_str(), cursor);
    return;
#else
    (void)check;
#endif
    Header h{};
    std::memcpy(h.magic, "BGF1", 4);
    h.pass = pass, h.w = screen.w, h.h = screen.h, h.mouseX = mouseX, h.mouseY = mouseY, h.desync = desync ? 1 : 0, h.cursor = cursor;
    std::fwrite(&h, sizeof h, 1, stdout);
    std::fwrite(screen.px.data(), 2, screen.px.size(), stdout);
    std::fflush(stdout);
}

void raceBlend(gfx::Surface& out, const gfx::Surface& mine, const gfx::Surface& ghost) {
    out = mine;
    if (ghost.w != mine.w || ghost.h != mine.h || ghost.px.size() != mine.px.size()) return;
    for (size_t i = 0; i < out.px.size(); i++) {
        const uint16_t a = mine.px[i], b = ghost.px[i];
        const int r = (2 * (a >> 11) + (b >> 11)) / 3, g = (2 * ((a >> 5) & 63) + ((b >> 5) & 63)) / 3, bl = (2 * (a & 31) + (b & 31)) / 3;
        out.px[i] = (uint16_t)(r << 11 | g << 5 | bl);
    }
}

RaceView raceView() {
#ifdef __EMSCRIPTEN__
    static const bool blend = EM_ASM_INT({ return typeof location !== 'undefined' && /[?&]raceblend/.test(location.search) ? 1 : 0; }) != 0;
#else
    static const bool blend = [] {
        const char* v = std::getenv("BLOOMOO_RACE_VIEW");
        return v && std::strcmp(v, "blend") == 0;
    }();
#endif
    return blend ? RaceView::Blend : RaceView::Split;
}

void raceSplit(gfx::Surface& out, const gfx::Surface& mine, const gfx::Surface& ghost) {
    const int w = mine.w, h = mine.h;
    if (out.w != w * 2 || out.h != h) out.resize(w * 2, h);
    const bool both = ghost.w == w && ghost.h == h && ghost.px.size() == mine.px.size();
    for (int y = 0; y < h; y++) {
        uint16_t* row = out.px.data() + (size_t)y * out.w;
        std::memcpy(row, mine.px.data() + (size_t)y * w, (size_t)w * 2);
        if (both) std::memcpy(row + w, ghost.px.data() + (size_t)y * w, (size_t)w * 2);
        else std::memset(row + w, 0, (size_t)w * 2);
    }
    // the halves named small at their bottom left, on a black box (the debug font: 6 px a letter; the hud is at the
    // top, a race has no seek bar at the bottom)
    const struct {
        int left;
        const char* text;
    } labels[] = {{0, "you"}, {w, "TAS"}};
    for (const auto& l : labels) {
        const int tw = (int)std::strlen(l.text) * 6 + 6, x = l.left + 2, y = h - 14;
        gfx::fillDebugRect(out, {x, y, x + tw, y + 12}, 0x0000);
        gfx::drawDebugText(out, x + 3, y + 2, l.text, 0xffff);
    }
}

RaceMouse raceMouse(int pictureX, int gameW) {
    RaceMouse m;
    m.onTas = pictureX >= gameW;
    m.x = m.onTas ? gameW - 1 : pictureX;
    return m;
}

}
