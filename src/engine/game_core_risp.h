#pragma once
// risp-core's functions for risp's row (RiSP-piklib61: PIKLib61.dll, ReksioPiraci.exe). the _risp.cpp files are built only with risp (or into the tests while risp is not built)
#include <cstdint>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "objects/playlist_risp.h"
#include "script/cnv.h"

namespace bloomoo::engine {

class Engine;
class Input;
class SceneBase;

// startup_risp.cpp: ReksioPiraci.exe's WinMain 0x401000 up to the CApplication, FindCD 0x1000b620 and the r*.dll scan
// of CUnitContainer6 0x1005f050
std::string exeStartupRisp();
void unitDllScanRisp();
// keyboard_risp.cpp: the keyboard poll FUN_10024d60 at the end of CWindow::Tick 0x10062160 and its character
// FUN_10024e50
void keyboardTickRisp(Input& in, uint32_t now);
int keyCharRisp(int code, bool shift, bool capsToggled);
// window_risp.cpp: CWindow::Tick 0x10062160's FPS counter and processMessages 0x10063a90
void tickFpsCountRisp(uint32_t now);
void tickProcessMessagesRisp();
int32_t tickFpsFramesRisp();
void tickFpsResetRisp();
// window_risp.cpp: CWindow::QuitOnError 0x10063430 (the box to stderr; an object of CError type 1 ends the game),
// OnWindowCommand 0x10063420 (the application's vt 0x38 only), Quit 0x10062de0 (the ICF empty body)
std::string quitOnErrorTextRisp(int32_t code, const std::string& text);
bool quitOnErrorRisp(Engine& e, int32_t code, int32_t type, const std::string& text);
void windowOnWindowCommandRisp(int id, void (*appCommand)(void* application, int id), void* application);
inline void windowQuitRisp(int) {}

// input_risp.cpp: risp's CUnit6 (the one unit; its dynamic cnv is the scene's own NAME.cnv)
struct UnitRisp {
    // an entry of +0xb8 (objects, a CXVector) or +0xbc (playables, a CXArray): its name and its deleting dtor
    struct Entry {
        std::string name;
        std::function<void()> destroy;
        // what a CPlaylist gets from getObject / getPlayable for this entry (null: an entry the playlist cannot drive)
        objects::PlaylistItemRisp* item = nullptr;
    };
    std::string name;                               // +0x30 getUnitName / setUnitName
    std::unique_ptr<script::CnvFile> elements;      // +0xb4, loadDynamicCnv
    std::vector<Entry> objects;                     // +0xb8
    std::vector<Entry> playables;                   // +0xbc
    std::vector<std::function<void()>> toPlay;      // +0xc0, putOnPlayList 0x1005cbd0 (PLAY true): vt 0x2c each
    bool playlist = false;                          // +0xc4 made
    std::unique_ptr<objects::PlaylistRisp> pl;      // +0xc4, the CPlaylist (risp-seq2's, GameProfile::playlistMake)
    int retCode = 0;                                // +0xa4, setRetCode 0x1005ed10
    bool initialized = false;                       // +0xac
    bool updated = false;                           // +0x74
    std::set<const SceneBase*> scenes;              // the scenes whose +0x150 holds the unit (set once, never cleared)
};
UnitRisp& unitRisp();
// the unit as the CWindow of a new process makes it: a game that ends in this process leaves none of it behind (its
// scenes' addresses were kept: a scene of the next game at the same address was taken as one the unit was given)
void unitResetRisp();
bool unitLoadDynamicCnvRisp(UnitRisp& u, const std::string& path);
bool unitLoadDefaultPlaylistRisp(Engine& e, UnitRisp& u, const std::string& path);
void unitSceneInitRisp(Engine& e, SceneBase& s, SceneBase* prev);
void unitSceneDoneRisp(Engine& e, SceneBase& s, SceneBase* next);
void unitOnInitialUpdateRisp();
// the CUnit6 side of its CPlaylist: loadDefaultPlaylist's new CPlaylist + load (GameProfile::playlistLoadRisp) and
// onCanvasRefreshed 0x1005d590 (the playlist's vt 0x2c when there is one)
bool unitPlaylistLoadRisp(Engine& e, const std::string& path);
void unitCanvasRefreshedRisp();
objects::PlaylistUnitRisp& unitPlaylistSideRisp();
std::string unitMusicPickRisp(const UnitRisp& u, const std::string& sceneMusic, const std::string& current);
void unitStartMusicRisp(Engine& e, const std::string& sceneMusic);
bool unitIsToDestroyRisp(const UnitRisp& u, const std::string& name);
const script::CnvFile* unitGetChildrenRisp(const UnitRisp& u, const std::string& name);
UnitRisp::Entry* unitFindRisp(std::vector<UnitRisp::Entry>& list, const std::string& name);
void unitAddObjectRisp(UnitRisp& u, UnitRisp::Entry e);
void unitAddPlayableRisp(UnitRisp& u, UnitRisp::Entry e);
void unitRemoveObjectRisp(UnitRisp& u, const std::string& name);
void unitRemovePlayableRisp(UnitRisp& u, const std::string& name);
// the unit's CPlayableObserver side (+0x1c, vtable 0x10070e90), what resolveObjects 0x1005def0 adds to a SEQUENCE's
// root: onPlayableStarted (1), onPlayableTick (2) and onPlayableFinished (3) are CPlayableObserver's 0x10007720:
// false, nothing done
bool unitOnPlayableRisp(UnitRisp& u, int code);

}
