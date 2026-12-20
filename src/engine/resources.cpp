#include "engine/resources.h"

#include "engine/perf.h"
#include "formats/webpframes.h"
#include "platform/jobs.h"
#include "platform/vfs.h"

namespace bloomoo::engine {

void AnnData::prepare() {
    if (slots_) return;
    nslots_ = file.images.size();
    slots_ = std::make_unique<Slot[]>(nslots_);
}

const formats::Bitmap& AnnData::image(int i) {
    static const formats::Bitmap empty;
    if (i < 0 || i >= (int)file.images.size()) return empty;
    prepare();
    // a frame decoded before (every draw but the first) has nothing to yield for, and asks no clock
    bool fresh = !slots_[i].done.load(std::memory_order_acquire);
    const formats::Bitmap& b = *decoded(i);
    if (fresh) platform::maybeYield();
    return b;
}

const std::vector<uint8_t>& AnnData::rleAlpha(int i) {
    static const std::vector<uint8_t> none;
    if (i < 0 || i >= (int)file.images.size() || !formats::annKeepsRle(file.images[(size_t)i])) return none;
    {
        std::lock_guard<std::mutex> lk(rleMu_);
        if (rle_.size() != file.images.size()) rle_.resize(file.images.size());
        if (rle_[(size_t)i]) return *rle_[(size_t)i];
    }
    auto v = std::make_unique<std::vector<uint8_t>>(formats::annRleAlpha(file.images[(size_t)i], image(i)));
    std::lock_guard<std::mutex> lk(rleMu_);
    if (!rle_[(size_t)i]) rle_[(size_t)i] = std::move(v);
    return *rle_[(size_t)i];
}

const std::shared_ptr<formats::Bitmap>& AnnData::decoded(int i) {
    prepare();
    Slot& s = slots_[i];
    std::call_once(s.once, [&] {
        const formats::PackedPixels& p = file.images[i].packed;
        if (p.webpBase >= 0 && p.webpBase < i) {
            // kept against an earlier frame: that one first (the packer keeps the chains short)
            const auto& base = decoded(p.webpBase);
            PerfScope ps(PerfDecode);
            if (p.webpMode == formats::kWebpSame) s.bmp = base;
            else s.bmp = std::make_shared<formats::Bitmap>(formats::decodePixels(p, base.get()));
        } else {
            PerfScope ps(PerfDecode);
            s.bmp = std::make_shared<formats::Bitmap>(formats::decodePixels(p));
        }
        s.done.store(true, std::memory_order_release);
    });
    return s.bmp;
}

bool AnnData::ready(int i) {
    if (i < 0 || i >= (int)file.images.size()) return true;
    prepare();
    Slot& s = slots_[i];
    if (s.done.load(std::memory_order_acquire)) return true;
    if (!platform::backgroundJobs()) return true;  // decoded on the spot when drawn
    if (!s.asked.exchange(true)) {
        std::weak_ptr<AnnData> weak = self_;
        platform::runInBackground([weak, i] {
            if (auto a = weak.lock()) a->image(i);
        }, true);
    }
    return false;
}

void AnnData::decodeAllInBackground(const std::shared_ptr<AnnData>& self) {
    self_ = self;
    if (!platform::backgroundJobs()) return;  // the web build decodes as frames are shown
    prepare();
    // a few frames per job (up to 4, and about 64k pixels: webp frames take longer than the
    // originals' lzo), so a sound queued meanwhile does not wait for a whole ann and the web's
    // slice of a frame stays short
    struct Step {
        static void run(std::weak_ptr<AnnData> weak, size_t from) {
            auto a = weak.lock();
            if (!a) return;
            size_t to = from, px = 0;
            while (to < a->nslots_ && to < from + 4 && (to == from || px < (1u << 16))) {
                auto& im = a->file.images[to];
                px += (size_t)std::max(im.w, 0) * (size_t)std::max(im.h, 0);
                a->image((int)to++);
            }
            if (to < a->nslots_) platform::runInBackground([weak, to] { run(weak, to); });
        }
    };
    std::weak_ptr<AnnData> weak = self;
    platform::runInBackground([weak] { Step::run(weak, 0); });
}

std::shared_ptr<AnnData> Resources::loadAnn(const std::string& key, int priorCompression) {
    PerfScope ps(PerfAnnParse);
    // the count before the read: a write meanwhile leaves this one stale
    uint64_t gen = platform::vfs().generation(key);
    auto data = platform::vfs().read(key);
    if (!data) return nullptr;
    auto f = formats::loadAnn(*data, priorCompression);
    platform::maybeYield();
    if (!f) return nullptr;
    auto a = std::make_shared<AnnData>();
    a->file = std::move(*f);
    a->prior = priorCompression;
    a->gen = gen;
    a->decodeAllInBackground(a);
    return a;
}

std::shared_ptr<const audio::Pcm> Resources::loadSound(const std::string& key) {
    PerfScope ps(PerfSound);
    uint64_t gen = platform::vfs().generation(key);
    auto data = platform::vfs().read(key);
    if (!data) return nullptr;
    auto p = audio::decodeSound(std::move(*data));
    if (p) p->source = key, p->gen = gen;
    return p;
}

std::shared_ptr<ImgData> Resources::loadImg(const std::string& key) {
    PerfScope ps(PerfImg);
    uint64_t gen = platform::vfs().generation(key);
    auto data = platform::vfs().read(key);
    if (!data) return nullptr;
    auto f = formats::loadCImage(*data);
    platform::maybeYield();
    if (!f) return nullptr;
    auto r = std::make_shared<ImgData>();
    r->x = f->x;
    r->y = f->y;
    r->compression = f->packed.compression;
    r->comp = f->compression;
    r->alphaSize = f->alphaSize;
    r->gen = gen;
    r->bmp = std::make_shared<formats::Bitmap>(std::move(f->bmp));
    return r;
}

namespace {
// a cached file as it is now: the game did not write it again since it was read
template <class T>
bool current(const std::shared_ptr<T>& p, const std::string& key) {
    return p && p->gen == platform::vfs().generation(key);
}
}

std::shared_ptr<AnnData> Resources::ann(const std::string& path) {
    std::string key = platform::Vfs::normalize(path);
    if (auto p = anns_[key].lock(); current(p, key)) return p;
    auto a = loadAnn(key);
    if (a) anns_[key] = a;
    return a;
}

std::shared_ptr<AnnData> Resources::ann(const std::string& path, int priorCompression) {
    auto a = ann(path);
    if (!a || priorCompression == 0 || !a->file.usesPriorCompression) return a;
    return loadAnn(platform::Vfs::normalize(path), priorCompression);
}

std::shared_ptr<const audio::Pcm> Resources::sound(const std::string& path) {
    std::string key = platform::Vfs::normalize(path);
    if (auto p = sounds_[key].lock(); current(p, key)) return p;
    auto p = loadSound(key);
    if (p) sounds_[key] = p;
    return p;
}

std::shared_ptr<ImgData> Resources::img(const std::string& path) {
    std::string key = platform::Vfs::normalize(path);
    if (auto p = imgs_[key].lock(); current(p, key)) return p;
    // (a picture kept from the game before this one stands for the file's read: keepImgs)
    auto kept = keptImgs_.find(key);
    auto r = kept != keptImgs_.end() && current(kept->second, key) ? kept->second : loadImg(key);
    if (r) imgs_[key] = r;
    if (r && holdImgs_) heldImgs_.push_back(r);
    return r;
}

Resources::KeptImgs Resources::liveImgs() const {
    KeptImgs out;
    // one read from the save folder is left out: the game data stays as it is while the process runs, the saves are
    // written by more than the game (the box's load of saves between two games), which no generation tells
    for (auto& [key, weak] : imgs_)
        if (auto p = weak.lock(); current(p, key) && !platform::vfs().inSaveFolder(key)) out.push_back({key, p});
    return out;
}

gfx::KeptBackground Resources::takeBackground(const std::string& key) {
    if (!keptBkg_ || keptBkg_.key != key) return {};
    gfx::KeptBackground b = std::move(keptBkg_);
    keptBkg_ = {};
    if (b.gen != platform::vfs().generation(key) || platform::vfs().inSaveFolder(key)) return {};
    return b;
}

void Resources::keepImgs(KeptImgs&& kept) {
    for (auto& [key, p] : kept)
        if (p && p->bmp) keptImgs_[key] = std::move(p);
}

std::shared_ptr<ImgData> Resources::cachedImg(const std::string& path) {
    std::string key = platform::Vfs::normalize(path);
    auto it = imgs_.find(key);
    auto p = it == imgs_.end() ? nullptr : it->second.lock();
    return current(p, key) ? p : nullptr;
}

void Resources::adopt(Prepared& p) {
    // a file the scene going away still holds: the holder keeps that one, decoded as it is. it
    // would go with the old scene and be read again on the spot, whatever was prepared. every
    // restart of a scene (a crash in TUNEL) came through here
    // one read before the game wrote the file again (ric's ARCADE names $COMMON\ZOOM.IMG, read ahead with the
    // last fight's picture, which BEHGOTOMAGIC saves anew before MAGIC loads it) is dropped: the load reads it then
    auto take = [](auto& cache, auto& list) {
        for (auto& [k, v] : list) {
            if (!v) continue;
            if (auto old = cache[k].lock(); current(old, k)) v = old;
            else if (current(v, k)) cache[k] = v;
            else v.reset();
        }
    };
    take(anns_, p.anns);
    take(imgs_, p.imgs);
    take(sounds_, p.sounds);
}

}
