#pragma once
// FILTER: CMC_Filter (N 0x1005d220 / W 0x1005d6a0, type 0x7de) with its runner and the dynamic
// filters behind it, CGraphDynamicFilterIfc (N 0x1005b800 / W 0x1005bc80) and the six kinds of
// createFilter N 0x1005cf00 / W 0x1005d380: FADEIN, FADEOUT, FADEINOUT, PATH, WATER, WAVING. a
// dynamic filter ticks every record it has started from a 1 ms CXTimer entry. unreachable in
// RiKN/RiKwA: no TYPE=FILTER element in either game (conditions,
// expressions and filters, Difference 10)
#include "engine/state/io.h"
#include "objects/object.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace bloomoo::gfx {
class Drawable;
}

namespace bloomoo::formats {
struct Bitmap;
}

namespace bloomoo::engine {
class Engine;
}

namespace bloomoo::objects {

class Filter;

// CGraphDynamicFilterIfc and the six kinds (the class vtables N 0x1019948c FadeIn, 0x101995c4
// FadeOut, 0x1019961c FadeInOut, 0x10199674 Path, 0x10199724 Water, 0x10199794 Waving)
class DynamicFilter {
public:
    enum class Kind { FadeIn, FadeOut, FadeInOut, Path, Water, Waving };
    // the kind's ctor: CGraphDynamicFilterIfc(window) 0x1005b800 (CGraphFilterIfc, the 1 ms
    // CXTimer entry, the notifier CXArray at +0x14), then its settings (+8)
    DynamicFilter(engine::Engine* window, Container* container, Kind k);
    // ~CGraphDynamicFilterIfc 0x1005bae0: CXTimer::remove, the notifier array deleted, then as
    // ~CGraphFilterIfc: unlinkAll through the base vt 0x14 (every record dropped, nothing put back)
    ~DynamicFilter();
    DynamicFilter(const DynamicFilter&) = delete;
    DynamicFilter& operator=(const DynamicFilter&) = delete;

    Kind kind;
    // the settings (+8): +4 the type id, +8 ONEATTIME, then the kind's own
    struct Settings {
        int id = 0;                // +4
        bool oneAtTime = false;    // +8
        double speed = 0.1;        // Fade +0x10
        double start = 0, end = 0; // Fade +0x18, +0x20
        int pathSpeed = 1;         // Path +0xc
        std::string pathDef;       // Path +0x10
        bool looped = false;       // Path +0x20
        double factor = 1.1;       // Water +0x10
        int amplitude = 4;         // Waving +0xc
        double density = 1.0;      // Waving +0x10
    } settings;
    // the settings' vt 0 (key, value) 0x1005d4b0: Fade 0x1005aba0, Path 0x1005adc0, Water
    // 0x1005afb0, Waving 0x1005b0d0, each passing an unknown key to 0x1005a820 (ONEATTIME)
    void setProperty(const std::string& key, const std::string& value);

    // a record (CGraphFilterObjectsIfc, 0x20 bytes) and its environment (+0x14)
    struct Record {
        gfx::Drawable* gfx = nullptr;   // +0x10
        Object* obj = nullptr;          // +0x18
        uint64_t objUid = 0;
        bool running = false;           // +0x1c
        Object* owner = nullptr;        // the object behind gfx, for its liveness
        uint64_t ownerUid = 0;
        int step = 0;                   // e +4: vt 4 +1, vt 8 0, vt 0xc read
        // Fade (CGraphFilterEnvironment_Fade, 0x18 bytes): +8 the opacity, +0x10 FADEINOUT's
        // direction, which no ctor writes (new(0x18) leaves the heap's byte)
        double value = 0;
        bool dir = false;
        bool dirWritten = false;
        // Path (CGraphFilterEnvironment_Path, 0x28): +8, +0xc the start point, +0x10, +0x18 the
        // moved fraction, +0x20 the vector index
        int px = 0, py = 0;
        double fx = 0, fy = 0;
        int seg = 0;
        // Water (CGraphFilterEnvironment_Water, 0x20): +8 / +0xc the sin / cos of each pixel's
        // distance from the centre, +0x10 the factor they were made for, +0x18 the pixels at link
        std::vector<float> wsin, wcos;
        double waterFactor = 0;
        std::vector<uint16_t> orig;
        // Waving (CGraphFilterEnvironment_Waving, 0x14): +8 the counter (0..100), +0xc / +0x10
        // the pixels and the alpha the image had before the first wave
        int counter = 0;
        std::optional<std::vector<uint16_t>> savedPx;
        std::optional<std::vector<uint8_t>> savedAlpha;
        // the same for any graphics object but an IMAGE: the pointers +0x44 / +0xb0 held (a
        // CAnimo's frame buffer by the frame's index); unset while GetDataPtr was null
        struct Kept {
            std::shared_ptr<formats::Bitmap> bmp;
            int frame = -1;
            bool set = false;
        };
        Kept kept;
    };
    const std::vector<std::unique_ptr<Record>>& records() const { return records_; }

    // vt 4 unlinkAll 0x1005a990, vt 8 link 0x1005a9e0, vt 0x10 unlink 0x1005aaa0
    void unlinkAll();
    void link(gfx::Drawable* d, Object* o);
    void unlink(gfx::Drawable* d);
    // vt 0x24 isRunning 0x1005b8f0, vt 0x2c start 0x1005b9e0, vt 0x34 stop 0x1005ba50: the
    // graphics object is compared with each record's +0x10 by address
    bool isRunning(const void* d) const;
    void start(const void* d);
    void stop(const void* d);
    // CTimerNotificator vt 0 0x1005bbc0: the 1 ms entry
    void tick();
    // +0x14 vt 0x2c: createFilter adds the CMC_Filter's notifier side
    void addNotifier(Filter* f) { notifiers_.push_back(Notifier{f}); }
    // the CMC_Filter behind a notifier is gone (its dtor; a filter leaked by serialize stays)
    void dropNotifier(const Filter* f);

private:
    template <class T>
    friend struct engine::state::StateIo;
    engine::Engine* window_;
    Container* container_;  // Path's +0x18, the container getObject(PATHDEF) asks
    std::vector<std::unique_ptr<Record>> records_;
    struct Notifier {
        Filter* f;
        bool dangling = false;
    };
    std::vector<Notifier> notifiers_;
    // Water's +0x18 / +0x1c: 51 floats each
    std::vector<float> sin51_, cos51_;
    Record* find(const void* d) const;
    void waterTables(Record* r, double factor, int w, int h);
    // vt 0x14 of every kind: CGraphFilterIfc's 0x1005aa70 (out of the list, deleted)
    void removeRecord(Record* r);
    // vt 0x20 createRecord: Fade 0x1005c030 / 0x1005c220 / 0x1005c380, Path 0x1005c5d0, Water
    // 0x1005ca30, Waving 0x1005ce30
    std::unique_ptr<Record> createRecord(gfx::Drawable* d, Object* o);
    // the record's vt 0x28 (settings, on): Fade 0x1005bfb0, Path 0x1005c570, Water 0x1005bef0,
    // Waving 0x1005ce10
    void setRunning(Record* r, bool on);
    // vt 0x38 the kernel: FadeIn 0x100b31a0, FadeOut 0x100b3270, FadeInOut 0x100b3340, Path
    // 0x100b6f40, Water 0x100b7370, Waving 0x100b7530; true ends the run
    bool kernel(Record* r);
    // the WAVING kernel 0x100b7530 on an ANIMO, TEXT, CANVAS, PATTERN or VGO: the pointers at
    // +0x44 / +0xb0, not copies
    void wavingOther(Record* r);
    // 0x1005b920 (vt 0), 0x1005b960 (vt 4), 0x1005b9a0 (vt 8): each notifier with the record
    void notify(int slot, Record* r);
    bool alive(const Record* r) const;
};

class Filter : public Object {
public:
    Filter(Container* c, const script::CnvElement* e);
    // ~CMC_Filter 0x1005b200 (deleting 0x1005d1f0): +0x4c deleted
    ~Filter() override;
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;
    // getBehavioursList N 0x1005b2c0
    std::vector<std::string> signalNames() const override {
        return {"ONINIT", "ONDONE", "ONSIGNAL", "ONSTARTED", "ONFINISHED", "ONTICK"};
    }
    // vt 0x2c N 0x1005b2b0: true. vt 0x30 is CMC_Object::done, no records are let go at unload
    bool doneFirst() const override { return true; }
    // toString N 0x1005b3e0 / W 0x1005b860 (vt 0x1c): "Filter"
    CxBuf toStringBuf() const override;
    // CMC_Filter::serialize N 0x1005d360 / W 0x1005d7e0 (vt 0x98): CMC_Object::serialize;
    // storing << ACTION; loading >> ACTION, then createFilter again (the old filter is leaked
    // and keeps its timer entry, its records and this notifier)
    void archive(XArchive& ar) override;
    std::string action;  // +0x50
    DynamicFilter* filter() const { return filter_; }
    // the notifier side (+0x48, CMC_Filter's own vtable N 0x10199330): vt 0 0x1005b410
    // started, vt 4 0x1005b520 finished, vt 8 0x1005b630 tick
    void onStarted(DynamicFilter::Record* r);
    void onFinished(DynamicFilter::Record* r);
    void onTick(DynamicFilter::Record* r);

private:
    template <class T>
    friend struct engine::state::StateIo;
    // createFilter N 0x1005cf00: the kind by operator== on ACTION, then this added to the
    // filter's notifiers; an unknown ACTION keeps +0x4c and adds to it (null: a crash)
    void createFilter();
    DynamicFilter* filter_ = nullptr;  // +0x4c
    void signal(const char* sig, DynamicFilter::Record* r, bool flag);
};

// for a save state: the filters a serialize replaced and leaked, which tick on with no CMC_Filter
size_t leakedFilterCount();

}
