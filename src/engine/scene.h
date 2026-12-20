#pragma once
// CMC_Scene and its CMC_Episode / CMC_Application subclasses
#include "engine/keyuse.h"
#include "engine/state/io.h"
#include "engine/xversion.h"
#include "objects/container.h"
#include "script/cnv.h"

#include <memory>

namespace bloomoo::engine {

class Engine;
class Application;
struct SceneUpdateRiwc;
using script::Value;

class SceneBase : public objects::Container {
public:
    // CMC_Scene(window, parent, element, type) 0x10080e50: the parser passes parent 0 for every
    // scene, episode and the application; +0x58 comes from setParent later
    SceneBase(Engine& eng, std::string name, int type, const script::CnvElement* e);
    ~SceneBase() override;

    KeyUse keyUse;           // what its cnv listens to (not the dll's: for the touch screen's keys)
    // the keys GameProfile::touchKeysIf adds here, read at the scene's first frame on the page
    std::string touchKeysIf;
    bool touchKeysIfRead = false;
    std::string path;        // PATH
    std::string background;  // BACKGROUND
    std::string music;       // MUSIC (+0xe0), changed by STARTMUSIC
    bool daemon = false;     // DEAMON
    std::string dlls;        // DLLS (+0x60)
    // resolveDLLs 0x100837a0 (DLLS split on ",", a CMC_DLLExModuleInterface each) at initialize,
    // doneDLLs 0x10083720 at unload: the modules live while the scene is loaded
    bool hasModule(const std::string& m) const override;
    bool modulesLoaded = false;
    std::vector<std::string> subNames;  // SCENES / EPISODES
    std::string startWith;               // STARTWITH
    SceneBase* start = nullptr;          // episode +0x138 / application +0x13c, from STARTWITH

    std::vector<SceneBase*> subs;   // +0xf8 getSubScenes
    SceneBase* current = nullptr;   // +0xfc
    SceneBase* pending = nullptr;   // +0x100
    objects::Container* scene3c = this;  // +0x3c, see Container::sceneRef
    objects::Container* sceneRef() override { return scene3c; }
    std::vector<SceneBase*> history;  // +0x104
    // riwc's CMC_Scene +0x130, getUpdateIfc 0x10010230: the CMC_SceneUpdate createUpdates 0x1009f000 makes
    // (game_riwc.h). null in rikn / rikwa, whose dlls have neither
    std::shared_ptr<SceneUpdateRiwc> updateIfc;
    bool musicToStart = false;      // +0x130 shouldMusicBeStarted
    // +0x134: CHiResTimer::GetTickCount / 1000 at the end of initialize, 0 after saveStats
    uint32_t statsStart = 0;
    // CMC_Scene::saveStats N 0x10084150 / W 0x100845e0 (vt 0xc0)
    void saveStats();
    bool initialUpdate = false;     // the first redraw still has to start the music
    bool loaded = false;
    // not the dll's, for a save state (engine/state): the temp_N counter (script::tempIds) as initialize began, so
    // a state's start makes the scene's inline behaviours under the names they had. forcedTemps: the counter the
    // next initialize starts from, -1 for none
    int tempsAtInit = 0;
    int forcedTemps = -1;
    void noteInitStart();

    SceneBase* parentScene() const { return static_cast<SceneBase*>(parent_); }
    // CMC_Scene::find 0x1000100f: exact name over the sub scenes
    SceneBase* find(const std::string& name) const;
    // CMC_Scene::getScene(CXString) N 0x10083ef0 / W 0x10084380 (vt 0xc8, the same listing masked):
    // this when getName equals the name (operator==, exact), else each sub scene's (+0xf8) vt 0xc8
    // in order, the first not null; none: null. unreachable in RiKN/RiKwA: the body's only
    // reference is its thunk 0x10005a0b, referenced by the three scene vtables (0x10191c64,
    // 0x10191e44, 0x1019246c) and the export table 0x101d1370; no code calls slot 0xc8 but this
    // function itself, and no runner case does
    SceneBase* getScene(const std::string& name);
    // find, then ignoring case (STARTWITH and the debug start scene)
    SceneBase* findLoose(const std::string& name) const;
    // deferred to the next domodal; ignores case (debug start)
    void gotoScene(const std::string& name);
    // CMC_Scene::domodal 0x1000579a
    bool domodal();
    // CMC_Scene::initialize 0x10005407 / unload 0x10007333 (vtable +0xd0 / +0xf8)
    virtual bool initialize(SceneBase* prev);
    virtual void unload(SceneBase* next);
    // CMC_Scene::restart 0x10001587 (vtable +0xf4)
    virtual void restart();
    // CMC_Scene::_goto(scene, scene) 0x10007031
    void switchTo(SceneBase* next);
    std::string musicFilename() const;
    std::string cnvPath() const;
    // CMC_Scene::startMusic 0x10082ef0 / stopMusic 0x10083050
    void startMusic(const std::string* name, bool force);
    void stopMusic();
    // the dll's delete of a scene, episode or application (~CMC_Scene 0x10084310, ~CMC_Episode
    // 0x10059210; ~CMC_Application 0x10037bb0 is the destructor itself). a second delete of the
    // same object (a scene in two lists) is a double free in the dll
    virtual void dllDelete();
    bool dllDeleted = false;
    // dir of this scene's files on the vfs
    std::string dataDir() const;
    std::string fileDir() const override { return dataDir(); }
    Application* application();

    std::vector<std::string> signalNames() const override;
    // CMC_Scene::onSignal 0x10001c71: unhandled signals run a "__NAME__" behaviour if one exists
    bool onSignal(const std::string& signal) override;
    // CMC_Scene_Runner::run 0x100010f0
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;

    // objects created from the cnv, in creation order
    std::vector<objects::Object*> created;

    // +0x131 isBinary: 1 only from the binary ctor CMC_Scene(window, type) N 0x10080a50
    bool binary = false;
    // riwc's CMC_Scene ctor 0x1009af30: the VERSION property's three numbers ("a.b.c", the 0x1c-byte object
    // 0x100e8030 at +0xec, its +0x10 / +0x14 / +0x18). rikn and rikwa read no VERSION: all 0 there
    int cnvVersion[3] = {0, 0, 0};
    // CMC_Scene::serialize N 0x10083ac0 / W 0x10083f50 (vt 0x98, the same listing): see scene.cpp
    void archive(objects::XArchive& ar) override;
    // CMC_Scene::getSubId N 0x10083a80: the index in +0xf8, -1
    int subId(const SceneBase* s) const;
    // the process's current folder as the serialize code moves it (CFile::chDir N 0x100f5960,
    // _chdir: a folder that is not there leaves it), a logical vfs folder; "" is the start-up
    // folder, CWindow::rootPath
    static std::string& serialCwd();
    static void serialChDir(const std::string& dir);
    // what the loading serializes made (new CMC_Scene / CMC_Episode, never deleted in the dll)
    std::vector<std::unique_ptr<SceneBase>> serialMade;
    // CMC_Scene::loadCnv N 0x10081720, the text branch, on a given NAME.CNV
    // ownHandlers false: no initializeBehaviours of the scene's own element after (risp's CUnit6::loadDynamicCnv
    // 0x1005dbe0 resolves the objects only)
    bool loadCnvFile(const std::string& file, bool ownHandlers = true);
    // the binary branch (+0x131): NAME.bin in the start-up folder's PATH, the objects by type
    bool loadCnvBinary();

protected:
    template <class T>
    friend struct state::StateIo;
    // riwc's own initialize and parse steps (scene_riwc.cpp)
    friend struct RiwcScene;
    friend struct RiwcRicScene;
    // and ric's (scene_ric.cpp)
    friend struct RicScene;
    // and riu's (scene_riu.cpp)
    friend struct RiuScene;
    // and risp's (scene_risp.cpp)
    friend struct RispScene;
    Engine& eng_;
    bool loadCnv();
    void applyBackground();
    void onInit();
    void runInitBehaviour();
};

class Scene : public SceneBase {
public:
    Scene(Engine& eng, const script::CnvElement* e);
    // CMC_Scene(window, type) N 0x10080a50 / W 0x10080ee0 (the same listing): the binary scene, no
    // element, name "", the vectors and the "Default" unit as the element ctor, +0x131 1. only the
    // episode's loading serialize makes one (0x3ea): unreachable in RiKN/RiKwA
    Scene(Engine& eng, int type);
};

class Episode : public SceneBase {
public:
    Episode(Engine& eng, const script::CnvElement* e);
    bool initialize(SceneBase* prev) override;
    void unload(SceneBase* next) override;
    // CMC_Episode_Runner::run 0x100057f4
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;
    std::string latestScene;  // +0x13c, the scene unloaded last
    void dllDelete() override;
    // CMC_Episode(window) N 0x10058830 / W 0x10058cb0: CMC_Scene(window, 0x3e9), +0x138 0, +0x13c
    // "". only the application's loading serialize makes one: unreachable in RiKN/RiKwA
    explicit Episode(Engine& eng);
    // CMC_Episode::serialize N 0x10058ec0 / W 0x10059340 (the same listing)
    void archive(objects::XArchive& ar) override;
};

class Application : public SceneBase {
public:
    // `name` is the element's, DEMO already renamed GAME by the parser
    Application(Engine& eng, const script::CnvElement* e, std::string name);
    // CMC_Application(CWindow*) N 0x10037a40 / W 0x10037e90 (the same listing but the CFile calls):
    // CMC_Scene(window, 1000) (the binary scene), +0x138 the window, +0x13c / +0x140 / +0x144 0
    // (no CXVersion, no CSoundCodec_ADPCM::initialize: the def ctor 0x10036bc0's), +0x148 "",
    // initTrash, then CFile("application.bin", 0) through a loading CXArchive into serialize, both
    // deleted. preinitializeApplication 0x100172c0 makes it in place of the def's parse when
    // DATA_FOLDER holds an application.bin
    explicit Application(Engine& eng);
    ~Application() override;
    bool initialize(SceneBase* prev) override;
    void unload(SceneBase* next) override;
    void restart() override;
    std::vector<std::string> signalNames() const override;
    // CMC_Application_Runner::run 0x100049d5
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;
    bool exitRequested = false;
    bool musicOn = true;      // CWindow+0x79, ENABLEMUSIC / DISABLEMUSIC
    int language = 9;         // CLanguageOSVer+0, from the system LANGID (9: none of the list)
    static int languageFor(const std::string& code, int current);
    void setFileLanguage() const;
    bool dragging = false;    // CWindow+0xb8, +0xbc, +0xc0
    int dragX = 0, dragY = 0;
    bool soundOn = true;      // CWindow+0x78, 1 from the ctor
    // the CWindow exports no engine code calls over these fields (N and W the same code):
    // unreachable in RiKN/RiKwA, no reference but the export table
    bool isWindowDragged() const { return dragging; }  // isWindowDragged N 0x1000f200: +0xb8
    // getCatchPoint N 0x1000f210 (CXPoint*): +0xbc, +0xc0 into it
    void getCatchPoint(int* pt) const {
        pt[0] = dragX;
        pt[1] = dragY;
    }
    // startDraggingWindow N 0x1000f230 (x, y): +0xb8 1, +0xbc x, +0xc0 y (the runner's
    // STARTDRAGGINGWINDOW, startDraggingWindow 0x10003715, writes the same fields itself)
    void startDraggingWindow(int x, int y) {
        dragging = true;
        dragX = x;
        dragY = y;
    }
    void stopDraggingWindow() { dragging = false; }    // stopDraggingWindow N 0x1000f260: +0xb8 0
    bool isSoundOn() const { return soundOn; }         // IsSoundOn N 0x1000f3e0: +0x78
    void setSoundOn(bool on) { soundOn = on; }         // SoundOn N 0x10101c80
    // check4Upgrade(bool) N 0x10037350 / W 0x100377a0: XOR AL, AL; RET 4: false, the argument not read, nothing
    // looked at (no file, registry or network). unreachable in RiKN/RiKwA: no reference but its stub and the export
    // table; riwc, ric, riu and risp have no such export
    bool check4Upgrade(bool) const { return false; }
    std::string nextGame;     // +0x148, RELOAD
    // +0x144, the CXVersion the def ctor 0x10036bc0 makes from BLOOMOO_VERSION (null in the binary
    // ctor and when its new failed)
    std::unique_ptr<XVersion> platformVersion;
    // CMC_Application::getPlatformVersion N 0x10010d40 / W 0x10010ee0: +0x144. unreachable in
    // RiKN/RiKwA: the body's only reference is its stub, whose only one is the export table
    XVersion* getPlatformVersion() const { return platformVersion.get(); }
    std::string player;       // CCommandLine6+0x60
    // what CMC_StructureParser::load 0x10091dd0 made besides this application, in its +0x18
    // order: they live as long as the application here
    std::vector<std::unique_ptr<SceneBase>> parsed;
    // CMC_Application::serialize N 0x100374a0 / W 0x100378f0 (the same listing)
    void archive(objects::XArchive& ar) override;
    // CMC_Application::storeBinary N 0x100376b0 / W 0x10037b00 (vt 0x134, the same listing)
    void storeBinary();
};

// CMC_StructureParser: builds the application tree from application.def
std::unique_ptr<Application> loadApplication(Engine& eng, const script::CnvFile& def);
// preinitializeApplication N 0x100172c0, its binary branch: with the command line's +0x1f clear
// (the port has no such token) and CFile::fileExists("application.bin") in DATA_FOLDER, new
// CMC_Application(window) and no application.def. null without the file
std::unique_ptr<Application> loadApplicationBinary(Engine& eng, const std::string& binPath);

}
