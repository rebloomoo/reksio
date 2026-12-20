// risp's CUnit6 (PIKLib61.dll, read with rea ghidra, p6), the parts riu's CUnit6 lacks. risp has one unit, the
// "Default" one CUnitContainer6 0x1005f050 makes; CMC_Scene::initialize 0x10038d70 renames it to the scene (setUnitName
// with the scene's name) before it calls the unit's initialize (vt 0x20), so the unit's "dynamic cnv" is the scene's
// own NAME.cnv read a second time. the scene's MUSIC element ("music:type=MUSIC", "music:filename=...") is how every
// risp scene gets its music: no scene of application.def has a MUSIC property.
//
// - initialize 0x1005d360 (vt 0x20, (data, scene, unit)): +0xa4 0, +0xac 1, +0x98 the scene; +0xe4 = the given unit's
//   getMusicFileName (vt 0x74, 0x1005f020: +0xe4) or ""; a FUN_10060480 (+0xd0) and a CRandomPlayable (+0xd4, the
//   unit as its notifier); loadDynamicCnv; loadDefaultPlaylist; setBackground (vt 0x7c); the key and mouse listeners
// - loadDynamicCnv 0x1005dbe0: getUnitName + ".cnv" (0x100a2068); CPath::FileExists: CMElementsLoader::load into +0xb4,
//   then the scene's resolveObjects and the unit's resolveObjects (vt 0x68, 0x1005def0: scene-risp's row) on it
// - loadDefaultPlaylist 0x1005dd60: getUnitName + ".pls" (0x100a28bc); when it exists a CPlaylist (new 0x90) at +0xc4,
//   its vt 0x28 load, and on true the unit (+0x2c) as its notifier. RiSP-piklib61 ships no .pls
// - onInitialUpdate 0x1005d510: +0x74 = 1, every playable of +0xc0 (putOnPlayList 0x1005cbd0: the elements with
//   PLAY true) gets vt 0x2c, +0xc0 cleared (vt 0x4c), the playlist's vt 0x34, then startMusic (vt 0x6c)
// - startMusic 0x1005e760 (vt 0x6c): see unitStartMusicRisp
// - stopMusic 0x1004bc40 (vt 0x70): the ICF empty body
// - done 0x1005d5c0 (vt 0x34, (data, scene, unit)): +0x50 0, the refresh screen flushed, StopMusic when no unit was
//   given, the background cleared, +0x98 / +0xac / +0x74 0, the CRandomPlayable deleted; every object of +0xb8 and
//   every playable of +0xbc whose name isToDestroy (vt 0x38) is taken out, off the refresh screen and deleted; +0xb4
//   deleted; the listeners removed; the resources flushed; the playlist and +0xd0 deleted; +0xa8 cleared
// - getObject 0x1005d8d0 / removeObject 0x1005d980 / addObject 0x1005da00 over +0xb8 and getPlayable 0x1005da80 /
//   removePlayable 0x1005db50 / addPlayable 0x1005da40 over +0xbc; isToDestroy 0x1005ede0; getChildren 0x1005dbd0
#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_core_risp.h"
#include "engine/random.h"
#include "engine/scene.h"
#include "engine/unit_risp.h"
#include "objects/behaviour.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/xstring.h"

#include <cstdio>

namespace bloomoo::engine {

UnitRisp& unitRisp() {
    static UnitRisp u;
    return u;
}

void unitResetRisp() {
    UnitRisp& u = unitRisp();
    u.name.clear();
    u.elements.reset();
    u.objects.clear();
    u.playables.clear();
    u.toPlay.clear();
    u.pl.reset();
    u.playlist = false;
    u.retCode = 0;
    u.initialized = false;
    u.updated = false;
    u.scenes.clear();
}

// CMElements::get 0x100422e0: the name upper cased, each element's name upper cased, the first equal one
static const script::CnvElement* elementsGet(const script::CnvFile& f, const std::string& name) {
    const std::string u = script::upper(name);
    for (const auto& e : f.elements)
        if (script::upper(e->name) == u) return e.get();
    return nullptr;
}

bool unitIsToDestroyRisp(const UnitRisp& u, const std::string& name) {
    // CMElements::contains 0x100423c0: each element's name upper cased against the name as given (not upper cased)
    if (!u.elements) return false;
    for (const auto& e : u.elements->elements)
        if (script::upper(e->name) == name) return true;
    return false;
}

const script::CnvFile* unitGetChildrenRisp(const UnitRisp& u, const std::string&) {
    // getChildren 0x1005dbd0 shares its body with CBigFile::GetOffset and CMC_Episode::getObject (ICF): the string
    // destroyed, eax as the caller left it. no caller in risp (export table only): the port answers +0xb4
    return u.elements.get();
}

// getObject 0x1005d8d0 / getPlayable 0x1005da80: the name upper cased, the first entry whose name equals it
// (CXString operator==, the entry's name not upper cased); none: 0
UnitRisp::Entry* unitFindRisp(std::vector<UnitRisp::Entry>& list, const std::string& name) {
    const std::string u = script::upper(name);
    for (auto& e : list)
        if (e.name == u) return &e;
    return nullptr;
}

// addObject 0x1005da00 / addPlayable 0x1005da40: added (vt 0x28) unless the get of its name finds one. addObject
// looks up the unit's own name (+0x30), not the object's: the decompile's CXString copy of this + 0x30
void unitAddObjectRisp(UnitRisp& u, UnitRisp::Entry e) {
    if (unitFindRisp(u.objects, u.name)) return;
    u.objects.push_back(std::move(e));
}

void unitAddPlayableRisp(UnitRisp& u, UnitRisp::Entry e) {
    if (unitFindRisp(u.playables, e.name)) return;
    u.playables.push_back(std::move(e));
}

// removeObject 0x1005d980 / removePlayable 0x1005db50: the get (vt 0x50 / 0x60); found: removed (vt 0x3c) and
// deleted (vt 0 with 1)
static void unitRemove(std::vector<UnitRisp::Entry>& list, const std::string& name) {
    UnitRisp::Entry* e = unitFindRisp(list, name);
    if (!e) return;
    UnitRisp::Entry gone = std::move(*e);
    list.erase(list.begin() + (e - list.data()));
    if (gone.destroy) gone.destroy();
}

void unitRemoveObjectRisp(UnitRisp& u, const std::string& name) { unitRemove(u.objects, name); }
void unitRemovePlayableRisp(UnitRisp& u, const std::string& name) { unitRemove(u.playables, name); }

bool unitOnPlayableRisp(UnitRisp&, int) { return false; }

bool unitLoadDynamicCnvRisp(UnitRisp& u, const std::string& path) {
    auto data = platform::vfs().read(path);
    if (!data) return false;
    u.elements = std::make_unique<script::CnvFile>(script::parseCnv(*data));
    // the scene's resolveObjects and the unit's (vt 0x68, 0x1005def0) on the elements are scene-risp's rows; the
    // port's scene makes its objects from the same file itself
    return true;
}

bool unitLoadDefaultPlaylistRisp(Engine& e, UnitRisp& u, const std::string& path) {
    if (!platform::vfs().exists(path)) return false;
    // new CPlaylist(window, unit) at +0xc4 and its vt 0x28 load (risp-seq2's CPlaylist); its notifier the unit
    u.playlist = true;
    if (auto f = game().playlistLoadRisp) return f(e, path);
    if (objects::strictMode()) objects::strictCrash("CUnit6::loadDefaultPlaylist 0x1005dd60 (a .pls: CPlaylist not ported yet)");
    std::fprintf(stderr, "risp: %s would be the unit's playlist (CPlaylist); left out\n", path.c_str());
    return false;
}

namespace {
// the unit as its playlist sees it (+0x48 of the CPlaylist): getObject vt 0x50, getPlayable vt 0x60,
// addRandomPlayable vt 0x94, setRetCode 0x1005ed10; and as the playlist's notifier (+0x2c): CUnit6 has no
// onPlaylist* of its own, its slots are CPlaylistNotifier's (false; onPlaylistObjectNotFound true)
struct UnitSide final : objects::PlaylistUnitRisp, objects::PlaylistNotifierRisp {
    objects::PlaylistItemRisp* getObject(const std::string& name) override {
        UnitRisp::Entry* e = unitFindRisp(unitRisp().objects, name);
        return e ? e->item : nullptr;
    }
    objects::PlaylistItemRisp* getPlayable(const std::string& name) override {
        UnitRisp::Entry* e = unitFindRisp(unitRisp().playables, name);
        return e ? e->item : nullptr;
    }
    // addRandomPlayable 0x1005ed30: the unit's CRandomPlayable (+0xd4) vt 0x20 with the four. the port's
    // CRandomPlayable entries live on the animo (PLAYRAND), so the item adds itself
    void addRandomPlayable(objects::PlaylistItemRisp* p, double f, int c, const std::string& s) override {
        if (p) p->addRandom(f, c, s);
    }
    void setRetCode(int code) override { unitRisp().retCode = code; }
};
UnitSide& unitSide() {
    static UnitSide s;
    return s;
}
}

objects::PlaylistUnitRisp& unitPlaylistSideRisp() { return unitSide(); }

// loadDefaultPlaylist 0x1005dd60 after the FileExists: new CPlaylist(window, unit) (0x90 bytes) at +0xc4, its vt 0x28
// load(path); true: addNotifier(the unit's +0x2c side). the playlist stays at +0xc4 either way
bool unitPlaylistLoadRisp(Engine& e, const std::string& path) {
    UnitRisp& u = unitRisp();
    auto make = game().playlistMake;
    if (!make) return false;
    const size_t slash = path.find_last_of('/');
    const std::string dir = slash == std::string::npos ? std::string() : path.substr(0, slash);
    const std::string file = slash == std::string::npos ? path : path.substr(slash + 1);
    u.pl = make(e, &unitSide(), dir);
    if (!u.pl->load(file)) return false;
    u.pl->addNotifier(&unitSide());
    return true;
}

// onCanvasRefreshed 0x1005d590: +0xc4 set: its vt 0x2c (CPlaylist::onCanvasRefreshed 0x100484f0)
void unitCanvasRefreshedRisp() {
    if (auto& pl = unitRisp().pl) pl->onCanvasRefreshed();
}

static std::string plsPath(const std::string& cnvPath) {
    return cnvPath.size() > 4 ? cnvPath.substr(0, cnvPath.size() - 4) + ".pls" : cnvPath + ".pls";
}

void unitSceneInitRisp(Engine& e, SceneBase& s, SceneBase* prev) {
    UnitRisp& u = unitRisp();
    // CMC_Scene::initialize 0x10038d70: the scene's unit (+0x150) set once, never cleared; setUnitName(the scene's
    // name). the given unit is prev's (+0x150) when the scene's +0x168 is set (scene-risp's), else none: the port
    // gives the unit when prev had one
    const bool given = prev && u.scenes.count(prev);
    u.scenes.insert(&s);
    u.name = script::upper(s.name());
    u.initialized = true;
    // +0xe4: the given unit's getMusicFileName, else "" (one unit: its own +0xe4 kept)
    if (!given) e.lastMusic = "";
    u.elements.reset();
    if (unitLoadDynamicCnvRisp(u, s.cnvPath())) {
        // loadDynamicCnv 0x1005dbe0: CMC_Scene::resolveObjects 0x10039d60 took the types it knows (the port's scene made
        // them from the same file), the unit's resolveObjects (vt 0x68) gets what is left; its answer deleted
        std::vector<const script::CnvElement*> left;
        for (const auto& el : u.elements->elements)
            if (!el->has("TYPE") || !game().typeKnown || !game().typeKnown(el->get("TYPE"))) left.push_back(el.get());
        unitResolveObjectsRisp(e, &s, u, left);
    }
    unitLoadDefaultPlaylistRisp(e, u, plsPath(s.cnvPath()));
}

void unitSceneDoneRisp(Engine& e, SceneBase& s, SceneBase* next) {
    UnitRisp& u = unitRisp();
    // CMC_Scene::unload 0x10039170: done(0, this, next ? next->getUnit() : 0); a scene never initialized has none
    const bool given = next && u.scenes.count(next);
    if (!given) e.stopMusic();
    u.initialized = false;
    u.updated = false;
    // the objects and playables named in the dynamic cnv, each over the list's copy (vt 0x10) from 0
    for (auto* list : {&u.objects, &u.playables}) {
        std::vector<UnitRisp::Entry> copy;
        for (auto& x : *list) copy.push_back({x.name, nullptr});
        for (auto& c : copy)
            if (unitIsToDestroyRisp(u, c.name)) unitRemove(*list, c.name);
    }
    u.elements.reset();
    // the playlist (+0xc4) deleted (vt 0 with 1): ~CPlaylist 0x10048350
    u.pl.reset();
    u.playlist = false;
    u.toPlay.clear();
}

// onInitialUpdate 0x1005d510 up to its startMusic (vt 0x6c), which the port's first redraw calls next
// (Runtime::redrawCanvas, SceneBase::startMusic). the playlist's vt 0x34 is risp-seq2's CPlaylist
void unitOnInitialUpdateRisp() {
    UnitRisp& u = unitRisp();
    u.updated = true;
    std::vector<std::function<void()>> play = std::move(u.toPlay);
    u.toPlay.clear();
    for (auto& f : play)
        if (f) f();
    // +0xc4 set: its vt 0x34, play(CXString "Playlist") 0x10048950
    if (u.pl) u.pl->play("Playlist");
}

std::string unitMusicPickRisp(const UnitRisp& u, const std::string& sceneMusic, const std::string& current) {
    std::string name = sceneMusic;
    if (!name.empty() || !u.elements) return name;
    const script::CnvElement* m = elementsGet(*u.elements, "music");
    if (!m) return name;
    // getPropertyListValue("filename") 0x10041b60: null without the property
    if (!m->has(script::upper("filename")) && !m->has("filename")) return name;
    std::vector<std::string> list = m->getList(m->has(script::upper("filename")) ? script::upper("filename") : "filename");
    if (list.empty()) return name;
    // CXRandom::random(count) 0x1004a7f0, the entry at that index (vt 0x54) copied; equalsIgnoreCase with +0xe4: the
    // same name leaves the name empty
    std::string pick = list[(size_t)random((int)list.size())];
    if (script::lower(pick) != script::lower(current)) name = pick;
    return name;
}

void unitStartMusicRisp(Engine& e, const std::string& sceneMusic) {
    // the scene (+0x98) getMusicFilename (vt 0x50, 0x1003ac90: its own, else the parent's); empty with +0xb4: the
    // random pick. a non empty name goes to +0xe4 and CWindow::StartMusic(+0xe4, true) 0x10062c90
    std::string name = unitMusicPickRisp(unitRisp(), sceneMusic, e.lastMusic);
    if (name.empty()) return;
    e.lastMusic = name;
    e.startMusic(e.lastMusic, true);
}

}
