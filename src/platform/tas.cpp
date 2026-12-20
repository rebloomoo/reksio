#include "platform/tas.h"

#include <zlib.h>
#include <atomic>
#include <condition_variable>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <thread>
#include <tuple>

#include "engine/music.h"
#include "engine/random.h"
#include "engine/runtime.h"
#include "engine/state/container.h"
#include "engine/state/savestate.h"
#include "engine/state/thumb.h"
#include "engine/statehash.h"
#include "objects/behaviour.h"
#include "objects/sequence.h"
#include "objects/system.h"
#include "gfx/debugfont.h"
#include "platform/hostpath.h"
#include "platform/jobs.h"
#include "platform/vfs.h"
#include "sekai/host.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

namespace bloomoo::platform::tas {

using engine::HostEvent;

Session*& session() {
    static Session* s = nullptr;
    return s;
}

std::string& webDrop() {
    static std::string s;
    return s;
}

std::string& webAsk() {
    static std::string s;
    return s;
}

bool& webDropEnhanced() {
    static bool b = false;
    return b;
}

bool shiftHeld() { return (SDL_GetModState() & SDL_KMOD_SHIFT) != 0; }

static bool readText(const std::string& path, std::string& out) {
    std::ifstream f(hostFsPath(path), std::ios::binary);
    if (!f) return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

bool readMovie(const std::string& path, Movie& out, int64_t& prefixLength, std::string& why) {
    std::string text;
    if (!readText(path, text)) return why = "cannot read " + path, false;
    if (!parse(text, out, why)) return why = path + ": " + why, false;
    {
        std::string kw;
        resolveKeyframes(out, kw);
        if (!kw.empty()) std::fprintf(stderr, "tas: %s: %s\n", path.c_str(), kw.c_str());
    }
    prefixLength = 0;
    if (out.prefix.empty()) return true;
    const std::string p = hostPathText(hostFsPath(path).parent_path() / hostFsPath(out.prefix));
    std::string ptext;
    if (!readText(p, ptext)) return why = path + ": cannot read its prefix " + p, false;
    if (fnv64(ptext) != out.prefixHash)
        return why = path + ": its prefix " + out.prefix + " is not the one it was recorded after (fnv64 " + hex64(fnv64(ptext)) + ")", false;
    Movie pre;
    int64_t prePrefix = 0;
    if (!readMovie(p, pre, prePrefix, why)) return false;
    if (pre.game != out.game) return why = path + ": its prefix is a movie of another game", false;
    // the prefix's start and pins, this movie's passes after the prefix's
    Movie whole = pre;
    whole.notes = out.notes;
    whole.created = out.created;
    whole.rerecords = out.rerecords;
    whole.recordSeconds = out.recordSeconds;
    whole.prefix = out.prefix;
    whole.prefixHash = out.prefixHash;
    for (auto& [pass, ev] : out.passes) whole.passes[pass + pre.length] = ev;
    for (auto& c : out.comments) whole.comments.push_back({c.first + pre.length, c.second});
    // the prefix's keyframes, then this movie's after them
    for (auto& k : out.keyframes) {
        whole.keyframes.push_back(k);
        whole.keyframes.back().pass += pre.length;
    }
    whole.length = pre.length + out.length;
    prefixLength = pre.length;
    out = std::move(whole);
    return true;
}

// the clock the pins read: the running game's
static engine::Runtime* gPinned = nullptr;
static int64_t gTime = 0;

static uint32_t pinnedTime() { return (uint32_t)(gTime + (gPinned ? gPinned->clock().now() / 1000 : 0)); }

namespace {
// Sekai.dll's QueryPerformanceCounter / timeGetTime on the game clock (the recheck's patch_sekai.py does the same to
// the original): ms of the pass clock, the counter at 1e9 a second
class PassClock : public riwc::sekai::Clock {
public:
    bool queryPerformanceFrequency(int64_t* f) override {
        *f = 1000000000;
        return true;
    }
    void queryPerformanceCounter(int64_t* c) override { *c = gPinned ? (int64_t)gPinned->clock().now() * 1000000 : 0; }
    uint32_t timeGetTime() override { return gPinned ? gPinned->clock().now() : 0; }
};
}

void pin(const Movie& m, engine::Runtime& rt) {
    gPinned = &rt;
    gTime = m.time;
    engine::pinRandom(m.randMode, m.seed, pinnedTime);
    objects::SystemObj::now() = [] { return (std::time_t)pinnedTime(); };
    objects::SystemObj::pinnedUser() = m.user.empty() ? "TAS" : m.user;
    static PassClock clock;
    riwc::sekai::timeSource() = &clock;
    objects::strictMode() = m.strict;
    engine::MusicStream::cursorOnClock() = true;
}

std::string checkLine(engine::Runtime& rt, int64_t pass) {
    char b[256];
    const auto* sc = rt.currentScene();
    std::snprintf(b, sizeof b, "%lld clock %u rand %08x/%llu mouse %d,%d scene %s screen %016llx", (long long)pass, rt.clock().now(),
                  objects::crtSeed(), (unsigned long long)objects::crtDraws(), rt.input().mouseX(), rt.input().mouseY(),
                  sc ? sc->name().c_str() : "-", (unsigned long long)engine::screenHash(rt.screen));
    std::string t = b;
    if (pass % 60 == 59) t += " state " + hex64(engine::stateHash(rt, false));
    return t;
}

void quiet() {
#ifdef __EMSCRIPTEN__
    double w0 = emscripten_get_now();
    while (!(platform::jobsIdle() && vfs().idle()) && emscripten_get_now() - w0 < 60000) {
        platform::pumpJobs(20);
        if (!(platform::jobsIdle() && vfs().idle())) emscripten_sleep(1);
    }
#else
    engine::state::settle(60000);
#endif
}

bool Session::parseKeys(const std::string& text, std::string& why) {
    size_t a = 0;
    while (a < text.size()) {
        size_t b = text.find(';', a);
        if (b == std::string::npos) b = text.size();
        const std::string t = text.substr(a, b - a);
        a = b + 1;
        if (t.empty()) continue;
        const size_t c = t.find(':');
        if (c == std::string::npos) return why = "--tas-keys: '" + t + "' is not PASS:WHAT", false;
        ScriptKey k{std::atoll(t.c_str()), Key::None, 0};
        std::string w = t.substr(c + 1);
        if (w.rfind("slot:", 0) == 0) k.slot = std::atoi(w.c_str() + 5), w = "slot";
        if (w.rfind("seek:", 0) == 0) k.seek = std::atoll(w.c_str() + 5), w = "seek";
        if (w == "save") k.key = Key::Save;
        else if (w == "load") k.key = Key::Load;
        else if (w == "slot" || w == "seek") k.key = Key::None;
        else if (w == "fork") k.key = Key::Fork;
        else if (w == "hud") k.key = Key::Hud;
        else if (w == "write") k.key = Key::WriteMovie;
        else if (w == "quit") k.key = Key::None, k.quit = true;
        else if (w == "audio") k.key = Key::None, k.audio = true;
        else if (w == "back1") k.key = Key::Back1;
        else if (w == "back5") k.key = Key::Back5;
        else if (w == "readonly") k.key = Key::ReadOnly;
        else if (w == "pause") k.key = Key::Pause;
        else if (w == "resume") k.key = Key::Resume;
        else if (w == "slow") k.key = Key::Slow;
        else if (w == "relaunch") k.key = Key::Relaunch;
        else if (w == "step") k.key = Key::Advance;
        else return why = "--tas-keys: unknown '" + w + "'", false;
        scriptKeys.push_back(k);
    }
    return true;
}

void Session::say(const std::string& text, uint64_t nowMs) {
    message = text;
    messageUntil = nowMs + 2500;
    std::fprintf(stderr, "tas: %s\n", text.c_str());
}

void Session::loadedAt(int64_t pass) {
    endWaiting = false;
    if ((int64_t)checks.size() > pass) checks.resize((size_t)pass);
    if (readOnly) {
        mode = Play;
        return;
    }
    truncate(movie, pass);
    ringCut(pass);
    movie.rerecords++;
    if (mode != Record) recordStart = wallSeconds();
    mode = Record;
    forgetChecksFrom(pass);
    ensurePath();
}

void Session::forgetChecksFrom(int64_t pass) {
    // a recording from here on is a movie of its own: no line of the one played is expected past this pass, and the
    // verdict of the played one is no longer this run's (a stale DESYNC over a recording)
    if ((int64_t)expect.size() > pass) expect.resize((size_t)std::max<int64_t>(0, pass));
    desyncAt = -1, screenDiffAt = -1;
    desyncWhat.clear();
}

void Session::ensurePath() {
    if (!path.empty()) return;
    // a new file beside the one played: NAME-fork1.tas, the first name not taken (a played movie is never written over)
    std::string stem = playPath.empty() ? std::string("movie") : playPath;
    if (stem.size() > 4 && stem.compare(stem.size() - 4, 4, ".tas") == 0) stem.resize(stem.size() - 4);
    std::error_code ec;
    do path = stem + "-fork" + std::to_string(++forks) + ".tas";
    while (std::filesystem::exists(hostFsPath(path), ec));
}

void Session::fork(int64_t pass, uint64_t nowMs) {
    // (an enhanced playback's game is not the movie's mode: nothing of it is recorded)
    if (enhancedForced) return say("enhanced playback (shift): no fork, nothing is recorded", nowMs);
    endWaiting = false;
    forgetChecksFrom(pass);
    if ((int64_t)checks.size() > pass) checks.resize((size_t)pass);
    truncate(movie, pass);
    ringCut(pass);
    movie.rerecords++;
    if (mode != Record) recordStart = wallSeconds();
    mode = Record;
    readOnly = false;
    seekTo = -1;
    ensurePath();
    say("recording from pass " + std::to_string(pass) + " into " + hostPathText(hostFsPath(path).filename()) + ", rerecords " +
            std::to_string(movie.rerecords),
        nowMs);
}

void Session::atEnd(uint64_t nowMs) {
    if (quitAtEnd) {
        paused = true;
        return;
    }
    if (headless || resumeArmed) return resumeAtEnd(nowMs);
    if (!endWaiting)
        say(enhancedForced ? "the movie's end: space or esc plays on live (an enhanced playback records nothing)"
                           : "the movie's end: space or esc plays on live, another key or a click records on",
            nowMs);
    endWaiting = true;
    paused = true;
}

void Session::resumeAtEnd(uint64_t nowMs) {
    if (enhancedForced) {
        // (it waits on at the end: space or esc hands the game to the player, nothing recorded)
        resumeArmed = false;
        return say("enhanced playback (shift): nothing is recorded; space or esc plays on live", nowMs);
    }
    endWaiting = false;
    forgetChecksFrom(movie.length);
    resumeArmed = false;
    paused = false;
    if (readOnly) path.clear();
    else if (path.empty()) path = playPath;
    readOnly = false;
    ensurePath();
    movie.rerecords++;
    recordStart = wallSeconds();
    mode = Record;
    say("recording on from pass " + std::to_string(movie.length) + " into " + hostPathText(hostFsPath(path).filename()) +
            ", rerecords " + std::to_string(movie.rerecords),
        nowMs);
}

std::string differingFields(const std::string& a, const std::string& b) {
    // "PASS clock MS rand SEED/DRAWS mouse X,Y scene NAME screen HASH [state HASH]": the names of the pairs that differ
    auto pairs = [](const std::string& l) {
        std::vector<std::pair<std::string, std::string>> v;
        std::istringstream in(l);
        std::string pass, k, x;
        in >> pass;
        while (in >> k >> x) v.push_back({k, x});
        return v;
    };
    const auto pa = pairs(a), pb = pairs(b);
    std::string out;
    for (const auto& [k, x] : pa) {
        std::string y;
        for (const auto& [k2, x2] : pb)
            if (k2 == k) y = x2;
        if (x != y) out += (out.empty() ? "" : ", ") + k;
    }
    for (const auto& [k2, x2] : pb) {
        bool there = false;
        for (const auto& [k, x] : pa) there = there || k == k2;
        if (!there) out += (out.empty() ? "" : ", ") + k2;
    }
    return out;
}

void Session::check(int64_t pass, const std::string& line) {
    if (pass < 0) return;
    if ((int64_t)checks.size() > pass) checks.resize((size_t)pass);
    while ((int64_t)checks.size() < pass) checks.push_back("");
    checks.push_back(line);
    if (pass < (int64_t)expect.size() && !expect[(size_t)pass].empty() && expect[(size_t)pass] != line) {
        // which of the line's fields differ (clock, rand, mouse, scene, screen, state): the screen's hash alone is a
        // picture of another build, the game itself in sync; anything else is a desync
        const std::string what = differingFields(expect[(size_t)pass], line);
        if (what == "screen") {
            if (screenDiffAt < 0) {
                screenDiffAt = pass;
                std::fprintf(stderr, "tas: screen differs at pass %lld (the picture's hash only)\ntas:  expected %s\ntas:  got      %s\n", (long long)pass,
                             expect[(size_t)pass].c_str(), line.c_str());
            }
        } else if (desyncAt < 0) {
            desyncAt = pass;
            desyncWhat = what;
            // (enhanced forced: the game was never meant to be the recording's, said as a note)
            std::fprintf(stderr, enhancedForced ? "tas: enhanced (shift): parts from the recording at pass %lld (%s differ), not an error\ntas:  expected %s\ntas:  got      %s\n"
                                                : "tas: desync at pass %lld (%s differ)\ntas:  expected %s\ntas:  got      %s\n",
                         (long long)pass, what.c_str(), expect[(size_t)pass].c_str(), line.c_str());
        }
    }
}

void Point::packScreen(const gfx::Surface& s) {
    // zlib's fastest level: a point is taken every 30 passes while the game plays
    screenW = s.w, screenH = s.h;
    const size_t n = s.px.size() * 2;
    uLongf len = compressBound((uLong)n);
    screenZ.resize(len);
    if (compress2((Bytef*)screenZ.data(), &len, (const Bytef*)s.px.data(), (uLong)n, 1) != Z_OK) {
        screenZ.clear();
        screenW = screenH = 0;
        return;
    }
    screenZ.resize(len);
}

bool Point::unpackScreen(gfx::Surface& out) const {
    if (screenW <= 0) return !screenWebp.empty() && screenFromWebp(screenWebp, out);
    gfx::Surface s;
    s.resize(screenW, screenH);
    if (screenRaw) {
        if (screenZ.size() != s.px.size() * 2) return false;
        std::memcpy(s.px.data(), screenZ.data(), screenZ.size());
        out = std::move(s);
        return true;
    }
    uLongf len = (uLongf)(s.px.size() * 2);
    if (uncompress((Bytef*)s.px.data(), &len, (const Bytef*)screenZ.data(), (uLong)screenZ.size()) != Z_OK || len != s.px.size() * 2) return false;
    out = std::move(s);
    return true;
}

void Session::keep(Point p, int64_t playhead) {
    // in the order of their passes, one a pass (a playback's points stay good: its movie is the same on every way
    // through it; a cut drops the ones after it, ringCut)
    auto at = std::lower_bound(ring.begin(), ring.end(), p.next, [](const Point& q, int64_t n) { return q.next < n; });
    if (at != ring.end() && at->next == p.next) {
        ringBytes -= at->bytes();
        ringBytes += p.bytes();
        *at = std::move(p);
    } else {
        ringBytes += p.bytes();
        ring.insert(at, std::move(p));
    }
    trim(playhead);
}

void Session::trim(int64_t playhead) {
    // over the bound: dense near the playhead, sparse far from it. the point farthest from the playhead that is not on
    // the kRingSparse grid goes first, then the farthest of all
    while (ring.size() > 1 && ringBytes > ringMax) {
        auto worst = ring.end();
        for (int pass = 0; pass < 2 && worst == ring.end(); pass++)
            for (auto it = ring.begin(); it != ring.end(); ++it) {
                if (pass == 0 && it->next % kRingSparse == 0) continue;
                if (worst == ring.end() || std::llabs(it->next - playhead) > std::llabs(worst->next - playhead)) worst = it;
            }
        ringBytes -= worst->bytes();
        ring.erase(worst);
    }
}

namespace {
struct PackJob {
    uint64_t id = 0;
    int64_t next = 0;
    std::string stateZip;
    std::vector<savezip::File> saves;
    std::string screen;  // raw pixels, empty for none
};
struct PackDone {
    uint64_t id = 0;
    int64_t next = 0;
    std::string blob, screenZ;
};

std::string deflateScreen(const std::string& raw) {
    uLongf len = compressBound((uLong)raw.size());
    std::string z(len, '\0');
    if (compress2((Bytef*)z.data(), &len, (const Bytef*)raw.data(), (uLong)raw.size(), 1) != Z_OK) return {};
    z.resize(len);
    return z;
}

PackDone pack(PackJob& j) {
    PackDone d;
    d.id = j.id, d.next = j.next;
    // the state's zip was made stored: deflated now, as a point made on the frame has it
    std::vector<savezip::Entry> e;
    std::string why, inner = j.stateZip;
    if (savezip::readZip(j.stateZip, e, why)) inner = savezip::writeZip(e, true);
    d.blob = stateBlob(inner, j.saves);
    if (!j.screen.empty()) d.screenZ = deflateScreen(j.screen);
    return d;
}

#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
constexpr bool kPackThread = false;
#else
constexpr bool kPackThread = true;
#endif

// one thread of its own, started with the first point: not the decode jobs' queue, which the game's loads and a
// state's settle wait for
struct Packer {
    std::mutex m;
    std::condition_variable cv;
    std::deque<PackJob> jobs;
    std::vector<PackDone> done;
    bool started = false;
    // (a seek runs passes as fast as it can: past this many waiting, a point is packed on the frame)
    static constexpr size_t kMaxWaiting = 4;
    bool push(PackJob&& j) {
        std::lock_guard<std::mutex> l(m);
        if (jobs.size() >= kMaxWaiting) return false;
        if (!started) {
            started = true;
            std::thread([this] { run(); }).detach();
        }
        jobs.push_back(std::move(j));
        cv.notify_one();
        return true;
    }
    void run() {
        for (;;) {
            PackJob j;
            {
                std::unique_lock<std::mutex> l(m);
                cv.wait(l, [this] { return !jobs.empty(); });
                j = std::move(jobs.front());
                jobs.pop_front();
            }
            PackDone d = pack(j);
            std::lock_guard<std::mutex> l(m);
            done.push_back(std::move(d));
        }
    }
    std::vector<PackDone> take() {
        std::lock_guard<std::mutex> l(m);
        return std::exchange(done, {});
    }
};
// (left at the end: its thread may be in a pack)
Packer& packer() {
    static Packer* p = new Packer;
    return *p;
}
std::atomic<uint64_t> packIds{0};
}

void Point::keepScreenRaw(const gfx::Surface& s) {
    screenW = s.w, screenH = s.h;
    screenZ.assign((const char*)s.px.data(), s.px.size() * 2);
    screenRaw = true;
}

bool Session::packLater(Point& p, const std::string& stateZip, const std::vector<savezip::File>& saves) {
    if (!kPackThread) return false;
    PackJob j;
    j.id = ++packIds;
    j.next = p.next;
    j.stateZip = stateZip;
    j.saves = saves;
    if (p.screenRaw) j.screen = p.screenZ;
    if (!packer().push(std::move(j))) return false;
    p.packId = j.id;
    return true;
}

void Session::packedIn(int64_t playhead) {
    if (!kPackThread) return;
    std::vector<PackDone> done = packer().take();
    if (done.empty()) return;
    for (auto& d : done) {
        // (one cut or dropped since, or taken again: its packing is no longer wanted)
        auto at = std::lower_bound(ring.begin(), ring.end(), d.next, [](const Point& q, int64_t n) { return q.next < n; });
        if (at == ring.end() || at->next != d.next || at->packId != d.id) continue;
        ringBytes -= at->bytes();
        at->blob = std::move(d.blob);
        if (at->screenRaw) {
            if (d.screenZ.empty()) at->screenW = at->screenH = 0;
            at->screenZ = std::move(d.screenZ);
            at->screenRaw = false;
        }
        at->packId = 0;
        ringBytes += at->bytes();
    }
    trim(playhead);
}

std::vector<savezip::File> folderFilesNow(const std::string& dir) {
    struct Seen {
        std::string dir;
        uint64_t writes = 0;
        std::vector<std::tuple<std::string, uintmax_t, int64_t>> stamp;
        std::vector<savezip::File> files;
    };
    static Seen seen;
    namespace fs = std::filesystem;
    std::vector<std::tuple<std::string, uintmax_t, int64_t>> stamp;
    std::error_code ec;
    const fs::path top = hostFsPath(dir);
    if (fs::is_directory(top, ec))
        for (auto it = fs::recursive_directory_iterator(top, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            std::error_code e2;
            const uintmax_t size = it->file_size(e2);
            const int64_t t = (int64_t)it->last_write_time(e2).time_since_epoch().count();
            stamp.emplace_back(hostPathGeneric(it->path()), size, t);
        }
    std::sort(stamp.begin(), stamp.end());
    const uint64_t writes = vfs().writeCount();
    if (seen.dir == dir && seen.writes == writes && seen.stamp == stamp) return seen.files;
    seen.files = savezip::folderFiles(dir);
    seen.dir = dir, seen.writes = writes, seen.stamp = std::move(stamp);
    return seen.files;
}

void Session::ringCut(int64_t pass) {
    while (!ring.empty() && ring.back().next > pass) {
        ringBytes -= ring.back().bytes();
        ring.pop_back();
    }
    // the keyframes past the cut are of the other branch (the one at it is the state before the cut's pass)
    keyframes.erase(keyframes.upper_bound(pass), keyframes.end());
    // (its hash is the state's after its pass, whose input the cut changes: taken again when it runs)
    if (auto it = keyframes.find(pass); it != keyframes.end()) it->second.hashPending = true, it->second.checked = true;
    keyframeDue = false;
}

const Point* Session::pointAt(int64_t pass) {
    const Point* r = ringAt(pass);
    auto it = keyframes.upper_bound(pass);
    if (it == keyframes.begin()) return r;
    --it;
    if (r && r->next >= it->first) return r;
    keyPoint = Point();
    keyPoint.used = true;
    keyPoint.next = it->first;
    keyPoint.blob = it->second.blob;
    keyPoint.keyframe = true;
    keyPoint.keyHash = it->second.hash;
    return &keyPoint;
}

bool Session::checkKeyframe(int64_t pass, uint64_t hash, uint64_t nowMs) {
    auto it = keyframes.find(pass);
    if (it == keyframes.end() || it->second.checked) return true;
    if (it->second.hash == hash) {
        it->second.checked = true;
        return true;
    }
    dropKeyframe(pass, "its state differs from the replay's (" + hex64(it->second.hash) + ", the replay's " + hex64(hash) + ")", nowMs);
    return false;
}

void Session::dropKeyframe(int64_t pass, const std::string& why, uint64_t nowMs) {
    keyframes.erase(pass);
    say("warning: the keyframe of pass " + std::to_string(pass) + " dropped: " + why, nowMs);
}

const Point* Session::ringAt(int64_t pass) const {
    for (auto it = ring.rbegin(); it != ring.rend(); ++it)
        if (it->next <= pass) return &*it;
    return nullptr;
}

bool Session::writeMovie(double nowSeconds, std::string& why, const std::string* keepText) {
    // never the movie played nor a file beside it: the mode is the movie's, the game this run played is not
    if (enhancedForced) return why = "an enhanced playback (shift) writes no movie", false;
    if (path.empty()) return true;
    Movie out = movie;
    if (mode == Record) out.recordSeconds += nowSeconds - recordStart;
    if (prefixLength > 0) {
        // only this movie's own passes after its prefix
        Movie own = out;
        own.passes.clear();
        own.comments.clear();
        for (auto& [p, ev] : out.passes)
            if (p >= prefixLength) own.passes[p - prefixLength] = ev;
        for (auto& c : out.comments)
            if (c.first >= prefixLength) own.comments.push_back({c.first - prefixLength, c.second});
        own.length = std::max<int64_t>(0, out.length - prefixLength);
        out = std::move(own);
    }
    // the keyframes this build has (a file's of another build were left out at the load): this movie's own, up to its
    // end
    out.keyframes.clear();
    if (keyframesOn)
    for (auto& [p, k] : keyframes)
        if (p > prefixLength && p < movie.length && !k.hashPending) {
            Keyframe w;
            w.pass = p - prefixLength;
            w.hash = k.hash;
            w.build = buildText();
            w.data = dataId;
            w.blob = k.blob;
            out.keyframes.push_back(std::move(w));
        }
    deltaKeyframes(out);
    std::string text = write(out);
    if (keepText) {
        // the bake's (--tas-bake): the file as it was written, letter for letter (its lines, comments, order), only its
        // format line and its keyframe block new: the block as write() makes it, between the end line and the state
        // line, put after the file's own end line in place of the keyframes it had
        const size_t e = text.find("\nend ");
        const size_t be = e == std::string::npos ? std::string::npos : text.find('\n', e + 1);
        const size_t st = text.find("\nstate:");
        const std::string block = be == std::string::npos ? std::string() : text.substr(be + 1, (st == std::string::npos ? text.size() : st + 1) - (be + 1));
        std::string kept;
        bool afterEnd = false;
        size_t a = 0;
        const std::string& src = *keepText;
        while (a < src.size()) {
            size_t b = src.find('\n', a);
            const size_t n = (b == std::string::npos ? src.size() : b) - a;
            std::string line = src.substr(a, n);
            a = b == std::string::npos ? src.size() : b + 1;
            if (line.rfind("keyframe", 0) == 0) continue;
            if (!afterEnd && line.rfind("format ", 0) == 0) line = "format " + std::string(out.keyframes.empty() ? "1" : std::to_string(kFormat));
            if (line.rfind("state:", 0) == 0 && afterEnd) kept += block, afterEnd = false;
            kept += line + "\n";
            if (line.rfind("end ", 0) == 0) afterEnd = true;
        }
        if (afterEnd) kept += block;
        text = std::move(kept);
    }
    if (!savezip::writeFile(path, text)) return why = "cannot write " + path, false;
#ifdef __EMSCRIPTEN__
    // the page hands it over as a download (web/index.html tasSaved): the file system here is the page's memory
    EM_ASM({ if (Module.tasSaved) Module.tasSaved(UTF8ToString($0), UTF8ToString($1)); }, path.c_str(), text.c_str());
#endif
    // the checks beside it (the sidecar a playback compares with)
    std::string t;
    for (auto& c : checks) t += c + "\n";
    savezip::writeFile(path + ".verify", t);
    return true;
}

void Session::writeChecks() const {
    if (verifyOut.empty()) return;
    std::string t;
    for (auto& c : checks) t += c + "\n";
    savezip::writeFile(verifyOut, t);
}

std::string stateBlob(const std::string& stateZip, const std::vector<savezip::File>& saves, const std::string& screenWebp, bool packed) {
    std::vector<savezip::Entry> e;
    e.push_back({"state.zip", stateZip, 0, false});
    for (auto& f : saves) e.push_back({"saves/" + f.path, f.data, 0, false});
    if (!screenWebp.empty()) e.push_back({"screen.webp", screenWebp, 0, false});
    return savezip::writeZip(e, packed);
}

std::string screenWebp(const gfx::Surface& s) {
    if (s.px.empty()) return {};
    std::vector<uint8_t> rgb((size_t)s.w * s.h * 3);
    for (size_t i = 0; i < s.px.size(); i++) {
        const uint16_t v = s.px[i];
        const uint8_t r = (uint8_t)(v >> 11), g = (uint8_t)((v >> 5) & 63), b = (uint8_t)(v & 31);
        rgb[i * 3] = (uint8_t)(r << 3 | r >> 2);
        rgb[i * 3 + 1] = (uint8_t)(g << 2 | g >> 4);
        rgb[i * 3 + 2] = (uint8_t)(b << 3 | b >> 2);
    }
    return engine::state::screenshotWebp(rgb, s.w, s.h);
}

bool screenFromWebp(const std::string& webp, gfx::Surface& out) {
    std::vector<uint8_t> rgb;
    int w = 0, h = 0;
    if (webp.empty() || !engine::state::screenshotPixels(webp, rgb, w, h) || rgb.size() != (size_t)w * h * 3) return false;
    gfx::Surface s;
    s.resize(w, h);
    for (size_t i = 0; i < s.px.size(); i++)
        s.px[i] = (uint16_t)((rgb[i * 3] >> 3) << 11 | (rgb[i * 3 + 1] >> 2) << 5 | rgb[i * 3 + 2] >> 3);
    out = std::move(s);
    return true;
}

bool openBlob(const std::string& blob, std::string& stateZip, std::vector<savezip::File>& saves, std::string& why, std::string* screen) {
    std::vector<savezip::Entry> e;
    if (!savezip::readZip(blob, e, why)) return false;
    stateZip.clear();
    saves.clear();
    if (screen) screen->clear();
    for (auto& x : e) {
        if (x.dir) continue;
        if (x.name == "state.zip") stateZip = x.data;
        else if (x.name == "screen.webp") {
            if (screen) *screen = x.data;
        }
        else if (x.name.rfind("saves/", 0) == 0) saves.push_back({x.name.substr(6), x.data, 0});
    }
    if (stateZip.empty()) return why = "the start state has no state.zip", false;
    return true;
}

namespace {
// a state's zip as its json and state.bin's sections
bool splitState(const std::string& stateZip, std::string& json, std::vector<engine::state::Section>& secs, std::string& why) {
    std::vector<savezip::Entry> e;
    if (!savezip::readZip(stateZip, e, why)) return false;
    std::string bin;
    json.clear();
    for (auto& x : e)
        if (x.name == "state.json") json = x.data;
        else if (x.name == "state.bin") bin = x.data;
    if (json.empty() || bin.empty()) return why = "a keyframe's state has no state.json or state.bin", false;
    engine::state::Refusal r;
    if (!engine::state::parseBin(std::vector<uint8_t>(bin.begin(), bin.end()), secs, r)) return why = r.text, false;
    return true;
}

std::string joinState(const std::string& json, const std::vector<engine::state::Section>& secs) {
    // the zip's file times as the state's own (state.json savedAt): the bytes packZip makes
    std::time_t at = 0;
    if (size_t k = json.find("\"savedAt\":"); k != std::string::npos) at = (std::time_t)std::atoll(json.c_str() + k + 10);
    const std::vector<uint8_t> bin = engine::state::packBin(secs);
    std::vector<savezip::Entry> e;
    e.push_back({"state.json", json, at, false});
    e.push_back({"state.bin", std::string(bin.begin(), bin.end()), at, false});
    return savezip::writeZip(e, true);
}
}  // namespace

std::string keyDelta(const std::string& baseBlob, const std::string& fullBlob, int64_t basePass) {
    std::string why, fullZip, baseZip, json, baseJson;
    std::vector<savezip::File> saves, baseSaves;
    std::vector<engine::state::Section> secs, baseSecs;
    std::string screen;
    if (!openBlob(fullBlob, fullZip, saves, why, &screen) || !splitState(fullZip, json, secs, why)) return {};
    if (!baseBlob.empty() && (!openBlob(baseBlob, baseZip, baseSaves, why) || !splitState(baseZip, baseJson, baseSecs, why))) baseSecs.clear(), baseSaves.clear();
    std::vector<savezip::Entry> e;
    e.push_back({"kf", "base " + std::to_string(basePass) + "\n", 0, false});
    e.push_back({"state.json", json, 0, false});
    // the screen whole, a lossless webp of its own
    if (!screen.empty()) e.push_back({"screen.webp", screen, 0, false});
    // each section against the base's of its tag (the n-th of a tag against the base's n-th)
    std::map<uint32_t, int> seen;
    std::string list;
    for (size_t i = 0; i < secs.size(); i++) {
        const auto& sc = secs[i];
        const int nth = seen[sc.tag]++;
        const engine::state::Section* b = nullptr;
        for (int k = 0, n = 0; k < (int)baseSecs.size(); k++)
            if (baseSecs[(size_t)k].tag == sc.tag && n++ == nth) b = &baseSecs[(size_t)k];
        char mode = 'f';
        std::string data(sc.data.begin(), sc.data.end());
        if (b && b->version == sc.version && b->data == sc.data) mode = 's', data.clear();
        else if (b && b->data.size() == sc.data.size()) {
            mode = 'x';
            for (size_t j = 0; j < data.size(); j++) data[j] = (char)(data[j] ^ (char)b->data[j]);
        }
        char line[96];
        std::snprintf(line, sizeof line, "%08x %u %d %c %zu\n", sc.tag, sc.version, sc.optional ? 1 : 0, mode, sc.data.size());
        list += line;
        if (mode != 's') e.push_back({"sec/" + std::to_string(i), data, 0, false});
    }
    e.push_back({"sections", list, 0, false});
    // the save folder: what changed or came, and what went
    std::map<std::string, const std::string*> before;
    for (auto& f : baseSaves) before[f.path] = &f.data;
    std::string gone;
    for (auto& f : saves) {
        auto it = before.find(f.path);
        if (it == before.end() || *it->second != f.data) e.push_back({"saves/" + f.path, f.data, 0, false});
        if (it != before.end()) before.erase(it);
    }
    for (auto& [p, d] : before) gone += p + "\n";
    if (!gone.empty()) e.push_back({"gone", gone, 0, false});
    return savezip::writeZip(e, true);
}

bool keyApply(const std::string& baseBlob, const std::string& delta, std::string& fullBlob, std::string& why) {
    std::vector<savezip::Entry> e;
    if (!savezip::readZip(delta, e, why)) return false;
    std::string json, list, gone, screen;
    std::map<std::string, std::string> secData, changed;
    bool isDelta = false;
    for (auto& x : e) {
        if (x.dir) continue;
        if (x.name == "kf") isDelta = true;
        else if (x.name == "state.json") json = x.data;
        else if (x.name == "sections") list = x.data;
        else if (x.name == "gone") gone = x.data;
        else if (x.name == "screen.webp") screen = x.data;
        else if (x.name.rfind("sec/", 0) == 0) secData[x.name.substr(4)] = x.data;
        else if (x.name.rfind("saves/", 0) == 0) changed[x.name.substr(6)] = x.data;
    }
    if (!isDelta || json.empty() || list.empty()) return why = "not a keyframe delta", false;
    std::string baseZip, baseJson;
    std::vector<savezip::File> baseSaves;
    std::vector<engine::state::Section> baseSecs;
    if (!baseBlob.empty() && (!openBlob(baseBlob, baseZip, baseSaves, why) || !splitState(baseZip, baseJson, baseSecs, why))) return false;
    std::vector<engine::state::Section> secs;
    std::map<uint32_t, int> seen;
    std::istringstream in(list);
    std::string line;
    for (size_t i = 0; std::getline(in, line); i++) {
        unsigned tag = 0, version = 0;
        int opt = 0;
        char mode = 0;
        size_t size = 0;
        if (std::sscanf(line.c_str(), "%x %u %d %c %zu", &tag, &version, &opt, &mode, &size) != 5) return why = "a keyframe's section list is broken", false;
        const int nth = seen[tag]++;
        const engine::state::Section* b = nullptr;
        for (int k = 0, n = 0; k < (int)baseSecs.size(); k++)
            if (baseSecs[(size_t)k].tag == tag && n++ == nth) b = &baseSecs[(size_t)k];
        engine::state::Section sc;
        sc.tag = tag, sc.version = version, sc.optional = opt != 0;
        if (mode == 's') {
            if (!b || b->data.size() != size) return why = "a keyframe's section " + engine::state::tagName(tag) + " has no base to keep", false;
            sc.data = b->data;
        } else {
            auto it = secData.find(std::to_string(i));
            if (it == secData.end() || it->second.size() != size) return why = "a keyframe's section " + engine::state::tagName(tag) + " is missing", false;
            sc.data.assign(it->second.begin(), it->second.end());
            if (mode == 'x') {
                if (!b || b->data.size() != size) return why = "a keyframe's section " + engine::state::tagName(tag) + " has no base to xor", false;
                for (size_t j = 0; j < size; j++) sc.data[j] ^= b->data[j];
            } else if (mode != 'f') return why = "a keyframe's section mode is unknown", false;
        }
        secs.push_back(std::move(sc));
    }
    std::map<std::string, std::string> files;
    for (auto& f : baseSaves) files[f.path] = f.data;
    std::istringstream g(gone);
    while (std::getline(g, line))
        if (!line.empty()) files.erase(line);
    for (auto& [p, d] : changed) files[p] = d;
    std::vector<savezip::File> saves;
    for (auto& [p, d] : files) saves.push_back({p, d, 0});
    fullBlob = stateBlob(joinState(json, secs), saves, screen);
    return true;
}

void resolveKeyframes(Movie& m, std::string& why) {
    if (m.keyframes.empty()) return;
    if (m.format < 3) {
        // (format 2's whole keyframes, screens and all, were never published: left out)
        why = std::to_string(m.keyframes.size()) + " keyframes of format " + std::to_string(m.format) + " left out";
        m.keyframes.clear();
        return;
    }
    std::string base = m.start == Movie::State ? m.state : std::string();
    for (size_t i = 0; i < m.keyframes.size(); i++) {
        std::string full, w;
        if (!keyApply(base, m.keyframes[i].blob, full, w)) {
            why = "the keyframe of pass " + std::to_string(m.keyframes[i].pass) + " and those after it left out: " + w;
            m.keyframes.resize(i);
            return;
        }
        m.keyframes[i].blob = full;
        base = std::move(full);
    }
}

void deltaKeyframes(Movie& m) {
    std::string base = m.start == Movie::State ? m.state : std::string();
    int64_t basePass = 0;
    for (auto& k : m.keyframes) {
        std::string full = k.blob;
        k.blob = keyDelta(base, full, basePass);
        base = std::move(full);
        basePass = k.pass;
    }
}

std::string dataIdentity(const std::string& dataDir, const std::string& game) {
    namespace fs = std::filesystem;
    std::error_code ec;
    std::string t;
    if (readText(hostPathText(hostFsPath(dataDir) / game / "index.txt"), t)) return "index " + hex64(fnv64(t));
    if (readText(hostPathText(hostFsPath(dataDir) / "index.txt"), t)) return "index " + hex64(fnv64(t));
    // an original folder: its application.def (any case, at most two folders down)
    for (fs::recursive_directory_iterator it(hostFsPath(dataDir), ec), end; it != end && !ec; it.increment(ec)) {
        if (it.depth() > 2) {
            it.disable_recursion_pending();
            continue;
        }
        std::string n = hostPathText(it->path().filename());
        for (auto& c : n) c = (char)std::tolower((unsigned char)c);
        if (n == "application.def" && readText(hostPathText(it->path()), t)) return "def " + hex64(fnv64(t));
    }
    return "";
}

std::string mismatch(const Movie& m, const std::string& dataDir) {
    std::string t;
    const std::string data = dataIdentity(dataDir, m.game);
    // (a data folder this build cannot tell, the page's: nothing said of it)
    if (!m.data.empty() && !data.empty() && data != m.data) t += "the game data is not the one it was recorded with\n";
    if (!m.build.empty() && m.build != buildText()) t += "recorded by " + m.build + ", this is " + buildText() + "\n";
    const char* ts = std::getenv("BLOOMOO_TICKSTEP_MS");
    if ((ts ? std::string(ts) : std::string()) != m.tickstep)
        t += "recorded with the tick step " + (m.tickstep.empty() ? std::string("default") : m.tickstep) + ", this run has " + (ts ? ts : "the default") + "\n";
    if (!t.empty()) t.pop_back();
    return t;
}

std::string buildText() {
#if defined(BLOOMOO_VERSION_TEXT) && defined(BLOOMOO_COMMIT_TEXT)
    return std::string(BLOOMOO_VERSION_TEXT) + " " + BLOOMOO_COMMIT_TEXT;
#else
    return "unknown";
#endif
}

std::string nowText() {
    std::time_t t = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char b[40];
    std::strftime(b, sizeof b, "%Y-%m-%d %H:%M:%S", &tm);
    return b;
}

double wallSeconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// the bindings, one table: the keys, the help line (the overlay's last line, keyHelp)
namespace {
struct Binding {
    int key;
    bool shift;
    Key what;
    const char* help;
};
const Binding kBindings[] = {
    {SDLK_F2, false, Key::Pause, "f2 pause"},
    {SDLK_F3, false, Key::Advance, "f3 step"},
    {SDLK_F4, false, Key::Slow, "f4 slow"},
    {SDLK_F4, true, Key::Relaunch, "shift+f4 relaunch"},
    {SDLK_F5, false, Key::Save, "f5 save slot"},
    {SDLK_F5, true, Key::WriteMovie, "shift+f5 write movie"},
    {SDLK_F6, false, Key::SlotNext, "f6 slot"},
    {SDLK_F6, true, Key::SlotPrev, "shift+f6 slot back"},
    {SDLK_F8, false, Key::Load, "f8 load slot"},
    {SDLK_F9, false, Key::Back1, "f9 back 1s"},
    {SDLK_F9, true, Key::Back5, "shift+f9 back 5s"},
    {SDLK_F10, false, Key::ReadOnly, "f10 read-only"},
    {SDLK_F10, true, Key::Fork, "shift+f10 fork"},
    {SDLK_F12, false, Key::Hud, "f12 hud"},
};
}

Key keyOf(int k, bool shift) {
    for (auto& b : kBindings)
        if (b.key == k && b.shift == shift) return b.what;
    // a shifted key with no binding of its own is the plain one's
    if (shift)
        for (auto& b : kBindings)
            if (b.key == k && !b.shift) return b.what;
    return Key::None;
}

bool ctrlKeys(SDL_Event& ev, std::map<int, std::pair<int, int>>& held) {
    if (ev.type != SDL_EVENT_KEY_DOWN && ev.type != SDL_EVENT_KEY_UP) return false;
    const int sc = (int)ev.key.scancode;
    // the ctrl keys alone: no game's key while a tas runs
    if (ev.key.key == SDLK_LCTRL || ev.key.key == SDLK_RCTRL) return true;
    if (ev.type == SDL_EVENT_KEY_UP) {
        auto it = held.find(sc);
        if (it == held.end()) return false;
        ev.key.key = (SDL_Keycode)it->second.first;
        ev.key.mod = (SDL_Keymod)it->second.second;
        held.erase(it);
        return false;
    }
    if (!(ev.key.mod & SDL_KMOD_CTRL)) return false;
    const int shift = ev.key.mod & SDL_KMOD_SHIFT;
    SDL_Keycode f = SDLK_UNKNOWN;
    int mod = shift;
    switch (ev.key.scancode) {
    case SDL_SCANCODE_1: f = SDLK_F1; break;
    case SDL_SCANCODE_2: f = SDLK_F2; break;
    case SDL_SCANCODE_3: f = SDLK_F3; break;
    case SDL_SCANCODE_4: f = SDLK_F4; break;
    case SDL_SCANCODE_5: f = SDLK_F5; break;
    case SDL_SCANCODE_6: f = SDLK_F6; break;
    case SDL_SCANCODE_7: f = SDLK_F7; break;
    case SDL_SCANCODE_8: f = SDLK_F8; break;
    case SDL_SCANCODE_9: f = SDLK_F9; break;
    case SDL_SCANCODE_0: f = SDLK_F10; break;
    case SDL_SCANCODE_MINUS: f = SDLK_F11; break;
    case SDL_SCANCODE_EQUALS: f = SDLK_F12; break;
    case SDL_SCANCODE_S: f = SDLK_F5, mod = SDL_KMOD_LSHIFT; break;
    case SDL_SCANCODE_E: f = SDLK_F10, mod = 0; break;
    case SDL_SCANCODE_K: f = SDLK_F10, mod = SDL_KMOD_LSHIFT; break;
    default: return false;
    }
    ev.key.key = f;
    ev.key.mod = (SDL_Keymod)mod;
    held[sc] = {(int)f, mod};
    return false;
}

std::string keyHelp(bool playback) {
    // one line an action, the key and what it does in plain words; the ctrl keys stand for the f keys on keyboards
    // without them (ctrlKeys)
    std::vector<std::pair<const char*, const char*>> v;
    if (!playback) {
        v = {{"recording", nullptr},
             {"F2 / Ctrl+2", "pause / go on"},
             {"F3 / Ctrl+3", "one pass on (hold: on and on)"},
             {"F4 / Ctrl+4", "slow motion: 1/2, 1/4, normal"},
             {"F7 (hold)", "fast forward"},
             {"Shift+F4 / Ctrl+Shift+4", "quit and start the game again (relaunch)"},
             {"F5 / Ctrl+5", "save to the slot"},
             {"F6 / Shift+F6", "next / previous slot"},
             {"F8 / Ctrl+8", "load the slot and record on from there"},
             {"F9 / Shift+F9", "go back 1 s / 5 s and record on from there"},
             {"F10 / Ctrl+E", "read-only on / off (a load plays on, no cut)"},
             {"Ctrl+S / Shift+F5", "write the movie to its file"},
             {"display", nullptr},
             {"F12 / Ctrl+=", "tas display: status, full, off"},
             {"F1 / Ctrl+1", "this debug view"}};
    } else {
        v = {{"playback", nullptr},
             {"Space", "pause / play"},
             {"Esc", "play on yourself from here (nothing recorded)"},
             {"F7 (hold)", "fast forward"},
             {"F4 / Ctrl+4", "slow motion: 1/2, 1/4, normal"},
             {"Shift+F10 / Ctrl+K", "record from here into a new file"},
             {"F10 / Ctrl+E", "read-only on / off"},
             {"Ctrl+S / Shift+F5", "write a copy of the movie"},
             {"F5 / F8", "save to / load the slot"},
             {"F6 / Shift+F6", "next / previous slot"},
             // (how a playback starts in enhanced mode: shift on the launcher's or the box's row, or on the drop)
             {"Shift + play tas", "enhanced mode, may not match"},
             {"seeking", nullptr},
             {"Right / Left", "5 s on / back (Shift: 1 s)"},
             {"paused: Right / Left", "one pass on / back"},
             {"F9 / Shift+F9", "back 1 s / 5 s"},
             {"click the bottom bar", "go to that point"},
             {"at the end", nullptr},
             {"Space / Esc", "play on yourself (nothing recorded)"},
             {"another key, a click", "record on from there"},
             {"race", nullptr},
             {"Tab", "race the movie from here (yours left, its right)"},
             {"Tab in a race", "race again from where it started"},
             {"hold Tab 3 s", "back to the playback"},
             {"display", nullptr},
             {"F12 / Ctrl+=", "tas display: status, full, off"},
             {"F1 / Ctrl+1", "this debug view"}};
    }
    // the keys in a column of their own (the debug font is monospaced), what they do after them; a group's name alone
    size_t keyW = 0;
    for (auto& [k, what] : v)
        if (what) keyW = std::max(keyW, std::strlen(k));
    std::string t;
    for (auto& [k, what] : v) {
        if (!t.empty()) t += '\n';
        if (!what) {
            t += std::string("-- ") + k + " --";
            continue;
        }
        t += std::string("  ") + k + std::string(keyW - std::strlen(k) + 2, ' ') + what;
    }
    return t;
}

bool isTasKey(int k) { return keyOf(k, false) != Key::None || k == SDLK_ESCAPE; }

void drawToast(gfx::Surface& pic, const Session& s, uint64_t nowMs) {
    if (nowMs >= s.messageUntil || s.message.empty()) return;
    const std::string& t = s.message;
    const int w = std::min(pic.w - 8, (int)t.size() * 6 + 12), x = (pic.w - w) / 2, y = pic.h - kBarH - 26;
    gfx::fillDebugRect(pic, {x, y, x + w, y + 18}, 0x0000);
    gfx::drawDebugText(pic, x + 6, y + 5, t, 0xffe0);
}

void notePass(Session& s, engine::Runtime& rt, int64_t pass, double hostMs) {
    const auto& in = rt.input();
    s.trail.push_back({in.mouseX(), in.mouseY()});
    while (s.trail.size() > 40) s.trail.pop_front();
    for (int b = 0; b < 3; b++) {
        const bool down = in.buttonDown(b);
        if (down && !s.buttonsBefore[b]) s.clicks.push_back({in.mouseX(), in.mouseY(), b, pass});
        s.buttonsBefore[b] = down;
    }
    while (!s.clicks.empty() && (s.clicks.front().pass + 30 < pass || s.clicks.front().pass > pass)) s.clicks.pop_front();
    s.passMs = s.passMs * 0.9 + hostMs * 0.1;
}

int64_t barPass(const Session& s, int width, int x) {
    const int x0 = 4, x1 = width - 4;
    if (s.movie.length <= 0 || x1 <= x0) return 0;
    const double f = std::clamp((double)(x - x0) / (x1 - x0), 0.0, 1.0);
    return std::min<int64_t>(s.movie.length - 1, (int64_t)(f * s.movie.length));
}

static void put(gfx::Surface& p, int x, int y, uint16_t c) {
    if (x >= 0 && y >= 0 && x < p.w && y < p.h) p.px[(size_t)y * p.w + x] = c;
}

static void ring(gfx::Surface& p, int cx, int cy, int r, uint16_t c) {
    for (int a = 0; a < 64; a++) {
        const double t = a * 6.283185307179586 / 64;
        // (the overlay's own picture: no part of the game, any libm will do)
        put(p, cx + (int)(r * std::cos(t)), cy + (int)(r * std::sin(t)), c);
    }
}

int hudHeight(const Session& s, engine::Runtime& rt, int64_t next, bool fast, uint64_t nowMs) {
    return 4 + 10 * (int)hudLines(s, rt, next, fast, nowMs).size();
}

void drawMouseMarks(gfx::Surface& pic, const Session& s, int64_t next) {
    constexpr uint16_t kRed = 0xf800, kGreen = 0x07e0, kYellow = 0xffe0, kBlue = 0x041f;
    // the mouse's trail, the presses' rings growing over half a second
    for (size_t i = 1; i < s.trail.size(); i++) {
        auto [x0, y0] = s.trail[i - 1];
        auto [x1, y1] = s.trail[i];
        const int n = std::max(std::abs(x1 - x0), std::abs(y1 - y0));
        for (int k = 0; k <= n; k++) put(pic, x0 + (n ? (x1 - x0) * k / n : 0), y0 + (n ? (y1 - y0) * k / n : 0), kYellow);
    }
    for (auto& c : s.clicks) {
        const int64_t age = next - c.pass;
        if (age < 0 || age > 30) continue;
        ring(pic, c.x, c.y, 3 + (int)age, c.button == 0 ? kRed : c.button == 1 ? kBlue : kGreen);
    }
}

void drawHud(gfx::Surface& pic, Session& s, engine::Runtime& rt, int64_t next, bool fast, uint64_t nowMs) {
    constexpr uint16_t kWhite = 0xffff, kBlack = 0x0000, kRed = 0xf800, kGreen = 0x07e0, kYellow = 0xffe0, kGrey = 0x8410;
    const auto lines = hudLines(s, rt, next, fast, nowMs);
    gfx::fillDebugRect(pic, {0, 0, pic.w, 4 + 10 * (int)lines.size()}, kBlack);
    // the mouse's trail and the presses' rings in every hud mode
    drawMouseMarks(pic, s, next);
    for (size_t i = 0; i < lines.size(); i++) {
        uint16_t c = i == 0 && s.mode == Session::Record ? kRed : kWhite;
        // the checks' verdict (hudLines); an enhanced playback's note and its parting in yellow, never the error's red
        if (i == 3) c = s.enhancedForced ? kYellow : s.desyncAt >= 0 ? kRed : kGrey;
        gfx::drawDebugText(pic, 4, 3 + 10 * (int)i, lines[i], c);
    }
    // recording: where the queued moves take the mouse on the next pass
    for (auto it = s.pending.rbegin(); it != s.pending.rend(); ++it)
        if (it->kind == HostEvent::Move) {
            for (int d = -4; d <= 4; d++) put(pic, it->a + d, it->b, kGreen), put(pic, it->a, it->b + d, kGreen);
            break;
        }
    if (s.full) {
        // the buttons and the keys as the game holds them, a press lit brighter for its first passes
        const auto& in = rt.input();
        const int by = inputRowRect(pic.w, pic.h).y0;
        const char* const names[3] = {"L", "R", "M"};
        for (int b = 0; b < 3; b++) {
            const bool down = in.buttonDown(b);
            int fresh = 99;
            for (auto& c : s.clicks)
                if (c.button == b) fresh = (int)(next - c.pass);
            const uint16_t col = down ? (fresh < 6 ? kYellow : kRed) : kGrey;
            gfx::fillDebugRect(pic, {6 + 24 * b, by, 6 + 24 * b + 20, by + 22}, col);
            gfx::drawDebugText(pic, 6 + 24 * b + 7, by + 8, names[b], kBlack);
        }
        std::string keys;
        for (int k = 1; k < 256; k++)
            if (in.keyDown(k)) keys += (keys.empty() ? "" : " ") + std::to_string(k);
        char b[160];
        std::snprintf(b, sizeof b, "keys %s   %.2f ms a pass  %.0f fps", keys.empty() ? "-" : keys.c_str(), s.passMs, s.fps);
        gfx::fillDebugRect(pic, {80, by + 6, 80 + 6 * (int)std::strlen(b) + 6, by + 18}, kBlack);
        gfx::drawDebugText(pic, 83, by + 8, b, kWhite);
        // the input rolls: the movie's lines around the next pass, the moves on the right, the rest left of them
        for (int side = 0; side < 2; side++) {
            const RollRect rr = rollRect(pic.w, side == 0 ? RollKind::Moves : RollKind::Rest);
            const std::vector<RollLine> roll = inputRoll(s.movie, next, side == 0 ? RollKind::Moves : RollKind::Rest);
            if (roll.empty()) continue;
            gfx::fillDebugRect(pic, {rr.x0, rr.y0, rr.x1, rr.y0 + 10 * (int)roll.size() + 5}, kBlack);
            int row = 0;
            for (auto& r : roll) {
                std::string line = std::to_string(r.pass) + " " + r.text;
                if ((int)line.size() > rr.chars) line = line.substr(0, (size_t)rr.chars - 3) + "...";
                gfx::drawDebugText(pic, rr.x0 + 4, rr.y0 + 3 + 10 * row++, line, r.pass < next ? kGrey : r.next ? kYellow : kWhite);
            }
        }
    }
    // the seek bar of a playback: the time, the passes, where the ring can go back to, the pointer's target
    if (s.mode == Session::Play || s.seeking()) {
        const int y0 = pic.h - kBarH, x0 = 4, x1 = pic.w - 4;
        gfx::fillDebugRect(pic, {0, y0, pic.w, pic.h}, kBlack);
        gfx::fillDebugRect(pic, {x0, y0 + 9, x1, y0 + 12}, kGrey);
        const int64_t len = std::max<int64_t>(1, s.movie.length);
        const int at = x0 + (int)((x1 - x0) * std::min<int64_t>(next, len) / len);
        gfx::fillDebugRect(pic, {x0, y0 + 9, at, y0 + 12}, kRed);
        for (auto& p : s.ring) put(pic, x0 + (int)((x1 - x0) * std::min<int64_t>(p.next, len) / len), y0 + 13, kGreen);
        gfx::fillDebugRect(pic, {at - 1, y0 + 7, at + 2, y0 + 14}, kWhite);
        std::string t = playtime(next) + " / " + playtime(s.movie.length) + "   pass " + std::to_string(next) + " / " + std::to_string(s.movie.length);
        if (s.seeking()) t += "   seeking " + std::to_string(s.seekTo);
        if (s.barX >= 0) {
            const int64_t p = barPass(s, pic.w, s.barX);
            t += "   -> " + playtime(p) + " (pass " + std::to_string(p) + ")";
            gfx::fillDebugRect(pic, {s.barX, y0 + 6, s.barX + 1, y0 + 14}, kYellow);
        }
        gfx::drawDebugText(pic, x0, y0 + 0, t, kWhite);
    }
}

std::vector<RollLine> inputRoll(const Movie& m, int64_t next, RollKind kind) {
    // a pass's inputs of the roll's kind
    auto of = [&](const std::vector<engine::HostEvent>& ev) {
        if (kind == RollKind::All) return ev;
        std::vector<engine::HostEvent> v;
        for (auto& e : ev)
            if ((e.kind == engine::HostEvent::Move) == (kind == RollKind::Moves)) v.push_back(e);
        return v;
    };
    // (a pass with none of its kind is passed over, a few thousand at most each way: the roll is drawn every frame)
    constexpr int kScan = 4096;
    std::vector<RollLine> past, r;
    auto at = m.passes.lower_bound(next);
    auto it = at;
    for (int n = 0; (int)past.size() < kRollPast && it != m.passes.begin() && n < kScan; n++) {
        --it;
        if (auto v = of(it->second); !v.empty()) past.push_back({it->first, hudInputs(v), false});
    }
    r.assign(past.rbegin(), past.rend());
    int ahead = 0;
    it = at;
    for (int n = 0; it != m.passes.end() && ahead <= kRollAhead && n < kScan; ++it, n++)
        if (auto v = of(it->second); !v.empty()) r.push_back({it->first, hudInputs(v), ahead++ == 0});
    return r;
}

std::string hudInputs(const std::vector<engine::HostEvent>& ev) {
    if (ev.empty()) return "-";
    if (ev.size() <= kHudInputs) return eventsText(ev);
    return eventsText(std::vector<engine::HostEvent>(ev.begin(), ev.begin() + (long)kHudInputs)) + " +" + std::to_string(ev.size() - kHudInputs) +
           " more";
}

std::vector<std::string> hudLines(const Session& s, engine::Runtime& rt, int64_t pass, bool fast, uint64_t nowMs) {
    std::vector<std::string> l;
    char b[200];
    const char* mode = s.seeking() ? "SEEK" : s.mode == Session::Record ? "REC" : s.mode == Session::Live ? "RACE" : "PLAY";
    std::string speed = fast ? "fast" : s.slow == 1 ? "1x" : "1/" + std::to_string(s.slow);
    std::snprintf(b, sizeof b, "TAS %s%s%s  pass %lld / %lld  %s  %s%s  slot %d", mode, s.enhancedForced ? " ENHANCED" : "", s.readOnly ? " read-only" : "", (long long)pass,
                  (long long)s.movie.length, playtime(pass).c_str(), speed.c_str(), s.paused ? " PAUSED" : "", s.slot);
    l.push_back(b);
    const std::vector<HostEvent>* ev = s.fromMovie() ? s.movie.at(pass) : &s.pending;
    std::string in = ev ? hudInputs(*ev) : "-";
    if (in.size() > 90) in = in.substr(0, 87) + "...";
    std::snprintf(b, sizeof b, "in %s  mouse %d,%d%s%s%s", in.c_str(), rt.input().mouseX(), rt.input().mouseY(), rt.input().buttonDown(0) ? " L" : "",
                  rt.input().buttonDown(1) ? " R" : "", rt.input().buttonDown(2) ? " M" : "");
    l.push_back(b);
    std::snprintf(b, sizeof b, "rand %08x/%llu  lag %llu  loads %llu  rerecords %llu  ring %zu (%zu kB)%s", objects::crtSeed(),
                  (unsigned long long)objects::crtDraws(), (unsigned long long)s.lag, (unsigned long long)s.loads,
                  (unsigned long long)s.movie.rerecords, s.ring.size(), s.ringBytes / 1024, "");
    l.push_back(b);
    // the checks' verdict, a line of its own (drawHud: red, grey): the game's run differs, or only its picture
    if (s.enhancedForced)
        l.push_back(std::string("enhanced: may not match the recording") +
                    (s.desyncAt >= 0 ? "; parts from it at pass " + std::to_string(s.desyncAt) + ": " + s.desyncWhat : ""));
    else if (s.desyncAt >= 0) l.push_back("DESYNC at pass " + std::to_string(s.desyncAt) + ": " + s.desyncWhat);
    else if (s.screenDiffAt >= 0) l.push_back("screen differs from pass " + std::to_string(s.screenDiffAt) + " (the picture's hash only, the game in sync)");
    return l;
}

}
