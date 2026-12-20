#pragma once
// CPlaylist and CPlaylistNotifier of risp (RiSP-piklib61/PIKLib61.dll):
// a unit's playlist, the elements of <unit name>.pls run one property at a time. only
// CUnit6::loadDefaultPlaylist 0x1005dd60 makes one (when the .pls exists; RiSP-piklib61 ships none). the classes here
// are the interfaces the unit (core's CUnit6) and the playlist talk through; the playlist itself is made by
// GameProfile::playlistMake (objects/playlist_risp.cpp, risp's row only), so code calling it links in any build
#include <memory>
#include <string>

namespace bloomoo::engine {
class Engine;
}

namespace bloomoo::script {
struct CnvFile;
}

namespace bloomoo::objects {

class PlaylistRisp;

// what CUnit6::getObject (vt 0x50) and CUnit6::getPlayable (vt 0x60) give, by the slots CPlaylist::tick 0x10048c20
// calls on it. the dll takes a getObject result as a CAnimo6 (its CGraphicsObject base at 0, its CPlayable side at
// +0x140) and a getPlayable result as a CPlayable, PLAYA's as the CPlayable side of a CAnimo6
struct PlaylistItemRisp {
    virtual ~PlaylistItemRisp() = default;
    // SHOW of a getObject result: CGraphicsObject vt 0x3c Visible(1)
    virtual void visible(bool on) = 0;
    // CPlayable vt 0x28 play(CXString) 0x10047a60 (PLAYS), vt 0x30 stop(bool), vt 0x34 pause, vt 0x38 resume,
    // vt 0x88 show, vt 0x8c hide (HIDE of a getObject result: its +0x140 side's)
    virtual void play(const std::string& param) = 0;
    virtual void stop(bool notify) = 0;
    virtual void pause() = 0;
    virtual void resume() = 0;
    virtual void show() = 0;
    virtual void hide() = 0;
    // CPlayable::addNotifier 0x10047b20 (find (vt 0x44) -1: add (vt 0x28), so once) and removeNotifier 0x10047b50
    // (vt 0x3c) of the playable's observer array (+0x84). an observer's onPlayableFinished is CPlaylist's at its
    // +0x20 (PlaylistRisp::onPlayableFinished)
    virtual void addNotifier(PlaylistRisp* o) = 0;
    virtual void removeNotifier(PlaylistRisp* o) = 0;
    // PLAYA takes the playable 0x140 bytes back as a CAnimo6 (the null test is of that cast alone). false: it is no
    // CAnimo6's, which the dll calls through all the same
    virtual bool isAnimo() const = 0;
    // CAnimo vt 0xb0 Play(CXString, int) 0x10007940 (resolveEventName, vt 0xb4 when found) and vt 0xb8 Play()
    // 0x10003690 (vt 0xb4 with 0, 0)
    virtual void animoPlay(const std::string& event, int arg) = 0;
    virtual void animoPlay() = 0;
    // the unit's addRandomPlayable 0x1005ed30 hands it to its CRandomPlayable (+0xd4); the port keeps those entries on
    // the animation (PLAYRAND's), so the item takes them. a playable with no such list ignores it
    virtual void addRandom(double frequency, int count, const std::string& s) {}
};

// the CUnit6 slots a CPlaylist calls (+0x48)
struct PlaylistUnitRisp {
    virtual ~PlaylistUnitRisp() = default;
    // vt 0x50 getObject(CXString) 0x1005d8d0: the unit's objects (+0xb8) by the upper cased name
    virtual PlaylistItemRisp* getObject(const std::string& name) = 0;
    // vt 0x60 getPlayable(CXString) 0x1005da80: the unit's playables (+0xbc) by the upper cased name
    virtual PlaylistItemRisp* getPlayable(const std::string& name) = 0;
    // vt 0x94 addRandomPlayable(CPlayable*, double, int, CXString) 0x1005ed30: the unit's CRandomPlayable (+0xd4)
    // vt 0x20 with the four
    virtual void addRandomPlayable(PlaylistItemRisp* p, double frequency, int count, const std::string& s) = 0;
    // setRetCode 0x1005ed10: +0xa4
    virtual void setRetCode(int code) = 0;
};

// CPlaylistNotifier (4 bytes, vtable 0x10070d58; CPlaylistNotifier() 0x1000c420 and the copy 0x1000c430 set only the
// vtable, operator= 0x1002dc10 returns this). slots 0, 4 and 8 are one body, 0x10007720 return false (the ICF merged
// onPlaylistStarted / Next / Finished, so the names go by the codes CPlaylist::notify gives them: 1 slot 0, 3 slot 4,
// 2 slot 8); slot 0xc onPlaylistObjectNotFound 0x1000c410: the string freed, true. CUnit6's own (vtable 0x10070e4c)
// keeps all four
struct PlaylistNotifierRisp {
    virtual ~PlaylistNotifierRisp() = default;
    virtual bool onPlaylistStarted(PlaylistRisp*) { return false; }
    virtual bool onPlaylistNext(PlaylistRisp*) { return false; }
    virtual bool onPlaylistFinished(PlaylistRisp*) { return false; }
    virtual bool onPlaylistObjectNotFound(PlaylistRisp*, const std::string&) { return true; }
};

// CPlaylist (0x90 bytes: CXObject, CPlaylistNotifier +0x18, CTimerNotificator +0x1c, CPlayableObserver +0x20). every
// method is virtual here (the dll's addNotifier, removeNotifier, getAllElements, getLastPlaylist, onTimer and
// onPlayableFinished included) so a caller links with no risp file in the build
class PlaylistRisp : public PlaylistNotifierRisp {
public:
    // ~CPlaylist 0x10048350 (deleting dtor 0x1000c5f0): the timer entry removed, the notifier array and the elements
    // deleted (not the notifiers)
    ~PlaylistRisp() override = default;
    // vt 0x20 notify(int, CXString) 0x10048b50 (protected in the dll)
    virtual void notify(int code, const std::string& s) = 0;
    // vt 0x24 tick 0x10048c20 (protected in the dll)
    virtual void tick() = 0;
    // vt 0x28 load(CXString) 0x10048450
    virtual bool load(const std::string& file) = 0;
    // vt 0x2c onCanvasRefreshed 0x100484f0 (CUnit6's onCanvasRefreshed hands it on)
    virtual void onCanvasRefreshed() = 0;
    // vt 0x30 preinitialize 0x10048540
    virtual void preinitialize() = 0;
    // vt 0x34 play(CXString) 0x10048950, vt 0x38 play() 0x100488d0
    virtual void play(const std::string& name) = 0;
    virtual void play() = 0;
    // vt 0x3c stop(bool) 0x10048a20, vt 0x40 pause 0x10048a70, vt 0x44 resume 0x10048aa0
    virtual void stop(bool notify) = 0;
    virtual void pause() = 0;
    virtual void resume() = 0;
    // vt 0x48 isLoaded 0x10048ad0, vt 0x4c isPlaying 0x10048af0 (+0x64), vt 0x50 isPaused 0x10048b00 (+0x65)
    virtual bool isLoaded() = 0;
    virtual bool isPlaying() = 0;
    virtual bool isPaused() = 0;
    // CTimerNotificator vt 0 onTimer(int) 0x10048510
    virtual void onTimer(int id) = 0;
    // CPlayableObserver vt 8 onPlayableFinished(CPlayable*) 0x10048b10 (slots 0 and 4 are 0x10007720: false)
    virtual bool onPlayableFinished(PlaylistItemRisp* p) = 0;
    // addNotifier 0x10048410 (once), removeNotifier 0x10048440
    virtual void addNotifier(PlaylistNotifierRisp* n) = 0;
    virtual void removeNotifier(PlaylistNotifierRisp* n) = 0;
    // getAllElements 0x10048400 (+0x50), getLastPlaylist 0x10049460 (+0x70)
    virtual const script::CnvFile* getAllElements() = 0;
    virtual std::string getLastPlaylist() = 0;
    // CPlaylist(CPlaylist&) 0x1000c440 and operator= 0x1000c550: the compiler's memberwise copy (the notifier array
    // and the elements shared, no timer entry of its own). unreachable in risp: no reference but the export table
    virtual std::unique_ptr<PlaylistRisp> copy() = 0;
    virtual PlaylistRisp& assign(PlaylistRisp& o) = 0;
};

// CUnit6::loadDefaultPlaylist's operator new(0x90) + CPlaylist(CWindow*, CUnit6*) 0x10048240. dir: the folder the
// .pls is read from (CMElementsLoader::load in load)
using PlaylistMakeRisp = std::unique_ptr<PlaylistRisp> (*)(engine::Engine& eng, PlaylistUnitRisp* unit,
                                                           const std::string& dir);

}
