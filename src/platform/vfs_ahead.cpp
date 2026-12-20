// web: what a scene's scripts can load later and the scenes it can go to, fetched in the background once
// the scene's own files came (the manifest's "rest", "next" and "unresolved" lines, written by assetpack
// from the game's own scripts: formats/reach.h). the engine's reads are untouched: the same order, the
// same waits; this only makes the bytes be there before they are read. the page's queue (web/bundle.js)
// keeps it behind anything the game waits for
#include "platform/vfs.h"

#include "formats/bundle.h"

#include <cstdio>
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <map>
#include <memory>
#include <set>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#ifdef __EMSCRIPTEN_PTHREADS__
#include <emscripten/proxying.h>
#include <emscripten/threading.h>
#endif
#endif

namespace bloomoo::platform {

#if defined(__EMSCRIPTEN__) && !defined(BLOOMOO_WEB_RAWFS)
namespace {
// what of a scene's later files goes into memory (packed bytes); the rest waits in the page's cache
constexpr size_t kRestInMemory = 24u << 20;
// the pieces it goes in (each one of the queue's loads)
constexpr size_t kPieceFiles = 16, kPieceBytes = 1u << 20;

std::string quote(const std::string& s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') o += '\\', o += (char)c;
        else if (c < 0x20) {
            char b[8];
            std::snprintf(b, sizeof b, "\\u%04x", c);
            o += b;
        } else o += (char)c;
    }
    return o + "\"";
}

EM_JS_DEPS(bloomoo_ahead, "$UTF8ToString");
// [{key, req, current}]: the page's background work into its cache only (web/bundle.js, Q.ahead)
// the overlay's ahead line for the page too (Module.aheadNote: the tests read it)
EM_JS(void, jsAheadNote, (const char* s), { Module.aheadNote = UTF8ToString(s); });
EM_JS(void, jsNewScene, (), {
    if (typeof BloomooBundle !== 'undefined' && BloomooBundle.queue) BloomooBundle.queue.newScene();
});
EM_JS(void, jsAhead, (const char* json, int append), {
    if (typeof BloomooBundle === 'undefined' || !BloomooBundle.queue) return;
    var jobs;
    try { jobs = JSON.parse(UTF8ToString(json)); } catch (e) { return; }
    var mine = Module.instanceMark;
    jobs.forEach(function (j) { j.live = function () { return Module.instanceMark === mine; }; });
    BloomooBundle.queue.ahead(jobs, append);
});
}

void Vfs::sceneEntered(const std::string& scene) {
    // the scene came through Runtime::prepared before it became the current one: once is enough
    if (!cache_ || root_ != "data" || scene == entered_) return;
    entered_ = scene;
    aheadBoardsSent_.clear();
    jsNewScene();
    auto un = unresolved_.find(scene);
    auto nx = next_.find(scene);
    size_t nNext = nx == next_.end() ? 0 : nx->second.size(), nBad = un == unresolved_.end() ? 0 : un->second.size();
    if (un != unresolved_.end() && toldUnresolved_.insert(scene).second)
        for (auto& u : un->second) std::printf("prefetch: %s: %s, not fetched ahead\n", scene.c_str(), u.c_str());
    auto fbn = fnext_.find(scene);
    size_t nBoards = fbn == fnext_.end() ? 0 : fbn->second.size();
    auto nf = nofile_.find(scene);
    size_t nNone = nf == nofile_.end() ? 0 : nf->second;
    char b[200];
    std::snprintf(b, sizeof b, "ahead: %zu next scene%s, %zu board%s, %zu goto target%s not resolved, %zu naming nothing", nNext,
                  nNext == 1 ? "" : "s", nBoards, nBoards == 1 ? "" : "s", nBad, nBad == 1 ? "" : "s", nNone);
    aheadNote_ = b;
    jsAheadNote(b);
    static const bool trace = std::getenv("BLOOMOO_TRACE") != nullptr;
    auto sizeOf = [&](const std::string& f) {
        auto sz = sizes_.find(normalize(f));
        return sz == sizes_.end() ? (size_t)0 : sz->second;
    };
    // what of a list neither memory holds nor a request is bringing
    auto wanted = [&](const std::vector<std::string>& list) {
        std::vector<std::string> out;
        for (auto& f : withPixels(list)) {
            std::string k = normalize(f);
            if (files_.count(k) && !heldOrComing(k)) out.push_back(k);
        }
        return out;
    };
    std::string json = "[";
    auto job = [&](const std::string& key, const std::vector<std::string>& files, bool current, bool later = false,
                   bool board = false, bool firstJob = false) {
        std::vector<std::string> want = wanted(files);
        if (want.empty()) return;
        std::vector<std::vector<std::string>> logical;
        json += std::string(json.size() > 1 ? "," : "") + "{\"key\":" + quote(key) + (current ? ",\"current\":1" : "") +
                (later ? ",\"later\":1" : "") + (board ? ",\"board\":1" : "") + (firstJob ? ",\"first\":1" : "") +
                ",\"req\":" + requestJson(want, logical, "") + "}";
    };

    // the current scene's later files, every one of them, the small first (a click's sound before a
    // picture), in pieces so they can take several of the queue's slots: into memory up to its share,
    // past it into the page's cache only (a read of one then comes from there, no network)
    std::vector<std::string> rest;
    auto r = rest_.find(scene);
    if (r != rest_.end()) rest = wanted(withNamed(r->second));
    // less what a board's table names (a cutscene's, a room's): those come with the board's read, its first rows
    // first, or ahead as a board's exits; in these pieces they would be claimed in the order of size, every
    // cutscene's mixed (rikn's CUTSCENKI names every cutscene of the game: 00a_intro's picture waited behind them)
    if (boardFiles_.empty()) boardFiles_ = formats::boardsFiles(boardsNamed_, fileRefs_, sizes_, formats::kNamedAhead);
    std::erase_if(rest, [&](const std::string& f) { return boardFiles_.count(f) > 0; });
    std::stable_sort(rest.begin(), rest.end(), [&](const std::string& a, const std::string& c) { return sizeOf(a) < sizeOf(c); });
    // then the rest of its folder, whatever no script names (the scene with its cnv, ann, arr, img, everything),
    // into the page's cache only, the small first
    size_t named = rest.size();
    {
        std::set<std::string> have(rest.begin(), rest.end());
        if (auto* own = manifest(scene))
            for (auto& f : *own) have.insert(normalize(f));
        std::vector<std::string> more;
        for (auto& f : wanted(sceneFolder(scene)))
            if (!have.count(f)) more.push_back(f);
        std::stable_sort(more.begin(), more.end(), [&](const std::string& a, const std::string& c) { return sizeOf(a) < sizeOf(c); });
        rest.insert(rest.end(), more.begin(), more.end());
    }
    size_t bytes = 0, held = 0;
    std::vector<std::string> piece;
    size_t pieceBytes = 0;
    bool inMemory = true;
    // the pieces into memory are asked for after the ahead jobs are in the page's queue (below): a sure next scene
    // goes before them, and a piece already on its way would hold it back
    std::vector<std::vector<std::string>> memPieces;
    auto flush = [&] {
        if (piece.empty()) return;
        if (inMemory) memPieces.push_back(piece);
        else job(scene + " rest " + std::to_string(bytes), piece, true);
        piece.clear();
        pieceBytes = 0;
    };
    for (size_t i = 0; i < rest.size(); i++) {
        const std::string& f = rest[i];
        size_t n = sizeOf(f);
        bool mem = i < named && bytes + n <= kRestInMemory;
        if (mem != inMemory) flush();
        inMemory = mem;
        bytes += n;
        if (mem) held++;
        piece.push_back(f);
        pieceBytes += n;
        if (piece.size() >= kPieceFiles || pieceBytes >= kPieceBytes) flush();
    }
    flush();
    // the next scenes: what each needs to start, with what the tables among them name (read as it starts:
    // a sequence's sounds), the scene's own gotos first (the manifest's order); then their later files
    // (the other cnvs a next scene lists are boards it may load: what they name comes with its later files;
    // so do the files of its line only names built at run time reach, the "built" line)
    // the boards the scene's own code names (fnext: ric's hills name the arcade room the arcade starts in) after
    // the next scenes' start files, before any later files
    // the next scenes a goto elsewhere leads to (the episode's, a slot's saved scene: "far") go after the boards, and
    // like them only once the near ones' start files came
    std::map<std::string, std::vector<std::string>> startOf;
    auto fa = far_.find(scene);
    size_t nearN = nx == next_.end() ? 0 : fa == far_.end() ? nx->second.size() : std::min(fa->second, nx->second.size());
    // where its __INIT__ goes on by itself ("sure": ric's START to INTRO_1, 4 mb for a scene of 3 s) first, alone on the
    // line ahead of the scene's own later files
    std::set<std::string> sureSet;
    auto su = sure_.find(scene);
    if (su != sure_.end() && nx != next_.end())
        for (auto& n : su->second)
            if (std::find(nx->second.begin(), nx->second.end(), n) != nx->second.end() && sureSet.insert(n).second) {
                std::vector<std::string> own, built;
                sceneSplit(n, sceneFetch(n, ""), own, built);
                // its own start files only: what names built at run time reach comes with its later files
                startOf[n] = withNamedTables(own);
                job(n, startOf[n], false, false, false, true);
            }
    if (nx != next_.end())
        for (size_t i = 0; i < nearN; i++) {
            auto& n = nx->second[i];
            if (sureSet.count(n)) continue;
            std::vector<std::string> own, built;
            sceneSplit(n, sceneFetch(n, ""), own, built);
            // and, behind them, what names built at run time reach: its start does not wait for those, but a scene
            // may read them right away (rikn's MENUSLOTY its "BKG"+n backgrounds)
            startOf[n] = withNamedTables(own);
            startOf[n].insert(startOf[n].end(), built.begin(), built.end());
            job(n, startOf[n], false);
        }
    auto fb = fnext_.find(scene);
    if (fb != fnext_.end())
        for (auto& b : fb->second) job(b, withNamed({b}), false, false, true);
    if (nx != next_.end())
        for (size_t i = nearN; i < nx->second.size(); i++) {
            auto& n = nx->second[i];
            if (sureSet.count(n)) continue;
            std::vector<std::string> own, built;
            sceneSplit(n, sceneFetch(n, ""), own, built);
            startOf[n] = withNamedTables(own);
            startOf[n].insert(startOf[n].end(), built.begin(), built.end());
            job(n, startOf[n], false, false, true);
        }
    // the near ones' later files and folders (one hop: the scenes the current one's own code goes to, and where its
    // __INIT__ goes on by itself); a far one (a slot's saved scene, the episode's gotos: rikn's MENUSLOTY names every
    // scene of the game) only its start files, so a menu does not bring the whole game (only the scenes directly
    // linked to the current scene)
    if (nx != next_.end()) {
        for (size_t i = 0; i < nx->second.size(); i++) {
            auto& n = nx->second[i];
            if (i >= nearN && !sureSet.count(n)) continue;
            std::set<std::string> start(startOf[n].begin(), startOf[n].end());
            std::vector<std::string> later;
            for (auto& f : withNamed(sceneFetch(n, "")))
                if (!start.count(f)) later.push_back(f);
            auto nr = rest_.find(n);
            if (nr != rest_.end())
                for (auto& f : withNamed(nr->second)) later.push_back(f);
            // and the rest of its folder: the whole scene ahead
            for (auto& f : sceneFolder(n))
                if (!start.count(f)) later.push_back(f);
            if (!later.empty()) job(n + " rest", later, false, true);
        }
    }
    json += "]";
    if (trace)
        std::fprintf(stderr, "vfs: %s entered: %zu files for later (%zu into memory), %zu next scenes\n", scene.c_str(), rest.size(),
                     held, nNext);
    runtimeNext_.clear();
    lastRead_.clear();
    jsAhead(json.c_str(), 0);
    // the boards read since the last scene came put their exits first again: the list above replaced them, and a
    // scene that began before its start request was through (the 3 s hold) read its room's board before this ran
    // (ric's krolewna: its exits never went, smok waited 1.4 s when the room was left 38 s later)
    {
        std::vector<std::string> again;
        again.swap(boardsSince_);
        for (auto& b : again) {
            boardsSent_.erase(b);
            boardRead(b);
        }
        boardsSince_.clear();
    }
    // the tables read since the last scene came send their files again, at the front of the scene's later files
    // (Q.newScene dropped them with the last scene's: rikn's 00a_intro, read in CUTSCENKI's hold), before the pieces
    // below claim them
    {
        std::vector<std::string> again;
        {
            std::lock_guard<std::mutex> l(bundleLock_);
            again.swap(tablesSince_);
            for (auto& t : again) refsFetched_.erase(t);
        }
        resending_ = true;
        for (auto& t : again) sendForRefs(t);
        resending_ = false;
    }
    for (auto& p : memPieces) prefetch(p, nullptr, true);
}

std::vector<std::string> Vfs::sceneFolder(const std::string& scene) const {
    // each scene's folder: where its cnv lies (its manifest line's first cnv)
    if (sceneDirs_.empty()) sceneDirs_ = formats::sceneDirs(manifest_, sceneNames_);
    std::vector<std::string> out;
    // a folder that holds another scene's folder below it is no scene's own (the episode's): nothing
    std::string prefix = formats::ownFolder(sceneDirs_, scene);
    if (prefix.empty()) return out;
    for (auto it = files_.lower_bound(prefix); it != files_.end() && it->first.compare(0, prefix.size(), prefix) == 0; ++it)
        out.push_back(it->first);
    return out;
}

void Vfs::aheadBoards(const std::string& scene, const std::function<std::vector<std::string>(const std::vector<std::string>&)>& peek) {
    if (scene != entered_ || !cache_ || root_ != "data") return;
    auto nx = next_.find(scene);
    if (nx == next_.end()) return;
    if (sceneDirs_.empty()) (void)sceneFolder(scene);
    std::string json = "[";
    for (auto& n : nx->second) {
        auto ib = initBoards_.find(n);
        auto d = sceneDirs_.find(n);
        if (ib == initBoards_.end() || d == sceneDirs_.end()) continue;
        std::vector<std::string> watch;
        for (auto& v : ib->second) watch.push_back(v.find(' ') == std::string::npos ? "var " + v : v);
        for (auto& v : peek(watch)) {
            if (v.empty() || v.find_first_of("\\/.") != std::string::npos) continue;
            std::string b = normalize(d->second + "/" + v + ".cnv");
            if (!files_.count(b) || !aheadBoardsSent_.insert(b).second) continue;
            // what the room reads first, then the rest of what the board names (its folder, its music)
            std::vector<std::string> list;
            if (auto it = boardFirst_.find(b); it != boardFirst_.end()) list = it->second;
            for (auto& f : withNamed({b})) list.push_back(f);
            std::vector<std::string> want;
            std::set<std::string> seen;
            for (auto& f : withPixels(list)) {
                std::string k = normalize(f);
                if (files_.count(k) && !heldOrComing(k) && seen.insert(k).second) want.push_back(k);
            }
            if (want.empty()) continue;
            std::vector<std::vector<std::string>> logical;
            json += std::string(json.size() > 1 ? "," : "") + "{\"key\":" + quote(n + " board " + b) + ",\"req\":" +
                    requestJson(want, logical, "") + "}";
            std::printf("prefetch: %s: %s's board %s (%s), fetched ahead\n", scene.c_str(), n.c_str(), b.c_str(), v.c_str());
        }
    }
    json += "]";
    // with the next scenes' start files, ahead of the later files still to go (Q.ahead append 1)
    if (json.size() > 2) jsAhead(json.c_str(), 1);
}

void Vfs::readTargets(const std::string& scene, const std::vector<std::string>& values) {
    if (scene != entered_ || !cache_ || root_ != "data") return;
    std::string all;
    for (auto& v : values) all += v + '\n';
    if (all == lastRead_) return;
    lastRead_ = all;
    auto upper = [](std::string x) {
        for (auto& c : x) c = (char)std::toupper((unsigned char)c);
        return x;
    };
    std::map<std::string, std::string> scenes;  // upper -> as the manifest names it
    for (auto& [name, files] : manifest_) scenes[upper(name)] = name;
    auto nx = next_.find(scene);
    // what is fetched ahead anyway, soon: the near next scenes (the scene's own gotos) and the sure ones. a far one
    // (a menu's chapters, 125 mb of start files in riu's MENUGLOWNE) a value read here names is where the save's game
    // goes on: its start goes first, ahead of the other far ones (riu's chapter 2 waited 4 s at the menu)
    std::set<std::string> known;
    if (nx != next_.end()) {
        auto fa = far_.find(scene);
        size_t nearN = fa == far_.end() ? nx->second.size() : std::min(fa->second, nx->second.size());
        for (size_t i = 0; i < nearN; i++) known.insert(upper(nx->second[i]));
        auto su = sure_.find(scene);
        if (su != sure_.end())
            for (auto& n : su->second) known.insert(upper(n));
    }
    std::vector<std::string> fresh;
    for (auto& v : values) {
        std::string t = upper(v);
        auto st = startOf_.find(t);
        if (st != startOf_.end()) t = upper(st->second);
        auto it = scenes.find(t);
        if (it == scenes.end() || !sceneNames_.count(it->second)) {
            if (!t.empty() && toldRead_.insert(scene + "\t" + t).second)
                std::printf("prefetch: %s: read \"%s\", which names no scene, not fetched ahead\n", scene.c_str(), v.c_str());
            continue;
        }
        if (t == upper(scene) || known.count(t) || !runtimeNext_.insert(t).second) continue;
        fresh.push_back(it->second);
    }
    if (fresh.empty()) return;
    std::string json = "[";
    auto job = [&](const std::string& key, const std::vector<std::string>& files, bool later) {
        std::vector<std::string> want;
        for (auto& f : withPixels(files)) {
            std::string k = normalize(f);
            if (files_.count(k) && !heldOrComing(k)) want.push_back(k);
        }
        if (want.empty()) return;
        std::vector<std::vector<std::string>> logical;
        json += std::string(json.size() > 1 ? "," : "") + "{\"key\":" + quote(key) + (later ? ",\"later\":1" : "") +
                ",\"req\":" + requestJson(want, logical, "") + "}";
    };
    std::map<std::string, std::vector<std::string>> startOf;
    for (auto& n : fresh) {
        std::printf("prefetch: %s: read at run time: %s, fetched ahead\n", scene.c_str(), n.c_str());
        startOf[n] = withNamedTables(sceneFetch(n, ""));
        job(n, startOf[n], false);
    }
    for (auto& n : fresh) {
        std::set<std::string> start(startOf[n].begin(), startOf[n].end());
        std::vector<std::string> later;
        for (auto& f : withNamed(sceneFetch(n, "")))
            if (!start.count(f)) later.push_back(f);
        auto nr = rest_.find(n);
        if (nr != rest_.end())
            for (auto& f : withNamed(nr->second)) later.push_back(f);
        for (auto& f : sceneFolder(n))
            if (!start.count(f)) later.push_back(f);
        if (!later.empty()) job(n + " rest", later, true);
    }
    json += "]";
    char b[200];
    auto un = unresolved_.find(scene);
    auto fbn = fnext_.find(scene);
    std::snprintf(b, sizeof b, "ahead: %zu next scenes, %zu boards, %zu read at run time, %zu goto targets not resolved",
                  nx == next_.end() ? (size_t)0 : nx->second.size(), fbn == fnext_.end() ? (size_t)0 : fbn->second.size(),
                  runtimeNext_.size(), un == unresolved_.end() ? (size_t)0 : un->second.size());
    aheadNote_ = b;
    jsAheadNote(b);
    // 3: the start files at the front of what is still to go, the same scene's job there taken out
    jsAhead(json.c_str(), 3);
}
void Vfs::boardRead(const std::string& logical) const {
#ifdef __EMSCRIPTEN_PTHREADS__
    // the page's queue lives on the main thread
    if (!emscripten_is_main_runtime_thread()) {
        toMainThread([](void* a) {
            std::unique_ptr<std::string> s(static_cast<std::string*>(a));
            vfs().boardRead(*s);
        },
            new std::string(logical));
        return;
    }
#endif
    auto fb = fnext_.find(logical);
    if (fb == fnext_.end() || !cache_ || root_ != "data" || !boardsSent_.insert(logical).second) return;
    boardsSince_.push_back(logical);
    std::string json = "[";
    for (auto& b : fb->second) {
        std::vector<std::string> want;
        for (auto& f : withPixels(withNamed({b}))) {
            std::string k = normalize(f);
            if (files_.count(k) && !heldOrComing(k)) want.push_back(k);
        }
        if (want.empty()) continue;
        std::vector<std::vector<std::string>> logicalOf;
        json += std::string(json.size() > 1 ? "," : "") + "{\"key\":" + quote(b) + ",\"req\":" +
                requestJson(want, logicalOf, "") + "}";
    }
    json += "]";
    static const bool trace = std::getenv("BLOOMOO_TRACE") != nullptr;
    if (trace) std::fprintf(stderr, "vfs: board %s: %zu boards ahead\n", logical.c_str(), fb->second.size());
    if (json.size() > 2) jsAhead(json.c_str(), 2);
}
#else
void Vfs::sceneEntered(const std::string&) {}
void Vfs::readTargets(const std::string&, const std::vector<std::string>&) {}
void Vfs::aheadBoards(const std::string&, const std::function<std::vector<std::string>(const std::vector<std::string>&)>&) {}
void Vfs::boardRead(const std::string&) const {}
#endif

}
