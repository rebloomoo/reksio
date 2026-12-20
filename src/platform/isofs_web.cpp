// a disc image on the web (isofs.h openWebDisc): the page's File (a drop, the settings'
// "load custom iso", the copy kept in the origin's private storage: web/disc.js), never loaded whole. the main thread
// awaits a slice of it (asyncify, as vfs.cpp's jsGet); a worker thread cannot await, so the page's disc reader (a
// plain worker of web/disc.js) reads for it with FileReaderSync, straight into the wasm memory, the two meeting on a
// block of that memory by atomics. small reads (a cabinet's names, the tree's sectors) go by 64 kb blocks kept
#include "platform/isofs.h"

#if defined(__EMSCRIPTEN__) && !defined(BLOOMOO_WEB_RAWFS)
#include <emscripten.h>
#include <emscripten/threading.h>

#include <algorithm>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <vector>
#endif

namespace bloomoo::platform::iso {

#if defined(__EMSCRIPTEN__) && !defined(BLOOMOO_WEB_RAWFS)

namespace {

// 1 when all n bytes came. a game that ended meanwhile: never answered, what came is not for the next one's memory
EM_ASYNC_JS(int, discSlice, (int id, double off, double n, void* to), {
    var mine = Module.instanceMark, f = Module.disc ? Module.disc.file(id) : null;
    if (!f) return 0;
    var b = null;
    try { b = new Uint8Array(await f.slice(off, off + n).arrayBuffer()); } catch (e) { b = null; }
    if (Module.instanceMark !== mine) return new Promise(function () {});
    if (!b || b.length !== n) return 0;
    new Uint8Array(wasmMemory.buffer).set(b, to >>> 0);
    return 1;
});

#ifdef __EMSCRIPTEN_PTHREADS__
// the block the disc reader watches (web/disc.js readerMain): state 0 idle, 1 asked, 2 answered; the rest as laid
// out here (its offsets are the reader's)
struct Ask {
    int32_t state;  // 0
    int32_t id;     // 4
    double off;     // 8
    int32_t n;      // 16
    int32_t to;     // 20
    int32_t ok;     // 24
    int32_t pad;
};
static_assert(sizeof(Ask) == 32, "web/disc.js reads this layout");
Ask* gAsk = nullptr;
std::mutex gAskLock;

// a worker's read: one at a time, the reader does them in turn anyway
bool askReader(int id, uint64_t off, void* to, size_t n) {
    std::lock_guard<std::mutex> l(gAskLock);
    if (!gAsk) return false;
    gAsk->id = id;
    gAsk->off = (double)off;
    gAsk->n = (int32_t)n;
    gAsk->to = (int32_t)(uintptr_t)to;
    gAsk->ok = 0;
    __atomic_store_n(&gAsk->state, 1, __ATOMIC_SEQ_CST);
    emscripten_futex_wake(&gAsk->state, INT_MAX);
    // the reader writes into `to`: no giving up while it may still do so, only a line now and then
    double waited = 0;
    while (__atomic_load_n(&gAsk->state, __ATOMIC_SEQ_CST) == 1) {
        emscripten_futex_wait(&gAsk->state, 1, 5000);
        waited += 5000;
        if (__atomic_load_n(&gAsk->state, __ATOMIC_SEQ_CST) == 1 && (int)waited % 30000 == 0)
            std::fprintf(stderr, "disc: a read of %zu bytes waits for the page's disc reader (%.0f s)\n", n, waited / 1000);
    }
    const bool ok = gAsk->ok == 1;
    __atomic_store_n(&gAsk->state, 0, __ATOMIC_SEQ_CST);
    return ok;
}

// the main thread, once per instance: the block, handed to the page's reader with the memory
void readerUp() {
    if (gAsk || !emscripten_is_main_runtime_thread()) return;
    gAsk = (Ask*)std::calloc(1, sizeof(Ask));
    EM_ASM({ if (Module.disc) Module.disc.reader(wasmMemory, $0); }, gAsk);
}
#endif

struct WebSource : Source {
    int id = -1;
    uint64_t n = 0;
    static constexpr size_t kBlock = 64 << 10;
    struct Block {
        uint64_t at = UINT64_MAX;
        std::vector<uint8_t> b;
    };
    Block blocks[4];
    int nextBlock = 0;
    std::mutex lock;

    uint64_t size() const override { return n; }

    bool raw(uint64_t off, void* to, size_t len) {
        if (len == 0) return true;
        if (emscripten_is_main_runtime_thread()) return discSlice(id, (double)off, (double)len, to) == 1;
#ifdef __EMSCRIPTEN_PTHREADS__
        // in pieces the reader's reads stay small in (a worker's ArrayBuffer for each)
        auto* p = (uint8_t*)to;
        while (len) {
            const size_t k = std::min(len, (size_t)(8u << 20));
            if (!askReader(id, off, p, k)) return false;
            p += k, off += k, len -= k;
        }
        return true;
#else
        return false;
#endif
    }

    bool readAt(uint64_t off, void* to, size_t len) override {
        if (off > n || len > n - off) return false;
        if (len == 0) return true;
        if (len > kBlock / 4) return raw(off, to, len);
        auto* out = (uint8_t*)to;
        while (len) {
            const uint64_t at = off / kBlock * kBlock;
            const size_t in = (size_t)(off - at), k = std::min(len, kBlock - in);
            bool hit = false;
            {
                std::lock_guard<std::mutex> l(lock);
                for (auto& b : blocks)
                    if (b.at == at) {
                        std::memcpy(out, b.b.data() + in, k);
                        hit = true;
                        break;
                    }
            }
            if (!hit) {
                // read outside the lock: the main thread awaits it, a worker may want a block meanwhile
                std::vector<uint8_t> b((size_t)std::min<uint64_t>(kBlock, n - at));
                if (!raw(at, b.data(), b.size())) return false;
                std::memcpy(out, b.data() + in, k);
                std::lock_guard<std::mutex> l(lock);
                Block& slot = blocks[nextBlock];
                nextBlock = (nextBlock + 1) % 4;
                slot.at = at;
                slot.b = std::move(b);
            }
            out += k, off += k, len -= k;
        }
        return true;
    }
};

}  // namespace

std::unique_ptr<Source> openWebDisc(const std::string& path, std::string& why) {
    if (!isWebDisc(path)) {
        why = "no disc of the page: " + path;
        return nullptr;
    }
    const int id = std::atoi(path.c_str() + 8);
    const double n = EM_ASM_DOUBLE({ var f = Module.disc ? Module.disc.file($0) : null; return f ? f.size : -1; }, id);
    if (n < 0) {
        why = "the page has no disc " + path + " (picked before the page was loaded again?)";
        return nullptr;
    }
#ifdef __EMSCRIPTEN_PTHREADS__
    readerUp();
#endif
    auto s = std::make_unique<WebSource>();
    s->id = id;
    s->n = (uint64_t)n;
    return s;
}

void keepOnPage(const std::string& path, const std::vector<const Entry*>& files, bool convert, const std::string& key,
                const std::string& label) {
    const Pack p = packOf(files);
    std::vector<double> copies;
    for (const Pack::Copy& c : p.copies) copies.insert(copies.end(), {(double)c.from, (double)c.size, (double)c.to});
    EM_ASM({
        if (!Module.disc) return;
        var b = wasmMemory.buffer;
        var header = new Uint8Array(b).slice($1, $1 + $2);
        var copies = new Float64Array(b).slice($3 >> 3, ($3 >> 3) + $4);
        Module.disc.keep(UTF8ToString($0), header, copies, $5, !!$6, UTF8ToString($7), UTF8ToString($8));
    }, path.c_str(), p.header.data(), (int)p.header.size(), copies.data(), (int)copies.size(), (double)p.size, convert ? 1 : 0,
           key.c_str(), label.c_str());
}

#else

void keepOnPage(const std::string&, const std::vector<const Entry*>&, bool, const std::string&, const std::string&) {}

std::unique_ptr<Source> openWebDisc(const std::string& path, std::string& why) {
    why = "no web disc here: " + path;
    return nullptr;
}

#endif

}  // namespace bloomoo::platform::iso
