#include "platform/vfs.h"

#include "engine/perf.h"
#include "formats/bundle.h"
#include "formats/cnvpack.h"
#include "formats/wavsnd.h"
#include "formats/webpframes.h"
#include "platform/board.h"
#include "platform/games.h"
#include "platform/hostpath.h"
#include "platform/isofs.h"
#include "platform/jobs.h"

#include <algorithm>
#include <condition_variable>
#include <cstdio>
#include <list>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <emscripten/fetch.h>
#include <emscripten/threading.h>
#ifdef __EMSCRIPTEN_PTHREADS__
#include <emscripten/proxying.h>
#endif
#include <cstdlib>
#include <cstring>
#endif

namespace fs = std::filesystem;

namespace bloomoo::platform {

#ifdef __EMSCRIPTEN_PTHREADS__
void toMainThread(void (*f)(void*), void* arg) {
    static em_proxying_queue* q = em_proxying_queue_create();
    emscripten_proxy_async(q, emscripten_main_runtime_thread_id(), f, arg);
}
#endif

// in-memory copies of fetched files, newest at the front of `order`
struct Vfs::Cache {
    CheckedMutex lock;
    std::map<std::string, std::pair<std::shared_ptr<const std::string>, std::list<std::string>::iterator>> files;
    std::list<std::string> order;
    size_t bytes = 0;
    static constexpr size_t kCap = 192u << 20;

    std::shared_ptr<const std::string> get(const std::string& key) {
        std::lock_guard<CheckedMutex> l(lock);
        auto it = files.find(key);
        if (it == files.end()) return nullptr;
        order.splice(order.begin(), order, it->second.second);
        return it->second.first;
    }
    void put(const std::string& key, std::string data) {
        std::lock_guard<CheckedMutex> l(lock);
        if (files.count(key)) return;
        bytes += data.size();
        order.push_front(key);
        files[key] = {std::make_shared<const std::string>(std::move(data)), order.begin()};
        while (bytes > kCap && order.size() > 1) {
            auto& last = order.back();
            bytes -= files[last].first->size();
            files.erase(last);
            order.pop_back();
        }
    }
    bool has(const std::string& key) {
        std::lock_guard<CheckedMutex> l(lock);
        return files.count(key) > 0;
    }

    // files a request is bringing; readers wait for them instead of asking again
    std::set<std::string> arriving;
    CheckedCondition cv;
    bool claim(const std::string& key) {
        std::lock_guard<CheckedMutex> l(lock);
        if (files.count(key) || arriving.count(key)) return false;
        arriving.insert(key);
        return true;
    }
    void land(const std::string& key, std::string data) {
        put(key, std::move(data));
        drop(key);
    }
    void drop(const std::string& key) {
        {
            std::lock_guard<CheckedMutex> l(lock);
            arriving.erase(key);
        }
        cv.notify_all();
    }
    bool pending(const std::string& key) {
        std::lock_guard<CheckedMutex> l(lock);
        return arriving.count(key) > 0;
    }
    // out of memory again (Vfs::forget)
    void forget(const std::string& key) {
        std::lock_guard<CheckedMutex> l(lock);
        auto it = files.find(key);
        if (it == files.end()) return;
        bytes -= it->second.first->size();
        order.erase(it->second.second);
        files.erase(it);
    }
};

Vfs& vfs() {
    static Vfs v;
    return v;
}

// NTFS compares names through its upcase table: the A functions' names are the system code
// page's (cp1250 on the Polish systems these games are for), so a cp1250 capital and its small
// letter name one file, as A-Z and a-z do
static unsigned char cp1250Lower(unsigned char c) {
    if (c >= 'A' && c <= 'Z') return (unsigned char)(c + 0x20);
    switch (c) {
    case 0x8a: case 0x8c: case 0x8d: case 0x8e: case 0x8f: return (unsigned char)(c + 0x10);
    case 0xa3: return 0xb3;
    case 0xa5: return 0xb9;
    case 0xaa: return 0xba;
    case 0xaf: return 0xbf;
    case 0xbc: return 0xbe;
    default: break;
    }
    if (c >= 0xc0 && c <= 0xde && c != 0xd7) return (unsigned char)(c + 0x20);
    return c;
}

std::string Vfs::normalize(const std::string& path) {
    std::string out;
    out.reserve(path.size());
    for (char c : path) {
        if (c == '\\') c = '/';
        if (c == '/' && (out.empty() || out.back() == '/')) continue;
        out += (char)cp1250Lower((unsigned char)c);
    }
    // drop "./" segments
    std::string res;
    size_t i = 0;
    while (i < out.size()) {
        size_t j = out.find('/', i);
        if (j == std::string::npos) j = out.size();
        std::string seg = out.substr(i, j - i);
        if (seg == "..") {
            size_t k = res.rfind('/');
            res = (k == std::string::npos) ? "" : res.substr(0, k);
        } else if (!seg.empty() && seg != ".") {
            if (!res.empty()) res += '/';
            res += seg;
        }
        i = j + 1;
    }
    return res;
}

static std::optional<std::string> readHostFile(const std::string& p) {
    engine::PerfScope ps(engine::PerfRead);
    std::FILE* f = openHostFile(p, "rb");
    if (!f) return std::nullopt;
    std::string out;
    if (std::fseek(f, 0, SEEK_END) == 0) {
        long n = std::ftell(f);
        if (n > 0) {
            out.resize((size_t)n);
            std::fseek(f, 0, SEEK_SET);
            out.resize(std::fread(out.data(), 1, (size_t)n, f));
        }
    }
    std::fclose(f);
    return out;
}

#ifdef __EMSCRIPTEN__
// main thread: the page's patient download (web/net.js), the frames go on meanwhile. a dropped line,
// a busy server or a short body is tried again until the file comes whole; null for a 404 of a
// file nobody named (known, or one of the page's listed indexes), at once
EM_JS_DEPS(bloomoo_get, "$UTF8ToString,$stringToNewUTF8,malloc");
EM_ASYNC_JS(char*, jsGet, (const char* url, double size, int known, int* len), {
    var u = UTF8ToString(url), mine = Module.instanceMark, b = null;
    var live = function () { return Module.instanceMark === mine; };
    // a file the game waits for this moment: first in line (web/bundle.js's queue), the background waits
    var o = { size: size >= 0 ? size : undefined, known: !!known, live: live };
    if (self.BloomooBundle && BloomooBundle.queue) b = await BloomooBundle.queue.urgent(u, o);
    else if (self.BloomooNet) b = await BloomooNet.get(u, o);
    else try { var r = await fetch(u); if (r.ok) b = new Uint8Array(await r.arrayBuffer()); } catch (e) {}
    // a game that ended meanwhile: what came is not for the memory the next one runs in
    if (!live()) return new Promise(function () {});
    if (!b) return 0;
    var p = _malloc(b.length || 1);
    if (!p) return 0;
    new Uint8Array(wasmMemory.buffer).set(b, p);
    new DataView(wasmMemory.buffer).setInt32(len, b.length, true);
    return p;
});

// a worker thread: a synchronous fetch, again after a pause until a whole answer, the same rules as
// net.js. the engine's script is a blob url there, so a data url is made whole from the page's place
// (read on the main thread as the data is mounted, before any worker reads)
static std::string gPageBase;
static double pauseMs(int n, double after) {
    double d = std::min(8000.0, 250.0 * (double)(1u << std::min(n, 10)));
    d = d / 2 + (double)std::rand() / RAND_MAX * d / 2;
    return std::max(d, std::min(after, 60000.0));
}
static double retryAfter(emscripten_fetch_t* f) {
    size_t n = emscripten_fetch_get_response_headers_length(f);
    if (!n) return 0;
    std::string h(n + 1, '\0');
    emscripten_fetch_get_response_headers(f, h.data(), n + 1);
    for (auto& c : h) c = (char)std::tolower((unsigned char)c);
    size_t at = h.find("retry-after:");
    if (at == std::string::npos) return 0;
    return std::atof(h.c_str() + at + 12) * 1000;
}
static std::optional<std::string> fetchSync(const std::string& path, long long size, bool known) {
    std::string url = path.find("://") == std::string::npos ? gPageBase + path : path;
    // the page's note goes by this
    int note = (int)(std::hash<std::string>{}(path) & 0x7fffffff);
    for (int n = 0;; n++) {
        emscripten_fetch_attr_t attr;
        emscripten_fetch_attr_init(&attr);
        std::strcpy(attr.requestMethod, "GET");
        attr.attributes = EMSCRIPTEN_FETCH_LOAD_TO_MEMORY | EMSCRIPTEN_FETCH_SYNCHRONOUS;
        emscripten_fetch_t* f = emscripten_fetch(&attr, url.c_str());
        int status = f ? f->status : 0;
        double after = f && (status == 429 || status == 503) ? retryAfter(f) : 0;
        bool whole = status == 200 && (size < 0 || (long long)f->numBytes == size);
        std::optional<std::string> out;
        if (whole) out = std::string(f->data, (size_t)f->numBytes);
        if (f) emscripten_fetch_close(f);
        bool again = !whole && (status == 0 || status == 200 || status == 408 || status == 429 || status >= 500 || (status == 404 && known));
        if (whole && n >= 6) MAIN_THREAD_ASYNC_EM_ASM({ if (self.BloomooNet) BloomooNet.came('sync:' + $0); }, note);
        if (!again) return out;
        // a short body that said it was whole: a cache's old copy, past the caches from now on
        if (status == 200 && url.find("fresh=") == std::string::npos) url += (url.find('?') == std::string::npos ? "?" : "&") + std::string("fresh=1");
        if (n + 1 == 6) MAIN_THREAD_ASYNC_EM_ASM({ if (self.BloomooNet) BloomooNet.failed('sync:' + $0, 6); }, note);
        emscripten_thread_sleep(pauseMs(n, after));
    }
}

static std::optional<std::string> fetchUrl(const std::string& url, long long size = -1, bool known = false) {
    if (!emscripten_is_main_runtime_thread()) return fetchSync(url, size, known);
    int len = 0;
    char* buf = jsGet(url.c_str(), (double)size, known ? 1 : 0, &len);
    if (!buf) return std::nullopt;
    std::string s(buf, (size_t)len);
    std::free(buf);
    return s;
}
#endif

std::optional<std::string> Vfs::readRaw(const std::string& path) {
#if defined(__EMSCRIPTEN__) && !defined(BLOOMOO_WEB_RAWFS)
    return fetchUrl(path);
#else
    return readHostFile(path);
#endif
}

void Vfs::scan(const std::string& dir, const std::string& rel) {
    std::error_code ec;
    for (auto& e : fs::directory_iterator(hostFsPath(dir), ec)) {
        std::string name = e.path().filename().string();
        std::string r = rel.empty() ? name : rel + "/" + name;
        if (e.is_directory()) scan(hostPathText(e.path()), r);
        else files_[normalize(r)] = r;
    }
}

// the stored name of a wav.snd entry: no file of a folder or an image starts so
static const char kWavSnd[] = "\x01wav.snd/";

struct Vfs::WavSnd {
    std::unique_ptr<iso::Source> src;
    std::map<std::string, formats::WavSndEntry> entries;  // its name, normalized
};

void Vfs::addWavSnd() {
    wavSnd_.reset();
    std::string stored;
    for (auto& [n, st] : files_)
        if (n == "wavs/wav.snd") stored = st;
    if (stored.empty()) return;
    auto w = std::make_shared<WavSnd>();
    std::string why;
    if (image_) {
        auto it = imageAt_.find(stored);
        if (it == imageAt_.end()) return;
        w->src = iso::sub(*image_, image_->entries()[it->second]);
    } else {
        w->src = iso::openFile(root_ + "/" + stored, why);
    }
    if (!w->src) return;
    std::vector<formats::WavSndEntry> list;
    iso::Source* src = w->src.get();
    if (!formats::wavSndEntries(src->size(), [src](uint64_t at, void* to, size_t n) { return src->readAt(at, to, n); }, list)) {
        std::fprintf(stderr, "vfs: %s is no sound archive, its sounds are missing\n", stored.c_str());
        return;
    }
    // the installer writes each next to the archive; a wav the folder has already is that one
    const std::string dir = "wavs/";
    size_t added = 0;
    for (auto& e : list) {
        const std::string n = normalize(dir + e.name);
        if (files_.count(n)) continue;
        files_[n] = kWavSnd + normalize(e.name);
        w->entries[normalize(e.name)] = e;
        added++;
    }
    if (added) wavSnd_ = std::move(w);
}

bool Vfs::mountImage(const std::string& path) {
    std::string why;
    auto src = iso::openFile(path, why);
    auto img = std::make_shared<iso::Image>();
    if (!src || !img->open(std::move(src), why)) {
        std::fprintf(stderr, "vfs: %s: %s\n", path.c_str(), why.c_str());
        return false;
    }
    const auto& list = img->entries();
    // the game's folder: the one dane/ lies in, nearest the top (discid.h identify's root), as a zip of a game's
    // folder has it under its own name; the files are the engine's by their paths from there
    std::string root;
    bool found = false;
    for (const iso::Entry& e : list) {
        const std::string n = normalize(e.path);
        if (e.dir || (n != "dane/application.def" && (n.size() <= 21 || n.compare(n.size() - 21, 21, "/dane/application.def") != 0))) continue;
        const std::string r = n.substr(0, n.size() - 20);
        if (!found || r.size() < root.size()) root = r, found = true;
    }
    if (!root.empty()) {
        std::fprintf(stderr, "vfs: %s: the game's folder is %s\n", path.c_str(), root.c_str());
    }
    for (size_t i = 0; i < list.size(); i++) {
        if (list[i].dir) continue;
        const std::string n = normalize(list[i].path);
        if (n.compare(0, root.size(), root) != 0) continue;
        files_[n.substr(root.size())] = list[i].path;
        imageAt_[list[i].path] = i;
    }
    image_ = std::move(img);
    addWavSnd();
    return true;
}

bool Vfs::mountedAs(const std::string& root, const Game& game) const {
    return !root_.empty() && root_ == root && dataDir_ == game.dataDir && cnvPack_ == game.cnvPack();
}

bool Vfs::mount(const std::string& root, const Game* game) {
    if (!game) game = &currentGame();
    mounts_++;
    root_ = root;
    dataDir_ = game->dataDir;
    cnvPack_ = game->cnvPack();
    std::string home = dataDir_.empty() ? root : root + "/" + dataDir_;
    files_.clear();
    pixelsOf_.clear();
    hashes_.clear();
    packed_.clear();
    rest_.clear();
    next_.clear();
    fnext_.clear();
    nofile_.clear();
    far_.clear();
    sure_.clear();
    boardsSent_.clear();
    boardsSince_.clear();
    unresolved_.clear();
    watch_.clear();
    initBoards_.clear();
    initLoads_.clear();
    boardFirst_.clear();
    sceneDirs_.clear();
    startOf_.clear();
    sceneNames_.clear();
    toldRead_.clear();
    entered_.clear();
    aheadNote_.clear();
    packedReady_ = false;
    image_.reset();
    imageAt_.clear();
    wavSnd_.reset();
#ifdef BLOOMOO_WEB_RAWFS
    // tools/webdiff.sh's build for node: a raw game folder read straight, as on the desktop
    scan(root, "");
    addWavSnd();
    return true;
#endif
#ifdef __EMSCRIPTEN__
    // the page's disc (web/disc.js): read in place, no index, no manifest, nothing fetched ahead
    if (iso::isWebDisc(root)) return mountImage(root);
#else
    {
        std::error_code ec;
        if (fs::is_regular_file(hostFsPath(root), ec)) return mountImage(root);
    }
#endif
    std::optional<std::string> idx;
#ifdef __EMSCRIPTEN__
    if (gPageBase.empty() && emscripten_is_main_runtime_thread()) {
        char* b = (char*)EM_ASM_PTR({ return stringToNewUTF8(typeof location !== 'undefined' ? new URL('.', location.href).href : ''); });
        if (b) gPageBase = b;
        std::free(b);
    }
    idx = fetchUrl(home + "/index.txt");
    // the page's corner readout and cache pruning go by it too: no second download for them
    if (idx) EM_ASM({ if (Module.dataIndex) Module.dataIndex(UTF8ToString($0)); }, idx->c_str());
#else
    idx = readHostFile(home + "/index.txt");
    // a flat packed folder: one game, its index at the top
    if (!idx) idx = readHostFile(root + "/index.txt");
#endif
    if (idx) {
        std::istringstream ss(*idx);
        std::string line;
        while (std::getline(ss, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            size_t t = line.find('\t');
            if (t == std::string::npos) continue;
            size_t t2 = line.find('\t', t + 1);
            std::string stored = line.substr(t + 1, t2 == std::string::npos ? std::string::npos : t2 - t - 1);
            files_[normalize(line.substr(0, t))] = stored;
            {
                // ~pixels/<game>/<path>: the pixels another game's copy of <path> holds
                std::string k = normalize(line.substr(0, t));
                size_t g = k.compare(0, 8, "~pixels/") == 0 ? k.find('/', 8) : std::string::npos;
                if (g != std::string::npos) pixelsOf_[k.substr(g + 1)].push_back(k);
            }
            if (t2 != std::string::npos) sizes_[normalize(line.substr(0, t))] = (size_t)std::atoll(line.c_str() + t2 + 1);
            // the web build's content hash: part of each data url, so a changed file is not
            // taken from the browser's cache
            size_t t3 = t2 == std::string::npos ? t2 : line.find('\t', t2 + 1);
            if (t3 != std::string::npos) hashes_[stored] = line.substr(t3 + 1);
        }
#ifdef __EMSCRIPTEN__
        cache_ = std::make_shared<Cache>();
        if (auto man = fetchUrl(home + "/manifest.txt")) {
            std::istringstream ms(*man);
            std::string line, lastEpisode;
            // a manifest with "pixels" lines says which copy each stub reads; the same path is the guess without
            bool pixelLines = false;
            while (std::getline(ms, line)) {
                std::vector<std::string> cols;
                size_t a = 0, b;
                while ((b = line.find('\t', a)) != std::string::npos) {
                    cols.push_back(line.substr(a, b - a));
                    a = b + 1;
                }
                cols.push_back(line.substr(a));
                if (cols.size() < 2) continue;
                if (cols[0] == "start") {
                    boot_.push_back({cols[0], cols[1]});
                    // the line after its episode's
                    if (!lastEpisode.empty()) {
                        std::string up = lastEpisode;
                        for (auto& c : up) c = (char)std::toupper((unsigned char)c);
                        startOf_[up] = cols[1];
                    }
                    continue;
                }
                if (cols[0] == "episode") lastEpisode = cols[1];
                if (cols[0] == "scene") sceneNames_.insert(cols[1]);
                std::vector<std::string> rest(cols.begin() + 2, cols.end());
                // a static host's start packs: the page's own to read (web/bundle.js)
                if (cols[0] == "pack") continue;
                // what the page fetches ahead by (vfs_ahead.cpp)
                if (cols[0] == "rest") {
                    rest_[cols[1]] = std::move(rest);
                    continue;
                }
                // what of a scene's line only names built at run time reach (Vfs::sceneSplit)
                if (cols[0] == "built") {
                    built_[cols[1]].insert(rest.begin(), rest.end());
                    builtOrder_[cols[1]] = rest;
                    continue;
                }
                if (cols[0] == "next") {
                    next_[cols[1]] = std::move(rest);
                    continue;
                }
                // goto targets that name nothing of the game (assetpack): for the log only
                if (cols[0] == "nofile") {
                    nofile_[cols[1]] = rest.size();
                    continue;
                }
                if (cols[0] == "sure") {
                    sure_[cols[1]] = std::move(rest);
                    continue;
                }
                if (cols[0] == "far") {
                    if (cols.size() >= 3) far_[cols[1]] = (size_t)std::atoll(cols[2].c_str());
                    continue;
                }
                if (cols[0] == "fnext") {
                    for (auto& b : rest) boardsNamed_.insert(b);
                    // two lines for one table or board (its exits, a board a script's literal names) add up
                    auto& v = fnext_[cols[1]];
                    for (auto& b : rest)
                        if (std::find(v.begin(), v.end(), b) == v.end()) v.push_back(b);
                    continue;
                }
                // a stub and the earlier game's copy its pixels lie in, whatever that copy's own path (ric's
                // telep_podworko/kurator.ann in riwc's podworko/kurator.ann): the copy comes beside the stub
                if (cols[0] == "pixels") {
                    if (!pixelLines) pixelsOf_.clear(), pixelLines = true;
                    std::string stub = normalize(cols[1]);
                    for (auto& r : rest) {
                        auto& v = pixelsOf_[stub];
                        std::string k = normalize(r);
                        if (std::find(v.begin(), v.end(), k) == v.end()) v.push_back(k);
                    }
                    continue;
                }
                if (cols[0] == "boardfirst") {
                    boardFirst_[normalize(cols[1])] = std::move(rest);
                    continue;
                }
                if (cols[0] == "initload") {
                    if (cols.size() >= 4) initLoads_[cols[1]].push_back({cols[2], cols[3]});
                    continue;
                }
                if (cols[0] == "initboard") {
                    initBoards_[cols[1]] = std::move(rest);
                    continue;
                }
                if (cols[0] == "watch") {
                    watch_[cols[1]] = std::move(rest);
                    continue;
                }
                if (cols[0] == "unresolved") {
                    unresolved_[cols[1]] = std::move(rest);
                    continue;
                }
                if (cols[0] == "file") fileRefs_[cols[1]] = std::move(rest);
                else manifest_[cols[1]] = std::move(rest);
                if (cols[0] == "application" || cols[0] == "episode") boot_.push_back({cols[0], cols[1]});
            }
        }
#else
        loadPacked();
#endif
        return true;
    }
#ifndef __EMSCRIPTEN__
    if (fs::is_directory(hostFsPath(root))) {
        scan(root, "");
        addWavSnd();
        return true;
    }
#endif
    return false;
}

void Vfs::setSaveDir(const std::string& dir) {
    saveDir_ = dir;
    saved_.clear();
    std::error_code ec;
    const fs::path top = hostFsPath(dir);
    fs::create_directories(top, ec);
    for (auto it = fs::recursive_directory_iterator(top, ec); it != fs::recursive_directory_iterator(); ++it) {
        if (!it->is_regular_file()) continue;
        std::string r = fs::relative(it->path(), top, ec).string();
        saved_[normalize(r)] = r;
    }
}

bool Vfs::exists(const std::string& path) const {
    std::string n = normalize(path);
    static FILE* fileLog = std::getenv("BLOOMOO_FILELOG") ? std::fopen(std::getenv("BLOOMOO_FILELOG"), "ab") : nullptr;
    if (fileLog) {
        std::fprintf(fileLog, "?%s\n", n.c_str());
        std::fflush(fileLog);
    }
    {
        std::lock_guard<CheckedMutex> l(savedLock_);
        if (saved_.count(n)) return true;
    }
    if (files_.count(n)) return true;
    loadPacked();
    return packed_.count(n) > 0;
}

void Vfs::loadPacked() const {
    if (packedReady_.load(std::memory_order_acquire)) return;
    std::lock_guard<CheckedMutex> l(packedLock_);
    if (packedReady_.load(std::memory_order_relaxed)) return;
    if (files_.count(cnvPack_)) {
        std::vector<formats::CnvPackEntry> list;
        auto blob = readIndexed(cnvPack_);
        if (blob && formats::unpackCnv(*blob, list)) {
            for (auto& e : list) packed_[normalize(e.name)] = std::move(e.data);
        } else {
            std::fprintf(stderr, "vfs: %s is broken, the scripts it holds are missing\n", cnvPack_.c_str());
        }
    }
    packedReady_.store(true, std::memory_order_release);
}

std::optional<std::string> Vfs::readStored(const std::string& stored, long long size) const {
    (void)size;
    if (stored.compare(0, sizeof kWavSnd - 1, kWavSnd) == 0) {
        if (!wavSnd_) return std::nullopt;
        auto it = wavSnd_->entries.find(stored.substr(sizeof kWavSnd - 1));
        if (it == wavSnd_->entries.end()) return std::nullopt;
        std::string ogg((size_t)it->second.size, '\0'), wav;
        if (!wavSnd_->src->readAt(it->second.at, ogg.data(), ogg.size()) || !formats::wavOfVorbis(ogg.data(), ogg.size(), wav)) {
            std::fprintf(stderr, "vfs: the sound %s does not decode\n", it->second.name.c_str());
            return std::nullopt;
        }
        return wav;
    }
    if (image_) {
        auto it = imageAt_.find(stored);
        if (it == imageAt_.end()) return std::nullopt;
        std::vector<uint8_t> b;
        if (!image_->readAll(image_->entries()[it->second], b)) return std::nullopt;
        return std::string(b.begin(), b.end());
    }
#if defined(__EMSCRIPTEN__) && !defined(BLOOMOO_WEB_RAWFS)
    // a file of the index: there, so a 404 is tried again too
    auto d = fetchUrl(url(stored), size, true);
    maybeYield();
    return d;
#else
    return readHostFile(root_ + "/" + stored);
#endif
}

bool Vfs::cached(const std::string& logical) const { return cache_ && cache_->has(normalize(logical)); }
void Vfs::forget(const std::string& logical) {
    if (cache_) cache_->forget(normalize(logical));
}
bool Vfs::heldOrComing(const std::string& logical) const {
    return cache_ && (cache_->has(logical) || cache_->pending(logical));
}

std::vector<std::string> Vfs::withNamed(std::vector<std::string> list) const {
    return formats::expandNamed(std::move(list), fileRefs_, sizes_, nullptr, formats::kNamedAhead);
}

std::vector<std::string> Vfs::withPixels(const std::vector<std::string>& list) const {
    if (pixelsOf_.empty()) return list;
    std::vector<std::string> out = list;
    for (auto& f : list) {
        auto p = pixelsOf_.find(normalize(f));
        if (p != pixelsOf_.end()) out.insert(out.end(), p->second.begin(), p->second.end());
    }
    return out;
}

std::vector<std::string> Vfs::withNamedTables(std::vector<std::string> list) const {
    return formats::expandNamed(std::move(list), fileRefs_, sizes_, [](const std::string& f) {
        return !(f.size() > 4 && f.compare(f.size() - 4, 4, ".cnv") == 0);
    });
}

std::string Vfs::storedSizes(const std::vector<std::string>& logical) const {
    std::string out;
    for (auto& l : logical) {
        std::string n = normalize(l);
        auto f = files_.find(n);
        auto s = sizes_.find(n);
        if (f != files_.end() && s != sizes_.end()) out += f->second + "\t" + std::to_string(s->second) + "\n";
    }
    return out;
}

std::vector<std::string> Vfs::sceneFetch(const std::string& name, const std::string& fallback) const {
    auto it = manifest_.find(name);
    if (it == manifest_.end()) return fallback.empty() ? std::vector<std::string>{} : std::vector<std::string>{fallback};
    return formats::expandScene(it->second, fileRefs_, sizes_);
}

void Vfs::sceneSplit(const std::string& name, const std::vector<std::string>& files, std::vector<std::string>& start,
                     std::vector<std::string>& later) const {
    auto b = built_.find(name);
    if (b == built_.end()) {
        start.insert(start.end(), files.begin(), files.end());
        return;
    }
    std::set<std::string> in;
    for (auto& f : files) {
        if (b->second.count(f)) in.insert(f);
        else start.push_back(f);
    }
    // in the built line's order (assetpack: the sounds first, then by the numbers in the names), the order the
    // request streams them in: ric's INTRO_1 narration before its album pages, page 2 after page 1
    auto o = builtOrder_.find(name);
    for (auto& f : o->second)
        if (in.erase(f)) later.push_back(f);
}

const std::vector<std::string>* Vfs::manifest(const std::string& scene) const {
    auto it = manifest_.find(scene);
    return it == manifest_.end() ? nullptr : &it->second;
}

std::string Vfs::url(const std::string& stored) const {
    auto h = hashes_.find(stored);
    return root_ + "/" + stored + (h == hashes_.end() || h->second.empty() ? "" : "?h=" + h->second);
}

#ifdef __EMSCRIPTEN__
// the page's bundle loader (web/bundle.js); 0 when the page has none
EM_JS_DEPS(bloomoo_bundle, "$UTF8ToString");
EM_JS(int, jsBundle, (int id, const char* json), {
    if (typeof BloomooBundle === 'undefined' || typeof fetch === 'undefined') return 0;
    var req;
    try { req = JSON.parse(UTF8ToString(json)); } catch (e) { return 0; }
    // the page keeps its memory for the next game: what comes after this game has ended is not for that memory
    var mine = Module.instanceMark;
    var loads = Module.bundleLoads || (Module.bundleLoads = {});
    loads[id] = BloomooBundle.load(req, {
        live: function () { return Module.instanceMark === mine; },
        file: function (i, bytes) {
            if (Module.instanceMark !== mine) return;
            var p = _bloomoo_bundle_alloc(bytes.length);
            if (!p) return;
            // a view of the memory as it is now (the alloc may have grown it)
            new Uint8Array(wasmMemory.buffer).set(bytes, p);
            _bloomoo_bundle_file(id, i, p, bytes.length);
        },
        end: function () { delete loads[id]; if (Module.instanceMark === mine) _bloomoo_bundle_end(id); }
    });
    return 1;
});
// a request's start came, its tail still streams: the page's background goes on beside it
EM_JS(void, jsUnhold, (int id), {
    var l = Module.bundleLoads && Module.bundleLoads[id];
    if (l && l.unhold) l.unhold();
});

extern "C" {
EMSCRIPTEN_KEEPALIVE void* bloomoo_bundle_alloc(int n) { return std::malloc(n > 0 ? (size_t)n : 1); }
EMSCRIPTEN_KEEPALIVE void bloomoo_bundle_file(int id, int idx, char* p, int n) {
    std::string d(p, (size_t)n);
    std::free(p);
    bloomoo::platform::vfs().bundleFile(id, idx, std::move(d));
}
EMSCRIPTEN_KEEPALIVE void bloomoo_bundle_end(int id) { bloomoo::platform::vfs().bundleEnd(id); }
// the checks (tests/web/packs_e2e.js): a file out of memory and read again by a background job, the way a
// worker thread reads one nothing brought. bloomoo_worker_read_got: its bytes, -1 none, -2 not through yet;
// + 2^30 when the read ran off the main thread
static std::atomic<int> gWorkerRead{-2};
EMSCRIPTEN_KEEPALIVE void bloomoo_worker_read(const char* path) {
    std::string p = path ? path : "";
    gWorkerRead = -2;
    bloomoo::platform::vfs().forget(p);
    bloomoo::platform::runInBackground([p] {
        auto d = bloomoo::platform::vfs().read(p);
        gWorkerRead = d ? (int)d->size() + (emscripten_is_main_runtime_thread() ? 0 : 1 << 30) : -1;
    });
}
EMSCRIPTEN_KEEPALIVE int bloomoo_worker_read_got() { return gWorkerRead; }
}

namespace {
// main thread only: the running requests, and who waits for what
struct Request {
    // per file of the request, the paths it is (several when index.txt stores them as one)
    std::vector<std::vector<std::string>> logical;
    // an urgent get of a file another request is bringing: its end leaves that one's claim
    bool soft = false;
    // its prefetch waits for the files ahead of its tail only: each file that comes may end that wait
    bool tail = false;
    bool bg = false;  // a background one
};
std::map<int, Request> gRequests;
int gNextRequest = 0;
struct Waiter {
    std::vector<std::string> keys;
    std::function<void()> done;
    int tailOf = 0;  // the request whose tail it does not wait for: the page lets that one's hold go with it
};
std::vector<Waiter> gWaiters;
int gFetching = 0;  // emscripten_fetch gets on the way
// what a background request claimed (a read waiting for one of these asks for it at once), and
// what an urgent get was sent for already
std::set<std::string> gBackground, gUrgent;
// the tail of a scene's own request that its start does not wait for (Vfs::prefetch `waitFirst`): still in that
// request's stream, behind the files the start reads; a table read does not wait for them either
std::set<std::string> gTail;
// the other games' copies the webp stubs that just came take their pixels from, sent for on the next turn
std::vector<std::string> gPixelRefs;

std::string jsonStr(const std::string& s) {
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

// without the page's loader: a GET per file, eight at a time
struct Prefetch {
    std::vector<std::pair<std::string, std::string>> todo;  // logical, url
    size_t next = 0;
    int running = 0, left = 0;
    std::shared_ptr<void> cache;
    std::function<void(const std::string&, std::optional<std::string>)> store;
    std::function<void()> end;
};

struct Fetching {
    std::shared_ptr<Prefetch> p;
    size_t idx;
};

void startNext(const std::shared_ptr<Prefetch>& p);

void finished(emscripten_fetch_t* f, bool ok) {
    auto* holder = static_cast<Fetching*>(f->userData);
    std::shared_ptr<Prefetch> p = holder->p;
    const std::string& logical = p->todo[holder->idx].first;
    delete holder;
    if (ok && f->status == 200) p->store(logical, std::string(f->data, (size_t)f->numBytes));
    else p->store(logical, std::nullopt);
    emscripten_fetch_close(f);
    gFetching--;
    p->running--;
    p->left--;
    if (p->left == 0) {
        p->end();
        return;
    }
    startNext(p);
}

void startNext(const std::shared_ptr<Prefetch>& p) {
    while (p->running < 8 && p->next < p->todo.size()) {
        emscripten_fetch_attr_t attr;
        emscripten_fetch_attr_init(&attr);
        std::strcpy(attr.requestMethod, "GET");
        attr.attributes = EMSCRIPTEN_FETCH_LOAD_TO_MEMORY;
        attr.userData = new Fetching{p, p->next};
        attr.onsuccess = [](emscripten_fetch_t* f) { finished(f, true); };
        attr.onerror = [](emscripten_fetch_t* f) { finished(f, false); };
        p->running++;
        gFetching++;
        emscripten_fetch(&attr, p->todo[p->next++].second.c_str());
    }
}
}

bool Vfs::idle() const {
    if (!gRequests.empty() || !gWaiters.empty() || gFetching) return false;
    if (!cache_) return true;
    std::lock_guard<CheckedMutex> l(cache_->lock);
    return cache_->arriving.empty();
}

void Vfs::bundleFile(int id, int idx, std::string data) {
    auto it = gRequests.find(id);
    if (it == gRequests.end() || idx < 0 || (size_t)idx >= it->second.logical.size()) return;
    auto& paths = it->second.logical[(size_t)idx];
    for (auto& l : paths) gBackground.erase(l), gUrgent.erase(l), gTail.erase(l);
    // a webp copy whose pixels lie in another game's copy (formats/webpframes.h): that copy is sent for now,
    // with the others of this turn, not at the read (ric's START read its menu's six one after the other)
    if (!it->second.bg && formats::isWebpShared(data)) {
        std::string ref = normalize(formats::webpSharedRef(data));
        if (files_.count(ref)) gPixelRefs.push_back(ref);
    }
    for (size_t i = 0; i + 1 < paths.size(); i++) cache_->land(paths[i], data);
    if (!paths.empty()) cache_->land(paths.back(), std::move(data));
    // the start's files all in while the tail still streams: its wait ends now, on the next turn of the
    // loop (not inside the page's parser, which calls this)
    static bool queued = false;
    if ((it->second.tail || !gPixelRefs.empty()) && !queued) {
        queued = true;
        emscripten_async_call([](void*) {
            queued = false;
            if (!gPixelRefs.empty()) {
                std::vector<std::string> refs;
                refs.swap(gPixelRefs);
                vfs().prefetch(refs, nullptr);
            }
            vfs().finishRequest();
        }, nullptr, 0);
    }
}

void Vfs::bundleEnd(int id) {
    auto it = gRequests.find(id);
    if (it == gRequests.end()) return;
    static const bool trace = std::getenv("BLOOMOO_TRACE") != nullptr;
    for (auto& paths : it->second.logical)
        for (auto& l : paths)
            if (!it->second.soft && cache_->pending(l)) {
                gBackground.erase(l), gTail.erase(l);
                if (trace) std::fprintf(stderr, "vfs: %s did not come with its bundle\n", l.c_str());
                cache_->drop(l);
            }
    gRequests.erase(it);
    finishRequest();
}

// a request ended: the prefetches with nothing left on the way are done
void Vfs::finishRequest() {
    std::vector<std::function<void()>> ready;
    // what a waiter waits for that the request bringing it ended without (a stream cut short, a background one
    // dropped as the scene changed): asked for again, once, and still waited for (ric's ARCADE start went on without
    // wavs/kretes_m267.wav, "did not come with its bundle"). only for a waiter something runs after (a scene's start):
    // a background request's files (a table's head) dropped as the scene changed are not asked for again, and never
    // as a request of the page's own (ric's START: its _def tables' music, 2.8 MB, came back as single requests that
    // held the background and INTRO_1's start, waz.img and znak.img waited 0.3 s)
    static std::set<std::string> again;
    std::vector<std::string> refetch;
    for (size_t i = 0; i < gWaiters.size();) {
        bool waiting = false;
        for (auto& k : gWaiters[i].keys)
            if (cache_->pending(k)) {
                waiting = true;
                break;
            }
        if (!waiting && gWaiters[i].done)
            for (auto& k : gWaiters[i].keys)
                if (!cache_->has(k) && files_.count(k) && again.insert(k).second) {
                    refetch.push_back(k);
                    waiting = true;
                }
        if (waiting) {
            i++;
            continue;
        }
        if (gWaiters[i].done) ready.push_back(std::move(gWaiters[i].done));
        if (gWaiters[i].tailOf && gRequests.count(gWaiters[i].tailOf)) jsUnhold(gWaiters[i].tailOf);
        gWaiters.erase(gWaiters.begin() + (std::ptrdiff_t)i);
    }
    if (!refetch.empty()) {
        static const bool trace = std::getenv("BLOOMOO_TRACE") != nullptr;
        if (trace) std::fprintf(stderr, "vfs: %zu files a start waits for asked for again (first %s)\n", refetch.size(), refetch[0].c_str());
        prefetch(refetch, nullptr);
    }
    for (auto& d : ready) d();
}

// a file some request is bringing: wait for it (worker threads block, the main thread lets
// the browser run and takes the time back off the game clock)
bool Vfs::waitArriving(const std::string& logical) const {
    if (!cache_->pending(logical)) return false;
    double t0 = emscripten_get_now();
    // a file the background is bringing: asked for on its own, first in line
    urgent(logical);
    if (emscripten_is_main_runtime_thread()) {
        while (cache_->pending(logical) && emscripten_get_now() - t0 < 20000) emscripten_sleep(2);
        if (onBlocked) onBlocked((uint32_t)(emscripten_get_now() - t0));
        toldWait(logical, emscripten_get_now() - t0, "arriving");
    } else {
        std::unique_lock<CheckedMutex> l(cache_->lock);
        cache_->cv.wait_for(l, std::chrono::seconds(20), [&] { return !cache_->arriving.count(logical); });
    }
    return true;
}

// the page's list of the main thread's waits on the network (Module.fileWaits, the last 200): what
// the e2e tests and the overlay go by
void Vfs::toldWait(const std::string& logical, double ms, const char* kind) const {
    if (ms < 1) return;
    EM_ASM({
        var w = Module.fileWaits || (Module.fileWaits = []);
        w.push([UTF8ToString($0), Math.round($1), UTF8ToString($2), Math.round(performance.now())]);
        if (w.length > 200) w.shift();
    }, logical.c_str(), ms, kind);
}

EM_JS_DEPS(bloomoo_urgent, "$UTF8ToString");
EM_JS(void, jsUrgent, (int id, const char* u, double size), {
    if (typeof BloomooBundle === 'undefined' || !BloomooBundle.queue) return _bloomoo_bundle_end(id);
    var mine = Module.instanceMark;
    var live = function () { return Module.instanceMark === mine; };
    BloomooBundle.queue.urgent(UTF8ToString(u), { size: size >= 0 ? size : undefined, known: true, live: live }).then(function (b) {
        if (!live()) return;
        if (b) {
            var p = _bloomoo_bundle_alloc(b.length);
            if (p) {
                new Uint8Array(wasmMemory.buffer).set(b, p);
                _bloomoo_bundle_file(id, 0, p, b.length);
            }
        }
        _bloomoo_bundle_end(id);
    }, function () { if (live()) _bloomoo_bundle_end(id); });
});

void Vfs::urgent(const std::string& logical) const {
#ifdef __EMSCRIPTEN_PTHREADS__
    if (!emscripten_is_main_runtime_thread()) {
        toMainThread([](void* a) {
            std::unique_ptr<std::string> s(static_cast<std::string*>(a));
            vfs().urgent(*s);
        },
            new std::string(logical));
        return;
    }
#endif
    // only what a background request claimed, or the tail of a scene's request (behind its start in that stream: a
    // read of one waited there for the stream, riwc's kretes_c247.wav 17.5 s in CS_OUTROSTUDIO): a scene's own start
    // is what its start waits for anyway
    if ((!gBackground.count(logical) && !gTail.count(logical)) || !cache_->pending(logical) || !gUrgent.insert(logical).second)
        return;
    auto f = files_.find(logical);
    if (f == files_.end()) return;
    int id = ++gNextRequest;
    Request r;
    r.soft = true;
    r.logical.push_back({logical});
    gRequests[id] = std::move(r);
    auto sz = sizes_.find(logical);
    static const bool trace = std::getenv("BLOOMOO_TRACE") != nullptr;
    if (trace) std::fprintf(stderr, "vfs: %s wanted now, asked for first\n", logical.c_str());
    jsUrgent(id, url(f->second).c_str(), sz == sizes_.end() ? -1.0 : (double)sz->second);
}
#else
bool Vfs::idle() const { return true; }
#endif

// a miss inside a cutscene or minigame folder (picked at run time, so no manifest names it)
// brings the rest of that folder along, in parallel, while this read goes on
void Vfs::fetchFolderOf(const std::string& logical) const {
    size_t slash = logical.rfind('/');
    if (slash == std::string::npos) return;  // the root holds the music, never whole
    std::string dir = logical.substr(0, slash);
    if (!formats::choiceFolder(dir)) return;
    {
        std::lock_guard<CheckedMutex> l(bundleLock_);
        if (!bundled_.insert(dir).second) return;
    }
    std::vector<std::string> list;
    size_t total = 0;
    std::string prefix = dir + "/";
    for (auto it = files_.lower_bound(prefix); it != files_.end() && it->first.compare(0, prefix.size(), prefix) == 0; ++it) {
        if (it->first.find('/', prefix.size()) != std::string::npos) continue;
        auto sz = sizes_.find(it->first);
        total += sz == sizes_.end() ? 0 : sz->second;
        list.push_back(it->first);
    }
    if (total > (24u << 20)) return;
    static const bool trace = std::getenv("BLOOMOO_TRACE") != nullptr;
    if (trace) std::fprintf(stderr, "vfs: folder %s with %s: %zu files\n", dir.c_str(), logical.c_str(), list.size());
    const_cast<Vfs*>(this)->prefetch(list, nullptr);
}

void Vfs::prefetch(const std::vector<std::string>& paths, std::function<void()> done, bool background, bool soon,
                   size_t waitFirst) {
#ifdef __EMSCRIPTEN__
    if (!cache_) {
        if (done) done();
        return;
    }
    // what is neither in memory nor on its way yet is this request's (claimed here, so a read
    // on this thread can wait for it right away); what another one is bringing is waited for.
    // past `waitFirst` only claimed: the tail of the request, not waited for. a webp stub's pixel copy goes
    // right after it, on the same side of `waitFirst`
    std::vector<std::string> mine, keys, tail, all;
    size_t first = 0;
    for (size_t i = 0; i < paths.size(); i++) {
        for (auto& x : withPixels({paths[i]})) {
            all.push_back(x);
            if (i < waitFirst) first++;
        }
    }
    for (size_t i = 0; i < all.size(); i++) {
        std::string n = normalize(all[i]);
        if (!files_.count(n)) continue;
        bool claimed = cache_->claim(n);
        if (claimed) mine.push_back(n);
        if (i >= first) {
            if (claimed && !background) tail.push_back(n);
        } else if (cache_->pending(n))
            keys.push_back(n);
    }
#ifdef __EMSCRIPTEN_PTHREADS__
    // requests start on the main thread (the page's loader lives there)
    if (!emscripten_is_main_runtime_thread()) {
        struct Call {
            std::vector<std::string> mine, keys, tail;
            std::function<void()> done;
            bool background, soon;
        };
        auto* c = new Call{std::move(mine), std::move(keys), std::move(tail), std::move(done), background, soon};
        toMainThread([](void* arg) {
            std::unique_ptr<Call> c(static_cast<Call*>(arg));
            vfs().request(c->mine, c->keys, std::move(c->done), c->background, c->soon, c->tail);
        },
            c);
        return;
    }
#endif
    request(mine, keys, std::move(done), background, soon, tail);
#else
    (void)paths;
    (void)background;
    (void)soon;
    (void)waitFirst;
    if (done) done();
#endif
}

#ifdef __EMSCRIPTEN__
// main thread: send for the claimed files `mine`, run `done` once none of `keys` is on its way
void Vfs::request(const std::vector<std::string>& mine, std::vector<std::string> keys, std::function<void()> done,
                  bool background, bool soon, const std::vector<std::string>& tail) {
    // claimed elsewhere, some may have come in the meantime
    keys.erase(std::remove_if(keys.begin(), keys.end(), [&](const std::string& k) { return !cache_->pending(k); }),
               keys.end());
    // what a scene's own request waits for that the background claimed (a table's rest, a scene's later files) is
    // asked for first: a scene request holds the background, which would otherwise bring it only after the hold
    // (rikn's MENUSLOTY stood 2.2 s for CUTSCENKI's table files)
    if (!background && done)
        for (auto& k : keys) urgent(k);
    bool started = keys.empty();
    if (started) {
        if (done) done();
        // the start had all it needs: what it picks later is still sent for
        if (tail.empty()) return;
    } else
        gWaiters.push_back({keys, std::move(done)});
    if (mine.empty()) return;
    size_t waiter = gWaiters.size() - 1;
    if (background) gBackground.insert(mine.begin(), mine.end());
    gTail.insert(tail.begin(), tail.end());
    int id = ++gNextRequest;
    if (root_ == "data") {
        Request req;
        req.tail = !tail.empty();
        req.bg = background;
        std::string extra = background ? (soon ? ",\"bg\":1,\"soon\":1" : ",\"bg\":1") : "";
        // the tail of a scene's request (what its start does not wait for): the page's loading text leaves it out
        if (!tail.empty()) {
            extra += ",\"tail\":[";
            std::set<std::string> seen;
            for (auto& t : tail) {
                auto st = files_.find(t);
                if (st == files_.end() || !seen.insert(st->second).second) continue;
                extra += std::string(seen.size() > 1 ? "," : "") + jsonStr(st->second);
            }
            extra += "]";
        }
        std::string json = requestJson(mine, req.logical, extra);
        gRequests[id] = std::move(req);
        if (jsBundle(id, json.c_str())) {
            if (!tail.empty()) {
                if (started) jsUnhold(id);
                else if (waiter < gWaiters.size() && gRequests.count(id)) gWaiters[waiter].tailOf = id;
            }
            return;
        }
        gRequests.erase(id);
    }
    if (background)
        for (auto& n : mine) gBackground.erase(n);
    auto p = std::make_shared<Prefetch>();
    for (auto& n : mine) p->todo.push_back({n, url(files_.at(n))});
    p->left = (int)p->todo.size();
    auto cache = cache_;
    p->store = [cache](const std::string& k, std::optional<std::string> d) {
        gTail.erase(k);
        if (d) cache->land(k, std::move(*d));
        else cache->drop(k);
    };
    p->end = [this] { finishRequest(); };
    startNext(p);
}

// the page's request for `mine` (bundle.js's load): the files (a stored file once, whatever number of
// paths are that file; `logical` gets the paths of each). `extra` goes into the object as it is
std::string Vfs::requestJson(const std::vector<std::string>& mine, std::vector<std::vector<std::string>>& logical,
                             const std::string& extra) const {
    {
        std::string json = "{\"base\":" + jsonStr(root_) + extra + ",\"files\":[";
        // a stored file asked for once, whatever number of paths are that file
        std::map<std::string, size_t> at;
        for (auto& n : mine) {
            const std::string& stored = files_.at(n);
            auto [it, fresh] = at.insert({stored, logical.size()});
            if (!fresh) {
                logical[it->second].push_back(n);
                continue;
            }
            logical.push_back({n});
            auto h = hashes_.find(stored);
            json += std::string(it->second ? "," : "") + "{\"s\":" + jsonStr(stored) +
                    ",\"h\":" + jsonStr(h == hashes_.end() ? std::string() : h->second) + ",\"n\":" +
                    std::to_string(sizes_.count(n) ? sizes_.at(n) : 0) + "}";
        }
        json += "]}";
        return json;
    }
}

#endif

bool Vfs::has(const std::string& path) const {
    std::string n = normalize(path);
    {
        std::lock_guard<CheckedMutex> l(savedLock_);
        if (saved_.count(n)) return true;
    }
    if (files_.count(n)) return true;
    loadPacked();
    return packed_.count(n) > 0;
}

bool Vfs::inSaveFolder(const std::string& path) const {
    std::string n = normalize(path);
    if (openName) n = normalize(openName(n));
    std::lock_guard<CheckedMutex> l(savedLock_);
    return saved_.count(n) > 0;
}

bool Vfs::dirExists(const std::string& dir) const {
    std::string d = normalize(dir);
    if (d.empty()) return true;
    d += '/';
    auto under = [&](const std::map<std::string, std::string>& m) {
        auto it = m.lower_bound(d);
        return it != m.end() && it->first.compare(0, d.size(), d) == 0;
    };
    {
        std::lock_guard<CheckedMutex> l(savedLock_);
        if (under(saved_)) return true;
    }
    if (under(files_)) return true;
    loadPacked();
    if (under(packed_)) return true;
    if (saveDir_.empty()) return false;
    std::error_code ec;
    return fs::is_directory(hostFsPath(saveDir_) / normalize(dir), ec);
}

std::optional<std::string> Vfs::read(const std::string& path) const {
    std::string n = normalize(path);
    if (openName) n = openName(n);
    return readPlain(n);
}

std::optional<std::string> Vfs::readPlain(const std::string& path) const {
    std::string n = normalize(path);
    // the debug texts' board (platform/board.h): a file the web's manifest calls a board, or a cutscene's table
    // (rikn's cutscenki/<name>/__scena.txt, rikwa's cutscenki/<name>.txt), as sendForRefs counts them for the
    // page's tests. only a string kept for the texts: nothing of the read changes
    if (boardsNamed_.count(n) || boardFirst_.count(n) ||
        (n.find("cutscen") != std::string::npos && n.size() > 4 && n.compare(n.size() - 4, 4, ".txt") == 0))
        noteBoard(n);
    // BLOOMOO_FILELOG=FILE: every name read and asked about, a line each (which of the game's files a run opens)
    static FILE* fileLog = std::getenv("BLOOMOO_FILELOG") ? std::fopen(std::getenv("BLOOMOO_FILELOG"), "ab") : nullptr;
    if (fileLog) {
        std::fprintf(fileLog, "%s\n", n.c_str());
        std::fflush(fileLog);
    }
    std::string savedRel;
    {
        std::lock_guard<CheckedMutex> l(savedLock_);
        auto s = saved_.find(n);
        if (s != saved_.end()) savedRel = s->second;
    }
    if (!savedRel.empty()) {
        auto d = readHostFile(saveDir_ + "/" + savedRel);
        if (d) return d;
    }
    loadPacked();
    auto p = packed_.find(n);
    if (p != packed_.end()) {
        sendForRefs(n);
        return p->second;
    }
    auto d = readIndexed(n);
    // a webp copy whose pixels lie in another game's copy (formats/webpframes.h): its own bytes
    // with the other's pixels, read through the name the index gives that one
    if (d && formats::isWebpShared(*d)) {
        auto other = readIndexed(normalize(formats::webpSharedRef(*d)));
        d = other ? formats::webpJoinShared(*d, *other) : std::nullopt;
    }
    return d;
}

// a table read for the first time sends for the files its rows name (web)
#ifdef __EMSCRIPTEN__
// what of them is waited for at the read: the first rows' files up to this many bytes (one at least)
constexpr size_t kTableHead = 256u << 10;
#endif
void Vfs::sendForRefs(const std::string& n) const {
#ifdef __EMSCRIPTEN__
    if (cache_) {
        static const bool trace = std::getenv("BLOOMOO_TRACE") != nullptr;
        // a cnv the game reads (a scene's, or a board: ric's arcade rooms), for the page's tests (stalls_e2e --rooms)
        // and a table some scene or board names as a board (a cutscene's: rikn's __scena.txt, rikwa's <name>.txt), or
        // one of a cutscenes' folder (the page's tests time a cutscene by its table's read)
        if (!resending_ &&
            ((n.size() > 4 && n.compare(n.size() - 4, 4, ".cnv") == 0) || boardsNamed_.count(n) ||
             (n.find("cutscen") != std::string::npos && n.size() > 4 && n.compare(n.size() - 4, 4, ".txt") == 0)) &&
            emscripten_is_main_runtime_thread())
            EM_ASM({ (Module.cnvReads || (Module.cnvReads = [])).push([UTF8ToString($0), Math.round(performance.now())]); }, n.c_str());
        auto refs = fileRefs_.find(n);
        if (refs != fileRefs_.end()) {
            bool first;
            {
                std::lock_guard<CheckedMutex> l(bundleLock_);
                first = refsFetched_.insert(n).second;
            }
            if (first) {
                // and what the tables among them name, while that stays small (a minigame's cnv
                // and its dialog table): one request, not one per table read
                std::vector<std::string> list = withNamed(refs->second);
                if (trace)
                    std::fprintf(stderr, "vfs: table %s names %zu files (%zu with the tables they name)\n", n.c_str(),
                                 refs->second.size(), list.size());
                // the first rows' files (the refs are in row order) are asked for at once, so the row runner
                // finds what it reads first soon; the rest comes behind them in the background, and a read of
                // one still on its way asks for it first (urgent): a table of twenty help sounds no longer
                // holds the game until the twentieth came
                std::vector<std::string> head, tail;
                size_t bytes = 0;
                std::set<std::string> first(refs->second.begin(), refs->second.end());
                for (auto& f : list) {
                    std::string k = normalize(f);
                    auto sz = sizes_.find(k);
                    bool now = first.count(f) && (head.empty() || bytes < kTableHead);
                    if (now) {
                        head.push_back(f);
                        bytes += sz == sizes_.end() ? 0 : sz->second;
                    } else tail.push_back(f);
                }
                // both in the background (the head first): a table's files no longer hold the page's other work, a
                // scene's next one among it
                const_cast<Vfs*>(this)->prefetch(head, nullptr, true, true);
                const_cast<Vfs*>(this)->prefetch(tail, nullptr, true, true);
                // sent again once the scene came (Vfs::sceneEntered): a table read in the scene's 3 s hold (rikn's
                // 00a_intro __scena.txt) had its files dropped with the last scene's later files (Q.newScene), and
                // the cutscene's picture waited 16 s behind the scene's other work
                {
                    std::lock_guard<std::mutex> l(bundleLock_);
                    if (!resending_) tablesSince_.push_back(n);
                }
                // no wait here, and nothing asked for urgently: a read of one of them still on its way waits for
                // that one alone and asks for it first (waitArriving, the clock held as here before), so a table
                // nothing reads the files of (ric's start copies every room's _def table, whose cells name the
                // music) costs no wait and no bandwidth ahead of the next scene
            }
        }
        // a board: the boards it names, ahead (after its own files, which its read asked for above)
        if (fnext_.count(n)) boardRead(n);
    }
#else
    (void)n;
#endif
}

std::optional<std::string> Vfs::readIndexed(const std::string& n) const {
    auto it = files_.find(n);
    if (it == files_.end()) return std::nullopt;
#ifdef __EMSCRIPTEN__
    if (cache_) {
        static const bool trace = std::getenv("BLOOMOO_TRACE") != nullptr;
        if (trace) {
            // what the game really reads, against what came over the network
            std::lock_guard<CheckedMutex> l(bundleLock_);
            if (readOnce_.insert(n).second) std::fprintf(stderr, "vfs: first read %s\n", n.c_str());
        }
        sendForRefs(n);
        if (auto c = cache_->get(n)) return *c;
        if (waitArriving(n))
            if (auto c = cache_->get(n)) return *c;
        if (trace && !manifest_.empty()) std::fprintf(stderr, "vfs: %s was not fetched ahead\n", n.c_str());
#ifdef __EMSCRIPTEN_PTHREADS__
        // a worker's read of a file nothing brought (one that left memory, a name built at run time): asked for
        // through the page's loader on the main thread and waited for, as a file on its way is. its own
        // synchronous get asks for the file's url, and a host without the api has a start pack's file in its
        // pack alone (web/bundle.js reads the file's byte range of it); that get only when the request ended
        // without the file
        if (!emscripten_is_main_runtime_thread() && root_ == "data") {
            const_cast<Vfs*>(this)->prefetch({n}, nullptr);
            while (waitArriving(n)) {}
            if (auto c = cache_->get(n)) return *c;
        }
#endif
        fetchFolderOf(n);
        double t0 = emscripten_get_now();
        auto sz = sizes_.find(n);
        auto d = readStored(it->second, sz == sizes_.end() ? -1 : (long long)sz->second);
        if (d) cache_->put(n, *d);
        if (onBlocked && emscripten_is_main_runtime_thread()) onBlocked((uint32_t)(emscripten_get_now() - t0));
        if (emscripten_is_main_runtime_thread()) toldWait(n, emscripten_get_now() - t0, "miss");
        return d;
    }
#endif
    auto sz = sizes_.find(n);
    return readStored(it->second, sz == sizes_.end() ? -1 : (long long)sz->second);
}

bool Vfs::write(const std::string& path, const std::string& data) {
    std::string n = normalize(path);
    if (openName) n = openName(n);
    return writePlain(n, data);
}

bool Vfs::writePlain(const std::string& path, const std::string& data, bool makeDirs) {
    if (saveDir_.empty()) return false;
    std::string n = normalize(path);
    size_t slash = n.rfind('/');
    // the dll writes into the game folder, where a folder is there or not; the port's save
    // folder holds a copy of each data folder it writes into, made here
    if (!makeDirs && slash != std::string::npos && !dirExists(n.substr(0, slash))) return false;
    fs::path p = hostFsPath(saveDir_) / n;
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(data.data(), (std::streamsize)data.size());
    f.close();
#if defined(__EMSCRIPTEN__) && !defined(BLOOMOO_WEB_RAWFS)
    // a time above the file's last one: a push that read it in this millisecond still sees it
    // changed (idbfs compares the times only)
    EM_ASM({ if (Module.touchSave) Module.touchSave(UTF8ToString($0)); }, p.string().c_str());
#endif
    {
        std::lock_guard<CheckedMutex> l(savedLock_);
        saved_[n] = n;
        gens_[n] = ++genCount_;
    }
    flush();
    return true;
}

uint64_t Vfs::writeCount() const {
    std::lock_guard<CheckedMutex> l(savedLock_);
    return genCount_;
}

uint64_t Vfs::generation(const std::string& path) const {
    std::string n = normalize(path);
    if (openName) n = openName(n);
    n = normalize(n);
    std::lock_guard<CheckedMutex> l(savedLock_);
    auto g = gens_.find(n);
    return g == gens_.end() ? 0 : g->second;
}

void Vfs::putDir(const std::string& dir) {
    if (saveDir_.empty()) return;
    std::error_code ec;
    fs::create_directories(hostFsPath(saveDir_) / normalize(dir), ec);
}

bool Vfs::remove(const std::string& path) {
    if (saveDir_.empty()) return false;
    std::string n = normalize(path);
    {
        std::lock_guard<CheckedMutex> l(savedLock_);
        if (!saved_.erase(n)) return false;
        gens_[n] = ++genCount_;
    }
    std::error_code ec;
    fs::remove(hostFsPath(saveDir_) / n, ec);
    flush();
    return true;
}

std::vector<std::string> Vfs::list(const std::string& dir) const {
    std::string d = normalize(dir);
    if (!d.empty()) d += '/';
    std::vector<std::string> out;
    auto add = [&](const std::map<std::string, std::string>& m) {
        for (auto it = m.lower_bound(d); it != m.end() && it->first.compare(0, d.size(), d) == 0; ++it) {
            std::string rest = it->first.substr(d.size());
            if (rest.find('/') == std::string::npos) out.push_back(rest);
        }
    };
    add(files_);
    add(saved_);
    loadPacked();
    for (auto it = packed_.lower_bound(d); it != packed_.end() && it->first.compare(0, d.size(), d) == 0; ++it) {
        std::string rest = it->first.substr(d.size());
        if (rest.find('/') == std::string::npos) out.push_back(rest);
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

std::vector<std::string> Vfs::listDirs(const std::string& dir) const {
    std::string d = normalize(dir);
    if (!d.empty()) d += '/';
    std::vector<std::string> out;
    auto add = [&](const std::map<std::string, std::string>& m) {
        for (auto it = m.lower_bound(d); it != m.end() && it->first.compare(0, d.size(), d) == 0; ++it) {
            std::string rest = it->first.substr(d.size());
            size_t slash = rest.find('/');
            if (slash != std::string::npos && slash > 0) out.push_back(rest.substr(0, slash));
        }
    };
    add(files_);
    {
        std::lock_guard<CheckedMutex> l(savedLock_);
        add(saved_);
    }
    loadPacked();
    add(packed_);
    if (!saveDir_.empty()) {
        std::error_code ec;
        for (fs::directory_iterator it(hostFsPath(saveDir_) / d, ec), end; !ec && it != end; it.increment(ec))
            if (it->is_directory(ec)) out.push_back(normalize(it->path().filename().string()));
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

void Vfs::flush() {
#if defined(__EMSCRIPTEN__) && !defined(BLOOMOO_WEB_RAWFS)
    // the page's queue (web/savequeue.js): asked for, never waited on; one push at a time, a
    // failed one tried again. a page without it: one push at a time, a write during a running
    // push asks for another one after it
    EM_ASM({
        if (Module.storeSaves) { Module.storeSaves(false); return; }
        if (typeof FS === 'undefined' || !FS.syncfs) return;
        if (Module.savePushing) { Module.savePending = 1; return; }
        Module.savePushing = 1;
        (function push() {
            FS.syncfs(false, function (err) {
                if (err) console.warn('save store failed', err);
                if (Module.savePending) { Module.savePending = 0; push(); }
                else Module.savePushing = 0;
            });
        })();
    });
#endif
}

}
