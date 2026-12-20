// CAnimo's and CAnimo6's export-only functions (port wave 9b). N and W the same with the addresses
// masked but GetEventFrame (vt 0x11c, W 0x120) and CAnimo6's ctor (W's CAnimo is longer); each
// body's only reference is its stub, whose only one is the export table: unreachable in RiKN/RiKwA
#include "objects/animo.h"

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/paths.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "script/cnv.h"

namespace bloomoo::objects {

// GetEventInfo N 0x100144a0 / W 0x10014650: GetEventNo(int) (-1 the current event), then
// +0x1dc[e] with no test: an index outside the table (or no table before a load) reads past it
const formats::AnnEvent* Animo::GetEventInfo(int e) const {
    // riu 0x10003940: no GetEventNo, -1 reads before the table
    if (e == -1 && !engine::game().animoSetEventFrameRaw) e = ev;
    if (e < 0 || e >= numEvents()) {
        if (strictMode()) strictCrash("CAnimo::GetEventInfo 0x100144a0 (event outside +0x1dc)");
        return nullptr;
    }
    return &events()[e];
}

// GetFrameInfo N 0x100144c0 / W 0x10014670: GetEventNo(int); +0x1e0 null (no load) or its row
// null: 0; else the row's record pointer at fr, no test. an event without frame records reads as
// a null row here; the event index and fr outside the tables read past them
const formats::AnnFrameRef* Animo::GetFrameInfo(int e, int fr) const {
    // riu 0x10003980: no GetEventNo
    if (e == -1 && !engine::game().animoSetEventFrameRaw) e = ev;
    if (!data_) return nullptr;
    if (e < 0 || e >= numEvents()) {
        if (strictMode()) strictCrash("CAnimo::GetFrameInfo 0x100144c0 (event outside +0x1e0)");
        return nullptr;
    }
    const formats::AnnEvent& E = events()[e];
    if (E.refsPastBlock) {
        if (strictMode()) strictCrash("CAnimo::GetFrameInfo 0x100144c0 (an old layout's row past +0x1e0)");
        return nullptr;
    }
    if (E.frames.empty()) return nullptr;
    if (fr < 0 || fr >= (int)E.frames.size()) {
        if (strictMode()) strictCrash("CAnimo::GetFrameInfo 0x100144c0 (frame outside the row)");
        return nullptr;
    }
    return &E.frames[fr];
}

// CAnimo::GetFrame(int) N 0x100a89b0 (stub 0x10002743, CAnimo6 vt 0x11c; W 0x1000275c at vt
// 0x120): -1 is +0x214; below +0x210 (signed) +0x228[i], else 0. a negative index reads before
// the table
gfx::Drawable* Animo::GetFrame(int i) {
    if (i == -1) i = image;
    if (i >= numImages()) return nullptr;
    if (i < 0) {
        if (strictMode()) strictCrash("CAnimo::GetFrame 0x100a89b0 (index before +0x228)");
        return nullptr;
    }
    if ((int)frameObjs_.size() < numImages()) frameObjs_.resize(numImages());
    if (!frameObjs_[i]) frameObjs_[i] = std::make_unique<FrameObject>(*this, i);
    return frameObjs_[i].get();
}

// GetEventFrame N 0x100ab130 / W 0x100ab900: GetFrame of the word at +0x1dc[e] +0x22 [fr]
// (zero extended), neither index tested
gfx::Drawable* Animo::GetEventFrame(int e, int fr) {
    if (e < 0 || e >= numEvents() || fr < 0 || fr >= (int)events()[e].imageIndex.size()) {
        if (strictMode()) strictCrash("CAnimo::GetEventFrame 0x100ab130 (event or frame outside its table)");
        return nullptr;
    }
    return GetFrame((uint16_t)events()[e].imageIndex[fr]);
}

// getLoadAtStart N 0x100ab160 / W 0x100ab930: the byte +0x218, which only setLoadAtStart writes
bool Animo::getLoadAtStart() const {
    if (loadAtStart_ < 0) {
        if (strictMode()) strictCrash("CAnimo::getLoadAtStart 0x100ab160 (+0x218 never written)");
        return false;
    }
    return loadAtStart_ != 0;
}

// getCurrentEventName N 0x100ad6f0 / W 0x100adec0: CXString(+0x1dc[+0x220]), the record's name,
// no test of +0x220
std::string Animo::getCurrentEventName() const {
    if (ev < 0 || ev >= numEvents()) {
        if (strictMode()) strictCrash("CAnimo::getCurrentEventName 0x100ad6f0 (+0x220 outside +0x1dc)");
        return "";
    }
    return events()[ev].name;
}

// SetEventFrame(CXString, int) N 0x100ae7c0 / W 0x100aefb0: resolveEventName (upper cased on both
// sides); found: SetEventFrame(int, int)
void Animo::setEventFrame(const std::string& event, int fr) {
    int e = eventByName(event);
    if (e != -1) setEventFrame(e, fr);
}

// CAnimo6(CWindow*, CMElement*) N 0x100afd80 / W 0x100b0760 (masked the same but the vtable
// slots, W's CAnimo being 4 bytes longer): CAnimo(window), RELEASEAFTERUSE, PRELOAD (its value
// empty: 1, else getPropertyBoolValue), FILENAME into +0x15c; a name of length above 0 and PRELOAD
// 1: Load. VISIBLE false: releaseAfterUse (CPlayable vt 0x14, N 0x100126c0) true: vt 0x16c (N
// 0x100af660), then Visible(0). last +0x16d = RELEASEAFTERUSE, so the vt 0x14 test reads the
// ctor's 0 and vt 0x16c never runs
std::unique_ptr<Animo> Animo::fromElement(Container* window, const script::CnvElement& e) {
    auto a = std::make_unique<Animo>(window, nullptr);
    bool rau = e.getBool("RELEASEAFTERUSE");
    bool preload = e.get("PRELOAD").empty() || e.getBool("PRELOAD");
    a->initPlayer(e.get("FILENAME"), preload);
    if (!e.getBool("VISIBLE")) {
        if (a->flushAfterPlayed && strictMode()) strictCrash("CAnimo6::CAnimo6 0x100afd80 (vt 0x16c)");
        a->setVisible(false);
    }
    a->flushAfterPlayed = rau;
    return a;
}

// CAnimo6(CWindow*, CXString) N 0x100af240 -> CAnimo(CWindow*, CXString) N 0x100af030: the
// CAnimo(CWindow*) defaults, CAnimationManager::add, Load(name) with no test of the name (an
// empty one fails its open: the load's failure path), +0xb5 1
std::unique_ptr<Animo> Animo::fromFile(Container* window, const std::string& name) {
    auto a = std::make_unique<Animo>(window, nullptr);
    a->initPlayer(name, false);
    if (auto* en = a->eng()) {
        std::string path = engine::resolveFile(name, window ? window->fileDir() : "");
        a->loadAnnFile(name.empty() ? nullptr : en->resources().ann(path, a->packState()));
    }
    return a;
}

// getCenterPoint N 0x100ab8e0: frame object 0's +0x38 / 2, +0x3c / 2. no frames: +0x228 null or
// empty, read through
void Animo::getCenterPoint(int32_t* p) const {
    if (numImages() < 1) {
        if (strictMode()) strictCrash("CAnimo::getCenterPoint 0x100ab8e0 (no +0x228[0])");
        p[0] = p[1] = 0;
        return;
    }
    p[0] = frameW(0) / 2;
    p[1] = frameH(0) / 2;
}

// CAnimo6::getRect N 0x100af770: the current frame object's {x, y, x + w, y + h} (its +0x7c,
// +0x80, +0x38, +0x3c) moved by the global position. +0x214 outside the frames reads past +0x228
gfx::Rect Animo::getRect() const {
    if (plainCAnimo) return boundingBox();
    if (image < 0 || image >= numImages()) {
        if (strictMode()) strictCrash("CAnimo6::getRect 0x100af770 (+0x214 outside +0x228)");
        return {};
    }
    int x = imageX(image), y = imageY(image);
    return {x + gx_, y + gy_, x + frameW(image) + gx_, y + frameH(image) + gy_};
}

}

namespace bloomoo::objects {
// SetFPS N 0x100143e0: below 1 is 1. riu 0x100038c0: +0x1e4 as it is
void Animo::SetFPS(int f) { fps = f < 1 && !engine::game().animoSetFpsRaw ? 1 : f; }
}
