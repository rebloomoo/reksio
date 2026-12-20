#pragma once
// decoded graphics shared between objects using the same file (CResourcesManager)
#include "audio/pcm.h"
#include "formats/ann.h"
#include "formats/image.h"
#include "gfx/surface.h"

#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace bloomoo::engine {

struct AnnData {
    formats::AnnFile file;
    // for a save state: the +0xc4 of the animo that loaded it, which a PAK or PIK file's frames depend on (0 for the
    // cached one). nothing else reads it
    int prior = 0;
    // platform::Vfs::generation of the file when it was read: the caches take another as stale
    uint64_t gen = 0;
    // frames decode on a worker right after the load; a frame wanted before its turn decodes
    // at once on the caller (whoever gets there first does it, the other waits)
    const formats::Bitmap& image(int i);
    void decodeAllInBackground(const std::shared_ptr<AnnData>& self);
    // decoded already (never blocks); otherwise the frame is queued ahead of everything else
    bool ready(int i);
    // the rle alpha stream frame i keeps while it is packed (formats::annRleAlpha; empty when it keeps none), made
    // once on the first ask
    const std::vector<uint8_t>& rleAlpha(int i);

private:
    struct Slot {
        std::once_flag once;
        std::shared_ptr<formats::Bitmap> bmp;
        std::atomic<bool> done{false};
        std::atomic<bool> asked{false};
    };
    std::weak_ptr<AnnData> self_;
    std::unique_ptr<Slot[]> slots_;
    size_t nslots_ = 0;
    std::mutex rleMu_;
    std::vector<std::unique_ptr<std::vector<uint8_t>>> rle_;
    void prepare();
    // frame i decoded once; a frame with the same pixels as an earlier one shares its bitmap
    const std::shared_ptr<formats::Bitmap>& decoded(int i);
};

struct ImgData {
    int x = 0, y = 0;
    int compression = 0;  // the file's +0x18 as CImage::Load(CFile*) leaves +0xc4 (2 for a size mismatch)
    int comp = 0;         // +0xc4 after the load (4: RLE kept packed)
    uint32_t alphaSize = 0;  // +0xa0 after the load
    std::shared_ptr<formats::Bitmap> bmp;
    uint64_t gen = 0;  // as AnnData::gen
};

class Resources {
public:
    // logical vfs path, null when missing or broken. a cached file the game wrote again since it was read is
    // read anew, as the dll's loads read the file each time (a holder of the old one keeps it)
    std::shared_ptr<AnnData> ann(const std::string& path);
    // the same for an animo whose +0xc4 is `priorCompression` before the load: a PAK or PIK
    // file depends on it (formats::AnnFile::usesPriorCompression), one read anew and not kept
    std::shared_ptr<AnnData> ann(const std::string& path, int priorCompression);
    std::shared_ptr<ImgData> img(const std::string& path);
    // a save state's load: every picture img() gives stays held until the load's end, so the scene's background the
    // boot decoded is not decoded again for the canvas's part (rikn DOROZKA: 180 ms of a 500 ms load). the cache
    // itself is as ever, a held one is found by the same check
    void holdImgs(bool on) {
        holdImgs_ = on;
        if (!on) heldImgs_.clear(), keptImgs_.clear(), keptBkg_ = {};
    }
    // a state loaded into the running game, of the scene it is in (app_main.cpp gKeptPictures): the pictures the game
    // going away has decoded are handed to the one that starts, so the load does not decode them again (rikn DOROZKA's
    // background: 180 ms, 440 ms on the web). liveImgs is the going one's cache as it is now, keepImgs gives it to
    // the new one for the length of one load (dropped with holdImgs(false)). a kept picture is no part of the cache:
    // img() takes one in place of the file's read, by the same check (not one the game wrote again since), and
    // cachedImg sees it only from then on, as it sees a read one. nothing writes into a cached picture (an IMAGE
    // copies before its first write, Image::own), so a kept one is the file's decode bit by bit
    using KeptImgs = std::vector<std::pair<std::string, std::shared_ptr<ImgData>>>;
    KeptImgs liveImgs() const;
    void keepImgs(KeptImgs&& kept);
    // the same for the scene's background, which the canvas keeps as a surface and no picture: the surface of the
    // game going away (gfx::KeptBackground, Canvas::keepBkg), for the canvas that draws that file next
    // (canvasobserver.cpp). takeBackground gives it once, when it is of that file as it is now and no save's
    void keepBackground(gfx::KeptBackground&& b) { keptBkg_ = std::move(b); }
    gfx::KeptBackground takeBackground(const std::string& key);
    // the cached picture only, nothing read (CResourcesManager::get without a Load)
    std::shared_ptr<ImgData> cachedImg(const std::string& path);
    // decoded sound, shared while anything holds it
    std::shared_ptr<const audio::Pcm> sound(const std::string& path);

    // the loaders without the cache: safe on a worker thread
    static std::shared_ptr<AnnData> loadAnn(const std::string& key, int priorCompression = 0);
    static std::shared_ptr<ImgData> loadImg(const std::string& key);
    static std::shared_ptr<const audio::Pcm> loadSound(const std::string& key);

    // files loaded ahead on a worker (scene preparation); the holder keeps them alive
    struct Prepared {
        std::vector<std::pair<std::string, std::shared_ptr<AnnData>>> anns;
        std::vector<std::pair<std::string, std::shared_ptr<ImgData>>> imgs;
        std::vector<std::pair<std::string, std::shared_ptr<const audio::Pcm>>> sounds;
    };
    void adopt(Prepared& p);

private:
    std::map<std::string, std::weak_ptr<AnnData>> anns_;
    std::map<std::string, std::weak_ptr<ImgData>> imgs_;
    bool holdImgs_ = false;
    std::vector<std::shared_ptr<ImgData>> heldImgs_;
    std::map<std::string, std::shared_ptr<ImgData>> keptImgs_;
    gfx::KeptBackground keptBkg_;
    std::map<std::string, std::weak_ptr<const audio::Pcm>> sounds_;
};

}
