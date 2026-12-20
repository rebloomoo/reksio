#pragma once
// what differs between the games' dlls. the shared code calls through the running game's row; a
// row is filled in game_<key>.cpp from functions in foo_<key>.cpp, and game.cpp lists the rows.
// a new game adds its files and one line there, nothing in the shared code
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "engine/crt.h"
#include "formats/image.h"

namespace bloomoo::formats {
struct Bitmap;
class Reader;
}
namespace bloomoo::objects {
struct CxBuf;
struct NetOwn;
class Object;
class Container;
class Image;
class Button;
class Database;
class Variable;
struct BehaviourPairs;
class TextLine;
class SimpleFont;
class Text;
class Animo;
class EditBox;
struct SeqOpsRiu;
struct SoundObjOpsRiu;
class PlaylistRisp;
struct PlaylistUnitRisp;
class SeqNode;
class SeqGroup;
}
namespace bloomoo::gfx {
struct Surface;
struct Rect;
class Drawable;
class Canvas;
struct Rotated;
}
namespace bloomoo::script {
struct Value;
class Args;
struct XStr;
struct Ctx;
struct CnvElement;
struct RispInterp;
}

namespace bloomoo::engine {

struct TimerEntry;
struct CommandLine6;
struct VfsFile;
class SceneBase;
class Episode;
class Application;
class SoundPlayer;
class Engine;
class CollisionInspector;
class Input;
struct DllColor;
struct XArraySlots;
struct ResourceEntry;
struct ResourcesManager;
struct XRect;
struct AdpcmHost;
struct SoundOpsRiu;

struct LanguageCode {
    const char* code;
    int id;
};

// the slots of the statics past random_vector's buffer (rvecstatics.h); a CXString as the slot of its vtable, then
// length, capacity, buffer
struct RvecSlots {
    int timerBusy = 0;     // CSndStream TimeFunc's busy byte
    int directSound = 0;   // CSound4::m_pDirectSound
    int soundCreated = 0;  // CSound4::m_bSoundBufferCreated
    int codecs = 0;        // CSoundCodec::codecs
    int adpcm = 0;         // CSoundCodec_ADPCM::hModule, then sf_open, sf_readf_short, sf_close
    int paused = 0;        // CWindow::paused
    // the CXString each reader copies: CFile::getLocalPath, CWindow::StartMusic, CPath::resolveFileNameEx (its "$" /
    // "&" branch), CWindow::getCDPath (CPath::resolveFileName's "$"), CSoundCodec_ADPCM::initialize, GETROOTPATH
    int localPath = 0, musicPath = 0, resolveExPath = 0, cdPath = 0, adpcmPath = 0, rootPathScript = 0;
    // SetCurrentDirectoryA on adpcmPath's buffer (N / W)
    bool adpcmChdir = false;
    // devil's image stack: StackSize, then LastUsed, CurName, ImageStack, FreeNames, OnExit, ClearColour, ialloc,
    // ifree, iCurImage (N 1223, W 1228)
    int devil = 0;
    // riu-core-lw (riu, PIKLIB71): its CXString is 0xc bytes (vtable, length, buffer: no capacity)
    bool cxNoCapacity = false;
    // riu's CMC_Scene::initialize 0x10064710 changes folder with no copy of a root (localPath / cdPath not read there)
    bool noSceneRootCopy = false;
    // riu: CMC_Scene::resolveDLLs 0x100675a0's copy of CWindow::exePath (getEXEPath)
    int dllsPath = 0;
    // riu: the window pointer 0x102b55d0 every window message reads (the window procedure 0x100a23d0)
    int windowPtr = 0;
    // riu: CWindow::pLog 0x102b55d4 (toLog with no test, destroyLog) and pRealtimeLog 0x102b55d8 (send)
    int logPtr = 0, realtimeLog = 0;
    // riu: CWindow::s_bLock 0x102b55dc (the low byte: the window procedure's mouse button gate, CSound4::load
    // 0x10091370 writes it) and the frame byte 0x102b55dd (the second byte: CWindow::Tick sets it, WM_LBUTTONDOWN
    // tests and clears it)
    int mouseLock = 0;
};

// an intended exception: the cutscenes of the way out.
// the scene that plays every cutscene sets the mouse in its __INIT__ (rikn cutscenki.cnv:730, rikwa
// CutScenki.cnv:669, MOUSE^SETPOSITION(50,550)); for these the call keeps the pointer as the launcher's start-up
// one does. the name is the one BEHINITSCENE reads right after: the save object's DBVARS row (GET upper cases it)
struct OutroCutscenes {
    const char* scene;          // the scene's name ("CUTSCENKI")
    const char* saveObject;     // the clsSave instance ("GSAVE")
    const char* nameKey;        // its DBVARS row naming the cutscene (rikn CS_SCENE_NAME, rikwa CS_NAME)
    const char* statusKey;      // rikn: DBGVARS GAME_STATUS read first (GGET), null for none
    const char* statusValue;    // with that value the scene plays another one (INTRO_TYTUL: 00_INTRO_TYTUL)
    const char* const* names;   // the outro cutscenes, upper case
    int count;
};

// a key the touch screen shows in a scene only while a variable holds a value: the scene's handler of that key
// does something only then (rikn dorozka.cnv:451, KEYBOARD:ONKEYUP^SPACE={@IF("SGAMEDIFFICULTY","_",""CHEAT"",...)}).
// the variable is read as the handler's @IF reads it, the scene's getVariable, its text compared as it is
struct TouchKeyIf {
    const char* scene;     // upper case, the scene's name in any case
    const char* keys;      // as touchKeysShown's: names separated by commas ("SPACE")
    const char* variable;  // "SGAMEDIFFICULTY"
    const char* value;     // "CHEAT"
};

// the class of a CMC_Array's or CMC_Groupped's list (+0x48) and which body its functions have (objects/
// collections_block.cpp). CXArray (rikn / rikwa 0x1002c720.., riwc 0x100eaf30..): slots cleared by the ctor,
// doubleSize clears the new block and copies every old slot, removeAll sets the count only, setAt grows for the
// index and stores below the capacity, insertAt grows for the index and shifts the whole block (rikn from
// capacity - 1, riwc from capacity: one slot past it). CXVector (every GROUP; ric, riu and risp's ARRAY): slots
// as new[] left them, doubleSize copies the counted slots only, setAt stores below the count, insertAt grows for
// the count and shifts from the count. removeAll sets the count only (rikn, rikwa, riwc, ric) or clears the
// counted slots first (riu 0x100a6440, risp 0x10064340); risp's insertAt / removeAt take -1 as count - 1
enum class ListKind : uint8_t { CXArrayN, CXArrayWC, CXVectorKeep, CXVectorClear, CXVectorRisp };

struct GameProfile {
    const char* key;  // "rikn"

    // the c runtime the game's dll links (rand, srand): crt.h
    const Crt* crt;

    // the touch screen only: a finger on nothing clickable in this scene holds this key (its dinput code), 0 for
    // a plain click. no such thing in the dlls; null where no scene needs it
    int (*touchHoldKey)(const std::string& scene) = nullptr;
    // and here a finger has to make the right button as well (gestures.h's rightClicks)
    bool (*touchRightClicks)(const std::string& scene) = nullptr;
    // the touch screen's action button (space's place) and the gestures' space press this key instead (its dinput
    // code), 0 for space. no such thing in the dlls; null where every scene keeps space
    int (*touchActionKey)(const std::string& scene) = nullptr;
    // the button animo of this scene whose hover a tap gives on one tap and whose click on the next
    // (platform/touchtoggle.h). no such thing in the dlls; null where no scene needs it
    const char* (*touchToggleAnimo)(const std::string& scene) = nullptr;
    // a scene whose script draws its own cursor from how far each move took the mouse from a point it warps the
    // pointer back to every time (MOUSE^SETPOSITION in its ONMOVE): true there, with where that cursor is drawn now.
    // a finger is told as the warp's point plus the way from that cursor to the finger, so the cursor goes under it;
    // a page's mouse is locked there (pointer lock), its moves come as a mouse's under the warp do. no such thing in
    // the dlls; null where no scene does it
    bool (*recentredCursor)(const objects::Container& scene, int& x, int& y) = nullptr;
    // what that scene divides a move by before its cursor goes that far (ric's magic: ARRSPEEDFACTOR(0), doubled by
    // a slowing spell); a finger's way is told that many times longer, so the cursor still lands under it. null: 1
    double (*recentredDivisor)(const objects::Container& scene) = nullptr;
    // the keys a scene names that the touch screen shows no button for (digits and letters, upper case; the scene's
    // name in any case), on top of kTouchKeysHiddenEverywhere: dead or debug keys. the keyboard keeps them. null: none
    const char* (*touchKeysHidden)(const std::string& scene) = nullptr;
    // the keys of a scene that reads them from an array (ISKEYDOWN(ARR^GET(n)), which keyuse.cpp cannot follow): the
    // human player's, as names separated by commas ("UP,RIGHT,LEFT"); null: none
    const char* (*touchKeysShown)(const std::string& scene) = nullptr;
    // keys shown only while a variable holds a value (TouchKeyIf), read once as the scene starts on the page (no
    // script of the scene changes them); the list ends with a null scene. null: none
    const TouchKeyIf* touchKeysIf = nullptr;
    // the digit keys a scene's handler does nothing with now, read each frame (a labyrinth's player keys past the
    // players this level has); null, or null back: none
    const char* (*touchDigitsIdle)(const objects::Container& scene) = nullptr;
    // the cutscenes whose start keeps the pointer (OutroCutscenes); null: none
    const OutroCutscenes* outroCutscenes = nullptr;

    // gfx: __copy_alpha16 and the blit that uses it
    uint16_t (*blendAlpha16)(uint16_t dst, uint16_t src, uint8_t alpha);
    void (*blit)(gfx::Surface& dst, const formats::Bitmap& src, int dx, int dy, uint8_t opacity, const gfx::Rect* clip);
    // CImage::Load(CXString, bool): a name this takes is read as an IMG file, any other goes to
    // the JPEG loader CImage::load
    bool (*imageNameIsImg)(const std::string& name);
    // the sine and cosine of the ROTATE filter, what each game's crt gives

    // CAnimo::SetEventFrame: what a frame's dx, dy do to the position and the rotateRZ base
    void (*frameOffset)(int& px, int& py, int& baseX, int& baseY, int dx, int dy);
    // ROTATERZ; null where the runner has no such method
    void (*animoRotateRZ)(int& px, int& py, int baseX, int baseY);

    // RiKN's frame extra block and what CGraphicsObject::redraw does with it; null where the dll
    // keeps no such state
    void (*frameExtra)(const std::vector<uint8_t>& extra, float& angle, float& sx, float& sy);
    formats::Bitmap (*rotozoom)(const formats::Bitmap& src, float degrees);
    bool (*turnFrame)(const formats::Bitmap& src, float angle, float sx, float sy, formats::Bitmap& out, int& moveX,
                      int& moveY);

    // CMC_Canvas_Runner::save, CMC_CanvasObserver_Runner::save: the sx, sy arguments
    void (*canvasSaveScale)(formats::Bitmap& target, float sx, float sy, bool isCopy, float& storeX, float& storeY);
    void (*observerSaveScale)(formats::Bitmap& copy, float sx, float sy);
    // the same with the arguments as doubles, a game whose runner keeps them so (riwc); null: the
    // float ones above. canvasSaveScaleDbl gives true when the dll then deletes the canvas's own
    // CCanvas (riwc 0x1005c500 without a crop)
    bool (*canvasSaveScaleDbl)(formats::Bitmap& target, double sx, double sy, bool isCopy) = nullptr;
    void (*observerSaveScaleDbl)(formats::Bitmap& copy, double sx, double sy) = nullptr;

    // CXTimer pause, resume
    void (*timerPause)(TimerEntry& e, uint32_t now);
    void (*timerResume)(TimerEntry& e, uint32_t now);
    // CXTimer::domodal: an entry is due elapse after its start, and its start becomes now after each firing (riwc),
    // not start + (count + 1) * elapse; reset leaves the count. false for rikn / rikwa
    bool timerRebase = false;
    // CMC_Timer::set also clears the tick counter
    bool timerSetClearsTicks;

    // CCollisionInspector::tick: how far the queue is walked, how often a contact is told
    void (*collisionTick)(CollisionInspector& ci);

    // CSound4::pause: what it does without a buffer
    void (*soundPause)(SoundPlayer& p);

    // CKeyboard::tick / flushSignals of a game whose keyboard is its own (riwc 0x10035fb0 / 0x100362c0): Input's
    // records and lists go through them. null: Input's own (rikn / rikwa)
    void (*keyboardTick)(Input& in, uint32_t now) = nullptr;
    void (*keyboardFlush)(Input& in) = nullptr;

    // CMC_Database_Runner::add: the structure's name from the argument
    std::string (*databaseAddName)(const script::Value& arg);
    // CXString::operator+=(CXString&): where the other's text goes when it fits (structure.h)
    int (*cxAppendAt)(const objects::CxBuf& acc);

    // CWindow::Tick (W) or the poller thread (N 0x101009c0): the pollers' tick (+0xb4) runs only while the app is active
    bool pollersOnlyWhenActive;
    // CWindow::Tick: the whole tick (redraw, input ticks, timers, animations, sounds, collision, the
    // flushes) runs only while the window's active byte is 1 (riwc 0x100e9ae0, +0xac); false where it
    // always runs
    bool tickOnlyWhenActive = false;

    // CFile::Open: a leading ~ is taken off the name
    bool fileTilde;
    // CMC_Variable_Runner::copyFile: the destination's folders made first (MakeSureDirectoryPathExists)
    bool copyFileMakesDirs;
    // Rex5.exe's PRODUCT and ROOTPATH, the CApplication ctor's product folder (W 0x100176e0)
    bool exeProduct;
    // CFile::getPath: a ':' anywhere makes the name full (W 0x100f64a0 FindSubString), else only at [1]
    bool getPathColonAnywhere;
    // CFile::Open W 0x100f68f0 and CFile::fileExists W 0x100f7040: the isNet branches, a getNetPath name
    // (gameProductPath, the rootPath row) tried while that path is set (paths_net.cpp)
    bool fileNetPath;

    // CLanguageOSVer: the codes and the folder names by id (0 is none)
    const LanguageCode* languages;
    int languageCount;
    const char* const* languageFolders;
    int languageFolderCount;
    // the ctor upper cases the system's code, so lower case entries only match setLanguage

    // the plugins' object types the game's scenes name; null where it has none
    void (*registerPlugins)(Engine& eng);

    // SYSTEM^GETFOLDERLOCATION
    std::string (*folderLocation)(int csidl);
    // SYSTEM^GETPRODUCTPATH, GETROOTPATH; null where the runner has no such method
    std::string (*productPath)();
    std::string (*rootPath)();

    // CXString::vftable, the dword a CXString argument starts with: CMC_Expression::resolveOp
    // answers it for an operator it does not know (N 0x101917d0, W 0x101917d8)
    uint32_t cxStringVtable;
    // CXString's vtable read as a c string (its first bytes up to the nul): what the %s of
    // CXVersion::toString prints (N vtable 0x101917d0, W 0x101917d8)
    const char* cxStringVtableText;

    // a game whose dll has its own handler for a runner method the shared code ports from another
    // game's: the variable, array, animo and text runners ask it first, and it gives true when it took
    // the call (the result in out). null where every handler is the shared one
    bool (*runnerOverride)(objects::Object& o, script::Ctx& ctx, const std::string& m, script::Args& a,
                           script::Value& out) = nullptr;
    // the method names the game's runner tables (prepareMthHashSet) do not have for an object of this
    // type: resolveMethod gives -1, the run's switch none of its cases and the result is null; a group
    // sends the name on to every member. null where the game has every name the shared code knows
    bool (*runnerLacks)(int type, const std::string& m) = nullptr;

    // a game whose CMC_Application / CMC_Episode::initialize differ from the shared ones: the whole
    // initialize. null where the shared one is the game's
    bool (*applicationInit)(Application& app) = nullptr;
    bool (*episodeInit)(Episode& ep) = nullptr;
    // the episode's cnv loaded by its ctor, at the parse, not by initialize: called once the parse has
    // the episode's scenes and STARTWITH. null where initialize loads it
    void (*episodeParsed)(Episode& ep) = nullptr;
    // CMC_Scene::initialize, what a game does right after loadCnv on top of the shared steps. null for none
    void (*sceneAfterCnv)(SceneBase& s) = nullptr;
    // the game's dll has no CMC_Scene::saveStats: no Time / Played in the ini, no start time kept
    bool noSceneStats = false;
    // CMC_CNVLoader_Runner::load: no setScene with the calling container first, the loader works in its
    // own (+0x3c, the container it was made in)
    bool cnvLoaderOwnScene = false;
    // CMC_Double::convert to an INTEGER: a game whose dll has its own (no CMC_Double::round). null where
    // the shared rounding half away from zero is the game's
    int (*doubleToInt)(double d) = nullptr;
    // CMC_Double's setValue, convert to a BOOL and swap test C3 alone after FCOMP (riwc 0x10067800 / 0x100674c0 /
    // 0x10067680, ric 0x100625d0 / 0x100622e0 / 0x10062490, riu 0x10048c90 / 0x10048970 / 0x10048b20, risp 0x1002fbd0 /
    // 0x1002f820 / 0x1002fa70): equal and unordered alike, so a NaN counts as equal. rikn 0x10052f10 / 0x10052db0 /
    // 0x10053560 and rikwa 0x10053390 / 0x10053230 / 0x100539e0 test C3 and C2 (JP / JNP): a NaN counts as unequal
    bool doubleC3Only = false;
    // CMC_Variable::resolve of a literal not in quotes: does it make a number (an INTEGER, or with a '.' a
    // DOUBLE). null where the shared isNumber test of the whole text is the game's
    bool (*literalIsNumber)(const std::string& text) = nullptr;
    // CMC_Database::select, which next, prev, load and the runner's SELECT call: a game whose dll has its own.
    // null where the shared one (an index outside the rows ignored) is the game's
    void (*databaseSelect)(objects::Database& db, int i) = nullptr;
    // CMC_Object's behaviour table (+0x2c) as one CXPair(behaviour, params) per signal, not a CXVector of
    // CXTriples: addBehaviour replaces, onSignal runs the one pair (object_riwc.cpp). the shared code also
    // takes it for the rest of that model: removeBehaviour drops the signal's pair whatever container
    // attached it, initializeBehaviours makes a new, cleared flag array and no CLASS prefix, clone calls no
    // verifyBehaviour, no +0x26 (OVERIDESIGNALS). null where the table holds vectors
    const objects::BehaviourPairs* behaviourPairs = nullptr;
    // CMC_Scene::unload has no onSubSceneDone on the parents: what the scene attached to their objects stays
    bool noSubSceneDone = false;
    // CMC_Scene::getBehavioursList ends with ONUPGRADED, and CMC_Application has no list of its own (no
    // ONUPGRADE): the scene's
    bool sceneOnUpgraded = false;
    // the CMC_Scene(window, parent, element, type) ctor's own properties after the shared ones (riwc: VERSION).
    // null for none
    void (*sceneCtor)(SceneBase& s, const script::CnvElement& e) = nullptr;
    // CMC_Scene::_goto(next, prev), after next's initialize and before the history add. null for none
    void (*afterGoto)(SceneBase& s) = nullptr;
    // CMC_Application(window, parser, element, cmdline): only EPISODES, no SCENES list, no BLOOMOO_VERSION
    // (no CXVersion, no registry)
    bool applicationEpisodesOnly = false;
    // CApplication::domodal on CMC_Application::domodal: the whole pass, in place of the shared one and its
    // RELOAD block. null for the shared one
    void (*applicationDomodal)(Application& app) = nullptr;
    // CMC_Behaviour_Entry::run: a *name target of any type takes getRunner(getType) from the factory, with no
    // fallback to the object's own runner for a type above 0x2710
    bool derefFactoryOnly = false;
    // no GRBUFFER and no INTERNET in the dll: CMC_ObjectsContainer::resolve / resolveObjects make neither,
    // CMC_RunnerFactory has neither runner (getRunner null: a method call on such an object runs through
    // null, objects/object.cpp runMethod), CMC_Scene::domodal walks no INTERNET list
    bool noGrBufferInternet = false;
    // CMC_ObjectsContainer::resolveObjects: MOUSE, KEYBOARD and CANVASOBSERVER always made new, never the one
    // already in the container reused
    bool inputObjectsAlwaysNew = false;
    // CMC_ObjectsContainer::getGraphicsObjectName: no CANVAS case and no parent lookup
    bool graphicsNameNoCanvasNoParent = false;
    // CMC_CanvasObserver::getGraphicsAt: the name looked up in the observer's own container (its +0x3c), not the
    // calling script's
    bool graphicsAtOwnContainer = false;
    // CSoundCodec::init_codecs from the CApplication ctor and done_codecs from its dtor, where the port keeps the
    // table's life (riwc: done_codecs has no null test, engine/soundcodec_riwc.cpp). null for none
    void (*codecsInit)() = nullptr;
    void (*codecsDone)() = nullptr;
    // the game's whole-process statics as a new process has them again, once its runtime has gone (a game that starts
    // again in this process: the launcher's, a load, a tas relaunch). risp: its one unit (unitResetRisp)
    void (*runtimeEnded)() = nullptr;
    // CSoundCodec_ADPCM::initialize from the CMC_Application ctor and the loader done frees through, where a game's
    // differs (riwc: exePath, sndDLL.dll's own loader, engine/snddll_riwc.cpp). null: N / W's, on the stand-in
    void (*adpcmInitialize)() = nullptr;
    AdpcmHost& (*adpcmHost)() = nullptr;
    // the exe's WinMain up to the CWindow and the CApplication, where a game's exe differs from nemo.exe /
    // Rex5.exe's (riwc: Wehikul.exe, engine/startup_riwc.cpp): what boot reads. null for theirs (startup.cpp)
    std::string (*exeStartup)() = nullptr;
    // CApplication::preinitializeApplication: findCD whatever the command line's isHdd or the parameter
    bool findCdAlways = false;
    // CMC_Scene::initialize's resolveDLLs (vt 0xa0) on a DLLS value, before the cnv: the game's module loads
    // (riwc: objects/world_riwc_ric.cpp). null where the modules are only the engine's module types
    void (*loadModules)(SceneBase& s) = nullptr;
    // CCommandLine6(char*): riwc's 17 flags +0x10 .. +0x20, its defaults, the strtok split and parse (cmdline_riwc.cpp).
    // null for rikn / rikwa's
    void (*commandLine)(CommandLine6& cl, const std::string& text) = nullptr;
    // CXString::toString(double), where a game's differs from rikn / rikwa's (riwc and ric: script::doubleToStringRiwcRic). null for theirs
    std::string (*doubleToString)(double v) = nullptr;
    // CXArray::insertAt (vt 0x3c), where a game's differs from rikn / rikwa's (riwc: xvalues_riwc.cpp). null for theirs
    void (*xarrayInsertAt)(XArraySlots& a, int32_t i, void* p) = nullptr;

    // gfx: what a game's CGraphicsObject, CColor, CText6 and CWindow family do differently from the
    // shared (rikn / rikwa) code. false / null keeps the shared behaviour

    // CGraphicsObject::__get_pixel_size: 2 for every depth (riwc 0x1002a7e0 is `mov eax, 2`)
    // CAnimationManager::add / domodal: the tick the entries keep, from the port's ms clock; null
    // the clock as it is (N CHiResTimer). riwc reads Win32 GetTickCount (game_riwc.cpp)
    uint32_t (*animTick)(uint32_t ms) = nullptr;
    bool pixelSizeAlways2 = false;
    // CColor::Convert / GetInBPP: the game's own pair (dllmisc_<game>.cpp); null the shared one
    uint32_t (*colorConvert)(const DllColor& c, int32_t to) = nullptr;
    uint32_t (*colorGetInBPP)(const DllColor& c, int32_t bpp) = nullptr;
    // CAnimo::SetEventFrame: the frame's opacity byte (+0xf8) taken only while it is still 0xff
    bool frameOpacityOnlyWhenUnset = false;
    // CAnimo6::isAt: the point handed to the frame as it is, not made relative to the animo first
    bool animoIsAtAbsolute = false;
    // CMC_Animo::onRelease: always answers false (the CMouseListener stub's result), so the
    // listeners under it hear the release too
    bool animoReleaseFalse = false;
    // CImageFile::Load: "tga" makes a CTarga, "bmp" a CXBitmap (riwc 0x10034ee0)
    bool imageFileTgaBmp = false;
    // riwc's CTarga::Load(CFile*) (formats/targa.cpp): the file's picture, px empty for none
    void (*targaLoad)(const std::string& file, formats::Bitmap& out) = nullptr;
    // CMultilineText6::setText: no "&NBSP;" replace
    bool textNoNbsp = false;
    // CText6 without the hypertext members: setText builds no word table, Redraw keeps no word
    // ranges, no word colours, does not restore the font colour, and a colour code is set even
    // when it is 0 (riwc 0x100e0ef0, 0x100e1020)
    bool textNoHypertext = false;
    // CSimpleFont6 ctors leave the CGraphicsObject +0x50 byte at 1: the letter's clip goes
    // through redraw's visible part (written back), and setColor keeps no colour (+0x194)
    bool fontClipThroughRedraw = false;
    // the game's own CText6::Redraw and CSimpleFont6 letter redraw (misc_<game>.cpp); null the shared
    void (*textRedraw)(objects::TextLine& t, gfx::Surface* dst) = nullptr;
    void (*fontRedraw)(objects::SimpleFont& f, gfx::Surface& dst) = nullptr;
    // CButton::Set takes no alpha flag: the hotspot's alpha flag (+0x40) does not exist
    bool buttonSetNoAlpha = false;
    // CMC_Mouse: always named "MOUSE", no active rect (no gate, no latest button kept), and
    // ONMOVE needs the signal switch (+0x4d) too
    bool mouseNoActiveRect = false;
    // CWindow::registerMouseListener: no duplicate check, removeMouseListener takes the first match
    bool mouseListenerDuplicates = false;
    // CWindow::CreateSurface(void): no CSecondaryDisplay (the class is absent)
    bool noSecondaryDisplay = false;
    // the exe's RT_GROUP_CURSOR ids behind the window's three handles, as LoadCursorA loads them: main, active,
    // wait (engine::CursorShape 1, 2, 3). nemo.exe (FUN_00407380): 104 the CWindow ctor's +0x58, 103 +0x5c, 105
    // +0x60; the other exes give theirs in their rows
    int cursorIds[3] = {104, 103, 105};
    // the window's cursors (::SetCursor of the handles above) drawn into the picture at the mouse instead of
    // handed to the system as its pointer: for a game that draws no cursor of its own, which a phone would
    // otherwise not show at all
    bool drawnCursor = false;
    // CRefreshScreen::Redraw: no observer slot 1 (ONINITIALUPDATED) after the initial redraw
    bool noInitialUpdated = false;
    // CPattern::add: no null check of the graphics object (crashes on null)
    bool patternAddNoNullCheck = false;
    // CGraphicsObject::isNear: x87 jz after test ah, 0x41, so a NaN ratio (0 / 0) is near
    bool isNearNanTrue = false;
    // CGraphicsObject::testHit(CXPoint): the alpha test whenever there is a plane, no skip flag
    bool testHitAlwaysAlpha = false;
    // CMC_Button(container, element): no CButton::SYN after createButton (no +0xa6 in its CButton)
    bool buttonNoCtorSyn = false;
    // CEditBox6 / CUnit6 of riwc: the label a one line CText6 justified (LEFT, CENTER); onKeyDown
    // gated by enabled and active only, Enter only notifies; onChar takes the letter as typed and
    // drops it past the rect width; next / prevEditBox step without the enabled test
    bool editBoxOneLine = false;
    // CMC_Joystick of riwc: named JOYSTICK, no PORT (the first controller that opens), no poller:
    // the static singleton (the last one made) is what CWindow::Tick ticks
    bool joystickSingleton = false;
    // CXArchive >> double / << double, what CMC_Double::restore / store go through: the i32 to the double
    // and back. null where it is rikn / rikwa's fixed point of 10000 (collections.cpp)
    double (*archiveDoubleIn)(int32_t v) = nullptr;
    int32_t (*archiveDoubleOut)(double d) = nullptr;
    // CAnimo::Load3's frame record +4 block when its pointer is set: what the file gives for it. null where
    // it is rikn's u32 and 12 bytes (ann.cpp)
    std::vector<uint8_t> (*annLoadExtra)(formats::Reader& r) = nullptr;
    // CAnimo::Save3's +4 block after the frame's name: null where nothing is written for it
    void (*annSaveExtra)(std::string& s, const std::vector<uint8_t>& extra) = nullptr;
    // CDXMouse::tick: every move record queues its own move entry and moves the button entries' point,
    // where rikn / rikwa's updateSignal moves the one move entry already queued (input.cpp)
    bool mouseMoveEachRecord = false;
    // riwc's ~CMC_EditBox 0x1006bb80: removeNotifier only, the CEditBox6 stays in the default unit's list and
    // is not deleted (rikn / rikwa remove it from the unit and delete it)
    bool editBoxDtorKeepsBox = false;
    // CMC_Image_Runner::getSlideComps: the turn of the two vectors and the truncation; null for rikn / rikwa's
    // msvcr80 _CIcos / _CIsin, divide by 1.2 and (int)
    void (*imageSlideComps)(double& a0, double& a1, int ox, int oy, bool (*at)(void* c, int x, int y),
                            void* c) = nullptr;
    // CMC_Joystick_Runner::getPosition: the axis value to the integer it returns; null for v / 65535.0 * 800.0
    int (*joystickPosition)(int v) = nullptr;
    // CMC_MultiArray of riwc: getIndex 0x100861d0 and getCoords 0x10086190 stride by the second size, not the first
    bool multiArrayStrideSecond = false;
    // CMC_Scroll::invalidate of riwc 0x100a3090: no clipping cleared first, and each object added again to the list
    bool scrollInvalidateAppends = false;
    // CMC_StructureParser::load of riwc 0x100adf80: no DEMO renamed GAME; and after every element of its last pass
    // the application's getUpdateIfc (vt 0x11c), createUpdates (vt 0x118) when it is set. null for rikn / rikwa
    bool parserNoDemoRename = false;
    void (*parserAfterElement)(SceneBase* app) = nullptr;

    // riwcsweep4: false keeps rikn / rikwa's behaviour
    // CMultimediaSequenceCreator ctor: the flag byte +0x14 is never stored (riwc 0x100c8340)
    bool seqCreatorFlagUnset = false;
    // CBackgroundManager::Redraw: mode 3 takes mode 0's single blit, no wrap (riwc 0x100d1600)
    bool bkgMode3Single = false;
    // CSimpleFont6::findLetter: no '@' -> '<' and '$' -> '>' remap (riwc 0x100d65f0)
    bool fontFindNoRemap = false;
    // CSimpleFont6::getKerning(int, CFrame*, int, CFrame*): a cell is 3 for a's opaque pixel, else 0; b's
    // frame is never read (riwc 0x100d68e0)
    bool fontKerningOneFrame = false;
    // CWindow::OnMouseMove / OnLButtonDown: the listeners hear it whatever the hotspots gave, and the
    // hotspot result is returned (riwc 0x100e9c70, 0x100e9ce0)
    bool mouseListenersUngated = false;

    // ric-core: false / null / 0 keeps rikn / rikwa / riwc as they are
    // the ini the exe names itself (Czarodzieje.exe WinMain 0x406bf0: "Czarodzieje.ini" for findCD and the
    // CApplication); null: Bloomoo.ini's [MAIN] INI, "Bloomoo.ini" without one
    const char* exeIni = nullptr;
    // ric's CWindow::domodal 0x100e0de0 and no CWindow::Tick (0x100e0da0 has no caller): while active (+0x98) the
    // redraw (vt 0x28), CXTimer::domodal, the animations, the sounds and CCollisionInspector::tick, then the
    // application's domodal (vt 0x2c); no pollers, no flushSignals. Czarodzieje.exe's loop 0x406bf0 takes one
    // window message per pass (GetMessageA), then polls the mouse itself (0x4072c0, mouseDirect) and the keyboard
    // ticks from the window procedure 0x406a00 on WM_KEYDOWN / WM_KEYUP only
    bool windowDomodal = false;
    // Czarodzieje.exe 0x4072c0: the exe reads the DirectInput mouse after each message and calls CWindow::OnMouseMove
    // (when lX + lY != 0) and the button handlers itself, at once; no CDXMouse, no queue
    bool mouseDirect = false;
    // what WM_KEYDOWN / WM_KEYUP do in the exe's window procedure where it ticks the keyboard (ric: CKeyboard::tick
    // 0x10030f70, keyboard_ric.cpp); null where the keyboard is ticked by CWindow::Tick
    void (*keyMessage)(Input& in, uint32_t now) = nullptr;
    // CWindow::OnActivateApp of ric 0x100e1600: no test of the state it already has, the mouse restored or reset
    // every time
    bool activateAppAlways = false;
    // CHotSpot::OnLButtonDown of ric 0x1002e670: a hit hotspot with the active cursor (+0x31) ends it first
    bool hotspotDownEndsCursor = false;
    // CMC_Keyboard::getKeySignal of ric 0x1007a890: no names for the digits (row and keypad), "" as for an unknown key
    bool keySignalNoDigits = false;
    // CMC_ObjectsContainer::resolve of ric 0x100870b0: no MOVIE branch (resolveEx, nothing made)
    bool noMovieType = false;
    // CMC_Object::onSignal(CXString) of ric 0x100846f0: the pair's behaviour (+0x20) called without a null test
    bool signalNullBehaviourCalls = false;
    // CUnit6::startMusic(char*) of ric 0x100decb0: no force flag, and the last started name is never started again
    // (riwc's 0x100e73b0 starts it once more when the music stopped)
    bool unitMusicNoForce = false;
    // CMC_Joystick of ric: tick 0x100794e0 sends its signals at once (no queue, no flushSignals, moves of 1024 or more
    // on raw 0..65535 axes, no Y / Z debounce), no poller (CMC_Application::domodal ticks the singleton), the runner
    // without ISLEFT / ISRIGHT
    bool joystickDirect = false;
    // CXTimer::remove of ric 0x100dc720: the entry leaves the list and is deleted at once (vt 0x40, then its dtor),
    // no removed flag; domodal 0x100dc7b0 walks the copy made at its start
    bool timerRemoveErases = false;
    // CXRandom::random_vector (N 0x100fb560, W 0x100fbdb0, WC 0x100cf0b0, ric 0x100c60c0) writes slot k at its static
    // buffer + 4 k. the buffer holds randomVectorBuffer ints (the next xref: N 0x10468fe0 / W 0x10466fe8 1200, WC
    // 0x103319c0 / ric 0x10321448 1000); slots from there on go to the emulated block (engine/rvecstatics.h). 0: no block
    int randomVectorBuffer = 0;
    // ric: no "Arguments error" test (N / W / WC refuse more than 10000)
    bool randomVectorNoArgTest = false;
    // the first slot whose write faults (ric .rsrc 1750, riwc .reloc 1400); 0: none below 10000
    int randomVectorFaultAt = 0;
    // the statics past the buffer the port models, as slots (0: not this game's); rvecstatics.h says what reads each
    RvecSlots randomVectorSlots{};
    // CCollisionInspector::addMonitoredObject of ric 0x100179d0: the alpha flag (+8) always 1, also on a known entry
    bool collisionAlphaAlways = false;

    // ric-scene (the scene group's rows): false / null keeps the other games' behaviour
    // CMC_Scene::getBehavioursList of a game whose list is its own and whose CMC_Application has none (its slot is
    // CMC_Scene's): ric 0x10093c90, six names, no ONACTIVATE / ONDEACTIVATE. null: the shared lists
    const std::vector<std::string>* sceneSignals = nullptr;
    // CMC_RunnerFactory::getRunner / initialize: no JOYSTICK (0x7e7) and no MOVIE (0x7e8) runner (ric 0x100926a0,
    // 0x10091a80): a call the factory serves for such an object goes through null
    bool factoryNoJoystickMovie = false;
    // CMC_Scene::monitorCollisions: the graphics object's monitored flag (vt 0x34, +0x140) set to 1, not to the
    // alpha choice (ric 0x10095bc0)
    bool monitorFlagAlwaysSet = false;
    // CMC_Application_Runner::runEnv: the behaviour looked up in the scene with no null test of the scene (ric
    // 0x100409d0): a missing scene is getObject through null
    bool runEnvNoSceneCheck = false;

    // ric-gfx: PIKLIB8.dll's animo, graphics object and refresh screen code where it is not the other
    // games'. false keeps rikn / rikwa / riwc as they are
    // CMC_Animo_Runner::isPlaying (riwc 0x1003cdc0, ric 0x10038040): the argument always compared as the event's
    // name, no event index
    bool animoIsPlayingByName = false;
    // CMC_Animo_Runner::setOpacity (riwc 0x1003e450, ric 0x100396d0): the value as a byte, no % 257
    bool animoOpacityNoMod = false;
    // CMC_Animo::done (ric 0x10035ba0): +0x58 not cleared after the resources' remove deleted the player
    bool animoDoneNoClear = false;
    // CMC_Animo_Runner::play (ric 0x10037e60): no addNotifier of the CMC_Animo before Play(name)
    bool animoPlayNoNotifier = false;
    // CMC_Animo_Runner::setPanning (ric 0x100397c0): (v - 400) * 3200 / 400, not / 1600
    bool animoPanBy400 = false;
    // CMC_Animo_Runner::setAnchor (ric 0x10039880): CENTER and the four corners only
    bool animoAnchorCorners = false;
    // CGraphicsObject::crop (ric 0x10028d10): the rect as given, no clamp to the picture
    bool cropNoClamp = false;
    // CGraphicsObject::mergeAlpha (ric 0x1002c2f0): no size test, the old save always restored, the mask's
    // alpha taken row by row from its start at the region's width
    bool mergeAlphaPlain = false;
    // CGraphicsObject::DeCompress (ric 0x1002b7b0): no compression 5 (JPEG) branch, the data stays packed
    bool deCompressNoJpeg = false;
    // CBackgroundManager::checkScrollMode (ric 0x100c8c80): mode 3 when the background fits the screen both
    // ways, where the others take 3 when it is bigger both ways
    bool bkgMode3Fits = false;

    // ric-img: false / null keeps rikn / rikwa / riwc as they are
    // CImage::Load(CFile*) of ric 0x1002f870: the PIK header's +0x10 (the jpeg size) and +0x18 (the compression) are
    // not read, so +0xc4 is 2 for a size other than the data size and 0 else, and +0xbc stays 0
    bool imgHeaderNoCompression = false;
    // CImage::Load(CXString, bool) of ric 0x1002fb10: a file CFile::Open does not find (+8 = 2000) goes to
    // CWindow::QuitOnError 0x100e1b30, which shows a MessageBoxA naming it (image_ric.cpp). null: nothing
    void (*imageFileMissing)(const std::string& name) = nullptr;
    // CMC_Image::done of ric 0x10073020: the whole done (image_ric.cpp). null: the shared one
    void (*imageDone)(objects::Image& im) = nullptr;
    // CMC_Image_Runner::setAnchor of ric 0x10074e40: CENTER and the four corners only, no LEFT / RIGHT / TOP / BOTTOM
    bool imageAnchorCornersOnly = false;

    // ric-coll (the coll rows; game_coll_ric.cpp): null / false / 0 keeps rikn, rikwa and
    // riwc as they are
    // the VARIABLE and ARRAY runners' handlers of a game whose dll differs from every other: asked in place of
    // runnerOverride (which the other runners still ask), true when it took the call
    bool (*runnerOverrideColl)(objects::Object& o, script::Ctx& ctx, const std::string& m, script::Args& a,
                               script::Value& out) = nullptr;
    // CMC_Variable(container, element): +0x4d is NETNOTIFY alone, TOINI does not set it (ric 0x100adda0)
    bool varNetNotifyOnly = false;
    // CMC_Variable::onChange's NETNOTIFY part where a game's differs (ric 0x100ae510: no null tests). null the shared
    void (*variableNetNotify)(objects::Variable& v) = nullptr;
    // CMC_MultiArray_Runner::safeGet of a set cell where a game's does not copy it (ric 0x1007f9b0: CMC_Double::getValue
    // into a new DOUBLE, whatever the cell's type). null: the copy
    script::Value (*multiArraySafeGet)(const script::Value& cell) = nullptr;
    // CMC_Sequence_Runner::setPanning: (v - 400) * 3200 / this (ric 0x1009ce80: 400); 0 for rikn / rikwa / riwc's 1600
    int seqPanDivisor = 0;
    // CSpeakingAnimation::stop: no block for a sound not started (+0x99 0): no stop of the sound and the animation
    // again, no notify 3 (ric 0x100d1a50)
    bool seqSpeakingStopNoUnstarted = false;
    // CSpeakingAnimation::finish: the playing animation stopped with notify (its CPlayable vt 0x48(1), ric 0x100d1d50
    // at 0x100d1db1), so onPlayableFinished stops the node and notifies 3 there, in the pass the wav ends, and END /
    // STOP play on unobserved. false: vt 0x48(0) (rikn 0x100e1410, rikwa 0x100e1490, riwc 0x100db1e0), the node done
    // when END / STOP ends
    bool seqSpeakingFinishStopNotifies = false;

    // ric-plug: the plugin dlls and the sound family. false / null
    // keeps rikn / rikwa / riwc as they are
    // the World.dll / Sekai.dll build the game ships, bound by objects/world_riwc_ric.cpp before World.dll loads
    // (ric: world/runner_ric.cpp, sekai/sim_ric.cpp). null for riwc's (the shared code's own)
    void (*worldDllVariant)() = nullptr;
    // CSound4::play (vt 0x44, SOUND^PLAY): vt 0xc4 with the kept position as it is, so a PLAY after a PAUSE goes
    // on from there (ric 0x100d0860); false zeroes it first (rikn / rikwa / riwc WC 0x100d9870)
    bool soundPlayKeepsPosition = false;
    // SOUND^SETPAN: ((v - 400) * 3200) / divisor cb (riwc setPanning WC 0x100a7870 1600, as N / W; ric's run case 9
    // 0x1009ecf2 inline, 400)
    int soundPanDivisor = 1600;
    // SOUND^LOAD gives no value (ric CMC_Sound_Runner::load 0x1009ea30 returns null); false: CSound4::Load's bool
    bool soundLoadNoResult = false;

    // ric-btn: false keeps rikn / rikwa / riwc's behaviour
    // CMC_NetServer / CMC_NetClient over DirectPlay 8, not winsock: no CMC_NetPeer (no queue, no poller, no
    // SENDVARIABLE / SENDTEXT / SENDBEHAVIOUR / GETLATESTTEXT), ric's runners and messages (objects/net_ric_riu.cpp)
    // the two makers (a null one keeps the shared classes); a game with them has no CMC_NetPeer queue or poller
    std::unique_ptr<objects::NetOwn> (*netServerOwn)(objects::Object& self, void* window) = nullptr;
    std::unique_ptr<objects::NetOwn> (*netClientOwn)(objects::Object& self, void* window) = nullptr;

    // ric-btn2: false keeps rikn / rikwa / riwc as they are
    // CButton::Force of a game whose own differs (ric 0x10014c00, objects/button_ric_risp.cpp: a visible +0x88 (onMove) is
    // hidden whenever the state changes and there is a click graphic, the release shows the standard, not the onMove
    // one); null: the shared one
    bool (*buttonForce)(objects::Button& b, bool pressed) = nullptr;
    // CButton::clone of a game whose own differs (ric 0x10015d10, riu 0x10013860, objects/button_ric_riu.cpp: the
    // new CButton keeps the source's id, the bytes before the three graphics are copied); null: the shared one
    void (*buttonClone)(const objects::Button& from, objects::Button& to) = nullptr;
    // risp and riu keep a frame of compression 4 rle packed (risp's CFrame::Redraw 0x100043e0 decodes it for the draw
    // and puts the packed buffers back; riu's 0x10004300 decodes it while it is the animo's drawn frame, +0x1cc, and
    // CAnimo6::Redraw 0x1000b510 brings it back with bringBackCompressed 0x10025f60 when another frame is drawn), and
    // CAnimo::Set copies the frame's alpha pointer as it is (risp 0x1000a600 +0xbc, riu updateWithCurrentFrame
    // 0x1000ae30 +0x9c). what reads that pointer reads the rle stream: the collision walk, getAlpha, mergeAlpha's
    // mask, and GetPixel (risp 0x10020cc0, riu 0x10024d70), which decodes it only when the animo's own compression
    // (frame 0's at the load) is 4. the bundles keep those streams (formats/ann.h annRleAlpha, BWA3). those reads run
    // in strict mode only; the default reads the decoded planes as before
    bool annRleAlpha = false;
    // riu: an animo whose frame is its drawn one when Set copies it takes the decoded plane (+0x8c then w * h); a
    // frame of compression 2 was decoded by Load3 0x100089d0's CAnimo::DeCompress (CGraphicsObject::DeCompress
    // 0x10025d30 leaves +0x8c, the lzo size), so GetPixel's bound is that size
    bool animoRleDrawnDecoded = false;
    // CMC_Scene::monitorCollisions of risp 0x1003ad80 / riu 0x10067130: no once-only test (rikn's 0x100036e8 returns
    // while the player's monitor flag is set), so a MONITORCOLLISION after a REMOVEMONITORCOLLISION (which leaves
    // the flag, riu 0x1002ff90) monitors again (risp 21most's BEHENABLEMONITORCOLLISIONS) in both modes
    bool sceneMonitorEveryCall = false;
    // CGraphicsObject::DeCompressRLE2 of riu 0x10025ee0 and risp 0x10021c60: the packed pointers and depth are not
    // kept (N 0x100bb1a0 / W / riwc / ric write them to +0x124 / +0x128 / +0x12c); gfx/gobject.cpp
    bool gobjDecompressNoHold = false;
    // CButton::Enable 0x10015510 / DisableButVisible 0x100154c0 of ric: no CWindow::EndActiveCursor of their own (only
    // CHotSpot::Enable's)
    bool buttonNoEndCursor = false;
    // CHotSpotButton::OnLButtonUp of ric 0x10015060: after ONRELEASED and ONACTION the standard is shown again while
    // the button is still enabled (CControl::IsEnabled, vt 0x34)
    bool buttonUpShowsStd = false;
    // CMC_Mouse_Runner::run of ric 0x1007d080 case 0xb (MOVE): both sums take getPosX 0x10071fa0, setPosition(posX + dx,
    // posX + dy), as riwc's move 0x10083050 (which runnerOverrideRiwc does); rikn / rikwa add dy to posY
    bool mouseMoveTwiceX = false;

    // ric-btn3: null keeps rikn / rikwa / riwc as they are
    // the game's own CMC_Text_Runner handlers, asked after runnerOverride (ric: setRect 0x100aabf0, and riwc's
    // setPosition); true when it took the call (the result in out)
    bool (*textRunner)(objects::Text& t, script::Ctx& ctx, const std::string& m, script::Args& a,
                       script::Value& out) = nullptr;

    // ricint: false keeps rikn / rikwa / riwc as they are
    // CMC_Animo::done of ric 0x10035ba0: removeCollisionsMonitoring (vt 0x90) whenever +0x58 is set, after the delete
    // too; the others call it (vt 0xa4, riwc 0x94) only in a scene for a non clone whose player the remove kept
    // (ric's CMC_Image::done 0x10073020 does the same through vt 0x8c: imageDoneRic)
    bool animoDoneUnregistersAlways = false;

    // timerset (CMC_Timer::set): false keeps rikn and
    // rikwa as they are
    // CMC_Timer::set (riwc 0x100b54a0, ric 0x100acda0): CXTimer::reset, then the argument into the tick counter (+0x54,
    // which enable clears and onTimer counts up), the limit (+0x58, TICKS) kept. rikn's 0x10098f80 writes the limit,
    // rikwa's 0x100996a0 the limit and 0 into the counter (timerSetClearsTicks)
    bool timerSetWritesTicks = false;
    // riu-core (game_core_riu.cpp): false / null keeps rikn, rikwa,
    // riwc and ric as they are
    // CWindow::Tick of riu 0x100a3c10: with no message and the window active (+0xec) CXTimer::domodal, the
    // animations, the sounds, the window's vt 0x20 (Redraw), +0x40 and the global 0x102b55dd set, then the keyboard
    // poll 0x1002a200; no pollers, no CCollisionInspector::tick, no flushSignals (Runtime::windowTickRiu)
    bool tickRiu = false;
    // the keyboard poll that Tick calls last (riu 0x1002a200: ric's CKeyboard::tick, keyboard_ric_riu.cpp)
    void (*keyboardPoll)(Input& in, uint32_t now) = nullptr;
    // CCollisionInspector of riu: no tick; onPositionChanged 0x10014320 checks the moved object against every
    // monitored one at once (collision_riu.cpp); removeMonitoredObject 0x100142c0 deletes the entry at once;
    // addMonitoredObject 0x10014260 sets +4 (the alpha choice) of a known entry too
    void (*collisionOnMove)(CollisionInspector& ci, gfx::Drawable* moved) = nullptr;
    // CAnimationManager of riu (0x10001060 / 0x100010c0 / 0x10001140): one linked list walked as it is, no copies,
    // an entry unlinked and deleted at once (anim.cpp)
    bool animLinkedList = false;
    // CXRandom of riu (0x10088a60 / 0x10088a80 / 0x10088aa0): GetTickCount in rdtsc's place, added as it is (no shift),
    // and random(int) with no zero test (% 0 faults)
    bool randomTickCount = false;
    // CXTimer of riu: no CXTimer::enable / pause / resume and no CWindow::pause in PIKLIB71 (not exported, no
    // static CXTimer::enabled): a scene pause leaves the timers running
    bool timersNoPause = false;
    // riu's CWindow ctor 0x100a2fe0: no CPublicTrash, so no 10000 ms timer entry for it (Engine)
    bool noPublicTrash = false;
    // riu's CUnit6::startMusic(void) 0x1009f250: no force and no compare with the last name (engine.cpp)
    bool unitMusicRiu = false;
    // riu's CWindow::setMusicVolume 0x100a5c50 -> 0x10084160 -> CSndStream::setVolume 0x10090bb0: neither the stream
    // (+0x10) nor its buffer (+0x24) tested (rikn 0x100e9650 / 0x100eca80, rikwa 0x100e96d0 / 0x100ecb00, riwc
    // 0x100c8790 / 0x100d7c80, ric 0x100bfa10 / 0x100cf720 test both; risp has no setMusicVolume)
    bool musicVolumeUnchecked = false;
    // riu's CHotSpot::findAt 0x100281f0: the last hotspot of the top priority, no min / max priority window
    bool hotspotTopLast = false;
    // riu's CHotSpot::TestHit 0x10028070: the rects tested with the right and bottom edges included
    bool hotspotRectInclusive = false;
    // riu's window procedure 0x100a23d0 (a label ghidra made no function for, walked with rea's instruction reads):
    // WM_MOUSEMOVE only inside the client rect, WM_LBUTTONDOWN only once per frame (the global 0x102b55dd, which
    // CWindow::Tick sets and the button clears); no WM_KEYDOWN / WM_KEYUP / WM_CHAR / WM_TIMER cases (the keyboard is
    // DirectInput's, polled at the end of Tick: keyboardPoll)
    bool wndProcRiu = false;
    // riu: the key table ISKEYDOWN reads (CKeyboard +0x20, 0x1002a5a0) changes only at the keyboard poll's
    // GetDeviceState (0x1002a200, the end of CWindow::Tick), together with ONKEYDOWN / ONKEYUP
    bool keyStatePolled = false;
    // riu-core-lw: riu's CUnit6::onEndDragging 0x1009f680: the target's vt 0x28 (Enable(1)) and vt 0x5c
    // (onEndDragging) first, with the drag still set (+0x2c), then +0x2c cleared and
    // CRefreshScreen::SetPriority(+0x48, +0x30) of the dragged object; ric 0x100df330 puts the priority back first
    bool unitEndDragPriorityAfter = false;
    // riu's CHotSpot::OnMouseMove 0x100277e0: the focus off walk (a copy, vt 0x10) tests no min / max priority
    // (PIKLIB71 has no CHotSpot::minPriority / maxPriority statics)
    bool hotspotNoPriorityWindow = false;

    // riu-animo: PIKLIB71.dll's animo and graphics object code
    // where it is not the other games'. null / false keeps rikn / rikwa / riwc / ric as they are
    // the ANIMO runner's handlers of a game whose CMC_Animo_Runner differs (riu: objects/animo_riu_risp.cpp), asked in
    // CMC_Animo's call before the shared handlers; true when it took the call (the result in out)
    bool (*animoRunner)(objects::Animo& a, script::Ctx& ctx, const std::string& m, script::Args& args,
                        script::Value& out) = nullptr;
    // CMC_Animo::done of a game whose own differs (riu 0x1002e530: ONDONE first, then the player unlisted,
    // hidden, off the screen and deleted, whoever else holds it). null: the shared one
    void (*animoDone)(objects::Animo& a) = nullptr;
    // no CMC_Animo::getSignalEvent (riu: the signal handlers 0x1002d460 / 0x1002d590 / 0x1002d940 / 0x1002da70 /
    // 0x1002dc80 take the upper cased event name as it is, a _REVERSE suffix stays)
    bool animoNoSignalEvent = false;
    // CMC_Animo::onCollision / onCollisionFinished (riu 0x1002da70 / 0x1002dc80, the same instructions): the
    // first try ends with the other's name in both, the third is the plain signal with no parameters (no
    // CXArray of the two names)
    bool animoCollisionNoArgs = false;
    // CMC_Animo(CWindow*, CMC_Scene*, CMElement*) (riu 0x1002bfe0) reads no FPS property: the file's fps stays
    bool animoNoFpsProperty = false;
    // CAnimo::SetEventFrame(int, int) (riu 0x10006490): no GetEventNo and no frame -1 to 0, the event only
    // tested against the count from above, the frame against the event's from above
    // (also GetEventInfo 0x10003940, GetFrameInfo 0x10003980 and SetEventFrame(int, CXString) 0x1000a580: no
    // GetEventNo, -1 is not the current event)
    bool animoSetEventFrameRaw = false;
    // CAnimo Play 0x100074c0 / Continue 0x10007410 / StopNoNotify 0x10007660 / Pause 0x10007770 / Resume
    // 0x100077c0 (riu): only +0x1d8, never the CPlayable status (+0x18 of the CPlayable side, which
    // CPlayable::isPaused 0x10002520 reads)
    bool animoNoPlayableStatus = false;
    // CPlayable::notify riu 0x10086a00 / risp 0x10047c10: the live notifier list (its count read again after each
    // call); the others clone it first (WC 0x100ccf60), so a notifier added while the CMC_Animo handlers run is not told
    bool playableNotifyLive = false;
    // CAnimo::SetFPS 0x100038c0 (riu): +0x1e4 as it is, no raise to 1
    bool animoSetFpsRaw = false;
    // riu-animo wave 3
    // CGraphicsObject::Save(CXString, _compression) (riu 0x10002b90) only frees the name and Save(CFile*,
    // _compression) (riu 0x10038740) is an empty body: an IMAGE's graphics are never written
    bool gfxSaveNone = false;
    // CGraphicsObject::SetPosition / Move (riu 0x10024c20 / 0x10024c50) and CAnimo::SetGlobalPosition / SetPosition /
    // Move (riu 0x10005010 / 0x10005050 / 0x100050d0) tell the window's collision inspector (onPositionChanged
    // 0x10014320, vt 0x24) every time: there is no monitor flag to test, the inspector's find decides
    bool collisionNotifyAlways = false;
    // CRefreshScreen::Redraw (riu 0x1008bf60): ONINITIALUPDATE ungated the first frame, else ONUPDATE; ONUPDATED after
    // the drawing every frame; no ONINITIALUPDATED (objects::canvasRedrawFrame)
    bool canvasRedrawRiu = false;
    // the refresh regions (gfx/refreshregion_riwc_ric_riu_risp.cpp): 1 risp's CRefreshScreen (PIKLib61 __redraw 0x1004c9d0,
    // region add 0x1004bc60, the background rect list), 2 riu's (PIKLIB71 __redraw 0x1008ba60, the splitting add
    // 0x1008a520, the +0x108 flag); 0: the frame drawn whole (the other games' render). in strict mode only
    // (gfx::regionsActive): default mode draws every frame whole in every game
    int refreshRegions = 0;
    // the refresh regions, model 3 (riwc, ric): mergeAlpha's new rect gets the image's position (+0x7c / +0x80) added
    // (riwc 0x10030ae0, 0x10030dc8); restoreAlpha and the old rect never (riwc 0x10030a00, ric 0x1002c210 / 0x1002c2f0
    // neither)
    bool regionMergeAlphaAtPos = false;
    // the window procedure's WM_ACTIVATEAPP invalidates the whole screen on activation (ric: Czarodzieje.exe 0x406a00,
    // riwc: Wehikul.exe 0x402380)
    bool regionActivateInvalidates = false;
    // riu-animo ledger wave
    // CRefreshScreen::CBackgroundManager::Redraw (riu 0x1008afc0): no scroll mode and no modulo of the position
    // written back; the blits by the position's sign and the sizes (Canvas::backgroundBlitsRiu), and no
    // background surface is a call through null (+0x10, vt 0x7c)
    bool bkgRedrawRiu = false;
    // riu's CMC_Text_Runner::run 0x10074270: LOAD calls the text's vt 0x58, CGraphicsObject::Load(CXString) 0x100256b0,
    // which loads no file; ISNEAR's result is never stored (NULL comes back); the fallback returns CMC_Runner::run's
    // result (0x1007575f)
    bool textLoadNoFile = false;
    // riu's CTextFormatCode(int, CXString) 0x1009c650, mode 5: the E code's width is toNumber * 0.5 (the double at
    // 0x100b7878), _ftol (0x1009c7eb FILD, 0x1009c7ef FMUL, 0x1009c7f5)
    bool textEditCodeHalfWidth = false;
    bool textIsNearNull = false;
    // CMC_Text_Runner::setRect with four arguments reads them 0, 1, 2, 3 (ric 0x100aac71..0x100aacac); rikn
    // 0x10096f52..0x10096f95, rikwa and riwc 0x100b31e3..0x100b3220 read them 3, 2, 1, 0
    bool textSetRectForward = false;
    bool textFallbackResult = false;
    // risp's CBackgroundManager::Redraw 0x1004c310: optimize, then the blits only when +0x24 (the background) is
    // set; no position read, so no surface is no fault
    bool bkgRedrawNullSkip = false;
    // the STATICFILTER ROTATE kernel of a game whose own differs (riu 0x10026b70: gfx::rotateFilterRiu). null:
    // staticRotate (riwc / ric) or gfx::rotateFilter. riu-int compared the listings: riu's is not riwc 0x10031d60's (a
    // flag argument and its own block first, the position and size through vt 0x70 / 0x24, not 0xcc / 0x54), so it stays
    // apart
    gfx::Rotated (*staticRotateRiu)(const formats::Bitmap& src, double degrees, int smooth) = nullptr;
    // the WATER filter's tables (riu 0x10022ce0): the x87's fsin / fcos of the fsqrt as it is, each stored as a
    // float (the others: the distance a float first, then the crt's _CIsin / _CIcos)
    bool waterTablesFsin = false;
    // CRandomizedSound's IsPlaying (riu vt 0xb8 0x10088f80): the child last picked (the others keep CSound4's on
    // a buffer it never has: false)
    bool randomSoundIsPlaying = false;

    // riu-seq (engine/game_seq_riu.cpp): null keeps rikn / rikwa /
    // riwc / ric as they are
    // PIKLIB71's CSequencedPlayable, CSpeakingAnimation, CSimpleAnimation, CMC_Sequence and CResourcesManager
    // (objects/sequence_riu_risp.cpp)
    const objects::SeqOpsRiu* seqOps = nullptr;
    // PIKLIB71's CSound4 (engine/sound_riu_risp.cpp): Play from 0 with no state and no ONRESUMED, resume is Play
    const SoundOpsRiu* soundOps = nullptr;
    // PIKLIB71's CMC_Sound (objects/sound_riu.cpp): the unit's resources in any container, done deletes the CSound4
    // with no ONDONE, no ONRESUMED in the signal list
    const objects::SoundObjOpsRiu* soundObjOps = nullptr;

    // riu-text (game_text_riu.cpp): false / null keeps rikn, rikwa,
    // riwc and ric as they are
    // CText6::parseText of riu 0x1009aad0: only '\r' ends a line; a '|' is a letter like any other
    bool textPipeIsLetter = false;
    // CText6 of riu (0x150, ctor 0x10099420): no colour field; setText 0x10099680 stores convTab(text) with no
    // "<COLOR..>" wrap (riwc's vt 0x118 call), setFont 0x10099600 takes no colour from the font
    bool textNoColor = false;
    // CTextFormatCode(int, CXString) of riu 0x1009c650: a colour code (6) is toNumber of the whole tag text, no
    // "r,g,b" form and no depth
    bool textColorCodeNumber = false;
    // CMultilineText6::splitMultiText of riu 0x10081400: its switch has modes 1 to 5 only, so a colour code is not
    // written back into the split lines
    bool splitMultiNoColor = false;
    // CSimpleFont6::setColor of riu 0x1008fce0: the strip filled with CColor(c).GetInBPP(the screen's depth)
    // (riwc's CColor, dllcolor.cpp), not with c itself
    bool fontColorInBpp = false;
    // CMC_Text of riu (0x10071c80, 0x10072670): a CCollisionObserver. MONITORCOLLISION / MONITORCOLLISIONALPHA
    // monitor its text, ONCOLLISION / ONCOLLISIONFINISHED are sent for it, the dtor unregisters it
    bool textMonitorsCollisions = false;
    // CEditBox6::onChar of riu 0x10019a50: riwc's one line insert (editBoxOneLine) with no rect width test
    bool editBoxCharNoWidth = false;
    // CEditBox6::activate(false) of riu 0x100194a0: the cursor graphic hidden after the timer is removed
    bool editBoxOffHidesCursor = false;
    // CFile::getLocalPath of riu 0x1001c5a0: only CFolder::DATA_FOLDER is looked for in the name (getEXEPath + the
    // name from there), no COMMON_FOLDER, no upper cased WAVS_FOLDER
    bool localPathDataOnly = false;
    // CPath::resolveFileName of riu 0x10085e40: '$' alone starts a rooted name, and it is getEXEPath + the rest
    // (the cd path of rikn / rikwa / riwc / ric's '$' and '&' is not asked)
    bool resolveDollarExe = false;
    // CMC_Dialog_Runner of riu (run 0x10048020, prepareMthHashSet 0x10048060): SHOW alone, and it does nothing
    bool dialogShowNothing = false;
    // CEditBox6::setColor of riu 0x10019e50: 0 sets the label's text to the box's text, any other c to
    // sprintf("<COLOR%d>", c) + the text + "<COLOR0>" (a colour code riu's CText6 parses); no colour is kept
    bool editBoxColorAsCode = false;
    // CEditBox6::setVisibility of riu: the body 0x100a4950 is a bare return (CWindow::LockBackground's)
    bool editBoxVisibilityNothing = false;
    // CUnit6::onKeyDown of riu: the same bare return 0x100a4950, no TAB between the edit boxes
    bool unitKeyDownNothing = false;
    // the game's own CMC_Font_Runner handlers (riu: setColor 0x10050770); true when it took the call
    bool (*fontRunner)(objects::Object& font, script::Ctx& ctx, const std::string& m, script::Args& a,
                       script::Value& out) = nullptr;

    // riu-coll (engine/game_coll_riu.cpp): false / null keeps rikn, rikwa,
    // riwc and ric as they are
    // CMC_Timer(window, scene, element) of riu 0x10076900: no ENABLED property, a timer starts enabled
    bool timerNoEnabledProp = false;
    // CMC_Timer::enable of riu 0x10076f20: no test of the enabled byte, the ticks cleared and the entry reset every time
    bool timerEnableAlways = false;
    // CMC_Timer::set of riu 0x10076f70: CXTimer::reset, then the argument into the tick counter (+0x44, which enable and
    // reset clear and onTimer counts up), the limit (+0x48) kept: the timerset field above (timerSetWritesTicks)
    // CMC_Array of riu: no SENDONCHANGE (ctor 0x100370f0), no ONCHANGED in getBehavioursList 0x1007b810, no onChanged
    // in any of add, insertAt, changeAt, swap, the *at and sum family (0x10037210 ..)
    bool arrayNoOnChanged = false;
    // CMC_Double::store 0x10048fb0 / restore 0x10048fe0 of riu: CXArchive << / >> double are the __int64 bodies
    // (0x1000ee30, 0x1000ecb0): the double's 8 bytes as they are, no fixed point
    bool archiveDoubleRaw = false;
    // CButton::Set of riu 0x10012660: the accent block (CHotSpot::Set, then Accent) only for a non null graphic
    bool buttonSetAccentNeedsGfx = false;
    // CXRect::sub of a game whose dll has its own (riu 0x10089d60, xvalues_riu.cpp). null: rikn's (xvalues.cpp)
    std::vector<XRect> (*xrectSub)(const XRect& s, const XRect& o) = nullptr;

    // riu-btn: false / null keeps rikn / rikwa / riwc / ric as they are
    // CMC_Button(CWindow*, CMC_Scene*, CMElement*) of riu 0x10041570: the CButton made in the ctor itself, Enable
    // before any graphic, PRIORITY as given, RECT through CMElement::getPropertyRectValue (objects/button_riu_risp.cpp)
    bool buttonCtorRiu = false;
    // CMC_Mouse(CWindow*, CMC_Scene*, CMElement*) of riu 0x10058dd0: no GetCursorPos, +0x48 / +0x4c start at 0
    bool mouseCtorNoPos = false;
    // the runner cases of a game whose own differ, asked after the signal flags (riu: CMC_Mouse_Runner SHOW / HIDE /
    // SET, CMC_Keyboard_Runner ISKEYDOWN; objects/button_riu_risp.cpp); true when it took the call (the result in out)
    // CMC_Image::clone of riu 0x10053c60: no CResourcesManager get, and the copy goes on the screen at the original's
    // priority, 0 when that is -1
    bool imageCloneRiu = false;
    // CXRect::IsInRect of riu 0x10089ae0 / 0x10089b10, in CMC_Image::onMouseMove 0x10053d00 / onClick 0x10053f40 /
    // onRelease 0x100540d0, and in CRefreshScreen::getGraphicsAt 0x1008c640 (gfx::Canvas::graphicsAt): the right and
    // bottom edges are inside
    bool inRectInclusive = false;
    // riu's CRefreshScreen::getGraphicsAt 0x1008c640 reads a graphic's alpha with ClientCoords (vt 0x8c) and
    // CGraphicsObject::GetPixel(-1) 0x10024d70: width * y + x with no column or row bound (Drawable::getPixelAlphaRisp,
    // past the plane's size 0, gfxPixelPastIsChannel false), so a point on the inclusive right edge reads the next
    // row's first byte
    bool graphicsAtPixelIndexed = false;
    // CMC_Image(CWindow*, CMC_Scene*, CMElement*) of riu 0x10052830: with PRELOAD TRUE the CImage is loaded again
    // after the first load or the resources' get (0x10053035)
    bool imagePreloadReloads = false;
    // CMC_Image_Runner::getAlpha / getPixel of riu 0x10054db0 / 0x10054e40: no test of the point against the box
    bool imageAlphaNoBox = false;
    // riu-btn wave 3:
    // CImage::Save(CFile*, _compression) of riu 0x10029000 (Save(CXString) 0x10029410 opens with mode 0x16 and calls
    // it): the 0x28 byte PIK header and the data as they are, no crop by the clipping rect
    bool imageSaveNoCrop = false;
    // CMC_Image_Runner::load of riu 0x100547a0: Load(name, true) (vt 0x98) on the CImage the IMAGE has, no
    // CMC_Image::load (no resources, no new CImage)
    bool imageLoadInPlace = false;
    // riu's CMC_Scene::monitorCollisions 0x10067130 has no +0x140 test, the runner's monitorCollision 0x10054ce0 /
    // removeMonitorCollision 0x10054d40 set and clear no flag, and CGraphicsObject::SetPosition 0x10024c20 tells the
    // inspector (onPositionChanged) whatever the flag
    bool imageMonitorNoFlag = false;
    // ~CMC_Image of riu 0x10053190: removeCollisionsMonitoring, Visible(0) and the screen's operator>> of +0x44
    // (a clone's CImage deleted), where the others only drop the mouse listener
    bool imageDtorTeardown = false;
    // CMC_Image 0x10052830 with no resources manager (getUnit's vt 0x7c null): CResourcesManager::add 0x1008c9c0 on a
    // null this, which for a named CImage reads +0xc of null
    bool imageNullResourcesAdd = false;
    // CMC_CanvasObserver_Runner::getGraphicsAt of riu 0x10044e30: min and max (arguments 3 and 4) are read once
    // there are more than 3 arguments, so 4 arguments read one past the vector
    bool graphicsAtMinMaxFrom4 = false;
    bool (*btnRunner)(objects::Object& o, script::Ctx& ctx, const std::string& m, script::Args& a,
                      script::Value& out) = nullptr;

    // riu-scene: false keeps the other games' behaviour
    // PIKLIB71's script model (script/interp_riu_risp.cpp, objects/behaviour_riu_risp.cpp): a behaviour's code is kept as text
    // lines and each line is parsed again when it runs (CMC_Behaviour::runLine 0x1003e6d0), with no
    // CMC_Behaviour_Entry; @IF / @WHILE / @RETURN are the dummy runner's; RUN / RUNC answer __RETURN__ and drop a
    // BREAK's true; conditions resolve their operand texts each time and keep ONRUNTIMESUCCESS / ONRUNTIMEFAILED
    bool lineInterp = false;
    // how a runner reads its arguments (script::Args in script/value.h): 0 getParameter calculates a "[...]" one on
    // every read (rikn 0x1007e540, rikwa 0x1007e9d0, riwc 0x10099290, ric 0x100913b0), 1 riu (0x10061c40: the slot
    // as it is, the typed getters write their converted value back into it), 2 risp (0x10038190: the slot as it is,
    // the typed getters convert it every time)
    int paramRead = 0;
    // CMElementsLoader::load 0x1007ec30: the tokenizer's separators are " :=\n", a space among them
    bool cnvSpaceDelimits = false;
    // riu-scene wave 2: PIKLIB71's name tables (engine/scene_riu_risp.cpp). a scene's CHashtable is made by its own
    // initialize, not by the ctor: CMC_Scene(window, parent, element, type) 0x100630a0 puts nothing, the parser's
    // episode / application ctors (0x1004b740 / 0x10034910) only setParent their scenes and make an empty table,
    // and the scene, its episode and the application go into the scene's table at each initialize
    bool sceneTablesAtInit = false;
    // CMC_Scene::initialize / unload as a whole (vt 0x70 / 0x8c of a scene). null where the shared ones are the
    // game's
    bool (*sceneInit)(SceneBase& s, SceneBase* prev) = nullptr;
    void (*sceneUnload)(SceneBase& s, SceneBase* next) = nullptr;
    // CMC_Scene::getId 0x10066f50 answers 0 for a scene not among the subs (the others' getSubId -1): NEXT from no
    // current scene goes to the second
    bool sceneIdMissingZero = false;
    // CMC_Scene_Runner::runClones 0x10068610: the behaviour is getObject's, a name that finds none is a call through
    // null (no "temp" behaviour made from the text)
    bool runClonesNoTemp = false;
    // CMC_Runner::msgBox 0x10062150: MessageBoxA(window, the object's toString (vt 0x14), "NAME (TYPE)", 0) when the
    // runner has a scene; the later dlls' case is empty
    bool runnerMsgBox = false;
    // CMC_Scene::resolve 0x10065600 / resolveObjects 0x10065eb0: the types the switch knows; any other element goes
    // to resolveEx (the DLLS modules). null where the shared registry's types are all the game's
    bool (*typeKnown)(const std::string& type) = nullptr;
    // CMC_CNVLoader::load / release as a whole (riu 0x100459f0 / 0x10045c20, objects/cnvloader_riu.cpp). null where
    // collections.cpp's cnvLoaderLoad / cnvLoaderRelease are the game's
    void (*cnvLoaderLoad)(objects::Container* c, const std::string& file) = nullptr;
    void (*cnvLoaderRelease)(objects::Container* c, const std::string& name) = nullptr;
    // CMC_Scene::getGraphicsObject: the char between an ANIMO's name and its frame's (riu 0x10065100: '#'; the
    // later dlls' CMC_ObjectsContainer::getGraphicsObject '!')
    char graphicsFrameSep = '!';
    // CMC_Scene::createObject (riu 0x10067390): BUTTON only (no VGO), and no initializeBehaviours of the new button
    bool createObjectButtonOnly = false;
    // CMC_Scene_Runner of riu: removeClones 0x100696d0 loops from `to` while below `from` and deletes with no done;
    // setMusicPan 0x100699a0 is ((v - 400) * 3200) / 400
    bool removeClonesRiu = false;

    // riu-scene-lwA: false keeps the other games' behaviour
    // PIKLIB71's FILTER (CMC_Filter 0x1004d4a0, its CGraphDynamicFilterIfc 0x1004e290): ACTION FADEIN, FADEOUT,
    // FADEINOUT, PATH or WATER (no WAVING); no ONEATTIME; a kernel that is done stops its record by the graphics object
    // (0x1004e640), so the run ends with the stop's notifier; WATER's tables by the x87's own fsin / fcos; no serialize
    bool filterRiu = false;
    // PIKLIB71's STATICFILTER (CMC_StaticFilter 0x1006c340, the ifc's slots 0x1006c920 .. 0x1006d570): COLORCHANNEL,
    // GRAYSCALE, BLUR, ROTATE, SCALE, NEGATIVE (no RANDOMJITTER, no WAVES); ROTATE takes ANGLE only, SCALE FACTORX /
    // FACTORY only, the base CANUNDO / CURRENTFRAME (no ONEATTIME, no SMOOTH, no BYCENTER); the frame observer keeps
    // every frame it filtered (no restore of the frame left), UNLINK restores them all; no done or serialize of its own
    bool staticFilterRiu = false;
    // CMC_Vector::toString 0x1007ba60: the doubles joined by "," with no "0." put before them
    bool vectorToStringPlain = false;
    // CMC_CanvasObserver's getBehavioursList of riu (0x10044490, vt 0x48): six names, ONINIT ONDONE ONSIGNAL
    // ONINITIALUPDATE ONUPDATE ONUPDATED (no window focus pair, no ONINITIALUPDATED)
    bool canvasObserverSixSignals = false;

    // riu-int: false keeps the other games as they are
    // CMC_Keyboard of riu: onKeyDown 0x10057e60 / onKeyUp 0x10058030 test only their signal's flag (no +0x41 enabled
    // test) and write no latest key
    bool keyboardRiu = false;
    // CMC_Keyboard::getKeySignal of a game whose dll has its own table (riu 0x10057ac0, keysignal_riu.cpp: no letters,
    // digits, space, tab or backspace). null: input.cpp's keySignalName
    const char* (*keySignal)(int code) = nullptr;
    // riu-int2: CSwitchButton's copies (objects/switchbutton_ric_riu_risp.cpp): ric's copy ctor 0x100161b0 / operator=
    // 0x100162a0 share the +0x2c rect pointer; false: riu's 0x10013c80 / 0x10013d80 copy the inline CXRect (+0x28)
    bool switchButtonSharesRect = false;

    // port-ric (game_port_ric.cpp) and port-riwc / -2 / -3
    // false / null keeps rikn and rikwa as they are. riwc's and ric's dlls have the
    // same code for the kernels below (listings masked, only the vtable slots differ),
    // so both rows set the same fields
    // STATICFILTER SCALE's settings of ric 0x100a1ad0 know FACTORX and FACTORY alone (no BYCENTER); riwc's 0x100aa810
    // also BYCENTER
    bool staticScaleNoByCenter = false;
    // the STATICFILTER settings' keys of riwc and ric: ROTATE (riwc 0x100aa710, ric 0x100a19b0) only ANGLE, SCALE no
    // SMOOTH. the base (riwc 0x100a9000 = ric 0x100a02d0) is N's: CANUNDO, CURRENTFRAME, else the filter settings (riwc
    // 0x10071a70 = ric 0x1006c890) with ONEATTIME; port-riwc's "no ONEATTIME" missed that call (dllports merge)
    bool staticFilterKeysRiwcRic = false;
    // STATICFILTER ROTATE's kernel (riwc 0x10031d60 = ric 0x1002d3f0, gfx/rotate_riwc_ric.cpp: the folded angle
    // constant, fsin / fcos, its row sum's order, msvcrt's _ftol, no SMOOTH pass); null: gfx::rotateFilter
    gfx::Rotated (*staticRotate)(const formats::Bitmap& src, double degrees) = nullptr;
    // the STATICFILTER WAVES kernel (riwc 0x10032350 = ric 0x1002d9a0): fild col, fmul DENSITY, the fsin instruction,
    // fimul AMPLITUDE, msvcrt's _ftol (N 0x100c1350 calls msvcr80's _CIsin and _ftol2)
    bool staticWavesFsin = false;
    // GRAYSCALE (ric 0x10027980); null: rikn's (gfx/surface.cpp)
    formats::Bitmap (*staticGrayScale)(const formats::Bitmap& src, int bpp) = nullptr;
    // the STATICFILTER unlink (riwc 0x100a9d80, ric 0x100a1050) and the frame notifier (riwc 0x100aa0c0, ric
    // 0x100a1380) read done[] (e +0x18) of an ANIMO's record under CURRENTFRAME with no test of e +8 (N 0x1008d0e0 /
    // 0x1008d410 test it): a record linked while CANUNDO was false has no arrays (e +0x1c 0 from the environment's
    // ctor), so the dll reads through null
    bool staticFilterNoBackupTest = false;
    // FILTER (objects/filter.cpp) of riwc and ric: the kernels' and records' _ftol (msvcrt's, the low half of a
    // qword fistp) and the fsin / fcos / fsqrt instructions where rikn calls _ftol2 / an inline fistp and msvcr80's
    // _CIsin / _CIcos / _CIsqrt (the WATER tables riwc 0x100704c0 / 0x1002bf30 = ric 0x1006b250 / 0x10027540, the
    // WAVING kernel riwc 0x1002c180 = ric 0x10027790)
    int (*filterFtol)(double v) = nullptr;
    objects::x87::DD (*filterSinCos)(double x, bool cos) = nullptr;
    // the fades' nan compares (riwc 0x1001ff40 / 0x1001fff0 = ric 0x1001f9f0 / 0x1001faa0): FADEOUT's and FADEINOUT's
    // way down take an unordered compare as reached, and the opacity is left alone after an unordered one
    bool dynFilterRiwcRic = false;
    // the dummy runner's table of riwc (prepareMthHashSet 0x10067d90) and ric (0x10062bd0, the same code) has ids
    // 1..0x12 and no FOR (N 0x10053790's 0x13), its run (riwc 0x10069000, ric 0x10063e40) no case 0x13: @FOR finds no
    // id and the run's default hands back null, nothing runs
    bool builtinNoFor = false;
    // @LOOP of riwc (0x1006a680, at 0x1006a97c) and ric (0x10065400, at 0x100656fd; script/interp.cpp): an old _I_
    // put back into this container whatever container held it (N 0x100556f0: only when its +0x3c is this one)
    bool loopPutBackRiwcRic = false;
    // CMC_Vector's len (ric 0x100b46e0, normalize 0x100b4710; objects/vector.cpp): the fsqrt instruction; null:
    // msvcr80's _CIsqrt (rikn / rikwa)
    double (*vectorFsqrt)(double v) = nullptr;
    // FIFO / LIFO POP of an empty queue (ric 0x1008f810, objects/queue.cpp): ONEMPTY, then the queue's pop (null when
    // still empty); false: ONEMPTY and a pooled "NULL" (rikn / rikwa 0x1007cf30)
    bool queuePopAfterEmpty = false;

    // the VIRTUALGRAPHICSOBJECT's testHit(CXPoint) riwc 0x100e8b30 = ric 0x100dffd0 (vt 0x50, no skip flag): with a
    // mask, inside the own bounding box the mask's alpha at (y - +0x80) * +0x38 - +0x7c + x, else false; no mask: no
    // source true, else the source's testHit. false: N 0x100d3fb0 / W 0x100d4030, the same with the skip flag
    bool vgoTestHitRiwcRic = false;

    // port-riwc-3: false keeps rikn / rikwa / ric as they are
    // CNetworkClient's receiver thread 0x100c8d70: no Sleep between the receives (N 0x100e6d30 sleeps 1000 ms)
    bool netClientNoSleep = false;

    // dllfix: false keeps rikn / rikwa / riwc as they are
    // ric's @LOOP 0x10065400 reads its step variable again after every run (riwc 0x1006a680 at 0x1006a873 and N
    // 0x100556f0 read it once, before the loop)
    bool loopStepReread = false;
    // CXString::operator+=(CXString&) of the XStr helpers (script/xstring.cpp xAppend, replaceOnce's appends): W
    // 0x100fd130 strcat (script::xAppendRikwa); null: N 0x100fc8e0, the copy to +0xc + +4
    void (*xAppendCx)(script::XStr& a, const script::XStr& b) = nullptr;

    // risp-core (game_core_risp.cpp): false / null keeps rikn, rikwa,
    // riwc, ric and riu as they are
    // CXTimer::domodal of risp 0x1005b9b0: the walk reads the live list by index (its copy is made and deleted unused;
    // engine/timers.cpp). false: the walk over the copy
    bool timerLiveWalk = false;
    // CWindow::Tick of risp 0x10062160 (window_risp.cpp): riu's frame (tickRiu) with the FPS counter first (once a
    // second sprintf "FPS: %d" to OutputDebugStringA) and CWindow::processMessages 0x10063a90 after the frame byte
    void (*tickFpsCount)(uint32_t now) = nullptr;
    void (*tickProcessMessages)() = nullptr;
    // the mouse of risp's CWindow (window_risp.cpp, input.cpp): OnMouseMove 0x10062390 / OnLButtonDown 0x10062400 /
    // OnLButtonUp 0x10062490 / OnLButtonDblClk 0x10062520 / OnMButton* 0x10062590 / 0x10062600 / OnRButton* 0x10062670 /
    // 0x100626e0 test no window flag (riu's +0x43, the port's mouseEnabled); the button ones call every listener (+0x128,
    // from the last) and read no answer, only OnMouseMove stops at the first true. registerMouseListener 0x10063880
    // appends (no priority, no scan); removeMouseListener 0x100638a0 is CXArray's remove (vt 0x3c)
    bool mouseRisp = false;
    // risp-core2a: CUnit6::startMusic of risp 0x1005e760 (input_risp.cpp unitStartMusicRisp): the scene's
    // getMusicFilename, else a random pick of the unit's MUSIC element FILENAME list unless it is the one at +0xe4; no
    // force and no shouldMusicBeStarted test. null: Engine::unitStartMusic's own
    void (*unitStartMusicFn)(Engine& e, const std::string& sceneMusic) = nullptr;
    // risp's CUnit6::stopMusic 0x1004bc40 is the ICF empty body (ret): CMC_Scene::stopMusic 0x1003ad70 stops nothing
    // (Engine::unitStopMusic)
    bool unitStopMusicEmpty = false;
    // risp's music holder FUN_100465a0 (CWindow::StartMusic's): CSndStream::Volume(this value) before Play when the
    // stream opened. 0: no volume call (the other games)
    int musicStartVolume = 0;
    // risp's CUnit6::initialize 0x1005d360 / done 0x1005d5c0 parts riu's lacks (input_risp.cpp): the dynamic cnv
    // (<unit name>.cnv), the default playlist (<unit name>.pls), +0xe4 from the previous unit; done's sweep of the
    // unit's objects and playables, and StopMusic when no next unit. called by SceneBase::initialize / unload
    void (*unitSceneInit)(Engine& e, SceneBase& s, SceneBase* prev) = nullptr;
    void (*unitSceneDone)(Engine& e, SceneBase& s, SceneBase* next) = nullptr;
    // risp's onInitialUpdate 0x1005d510 before its startMusic: the playables putOnPlayList queued (vt 0x2c each)
    void (*unitInitialUpdate)() = nullptr;
    // the CPlaylist of loadDefaultPlaylist 0x1005dd60 (new 0x90, vt 0x28 load of <unit>.pls): risp-seq2's; null with
    // a .pls present: refused (RiSP-piklib61 ships none)
    bool (*playlistLoadRisp)(Engine& e, const std::string& path) = nullptr;
    // risp's CUnit6::onCanvasRefreshed 0x1005d590 (riu's is empty): the refresh screen's not-initial pass hands it on
    // to the unit's CPlaylist (input_risp.cpp unitCanvasRefreshedRisp)
    void (*unitCanvasRefreshed)() = nullptr;
    // risp's CWindow::QuitOnError 0x10063430: after the box, an object whose CError type is 1 (CError::CError
    // 0x1001a200 sets 1; nothing changes it) deletes the unit container and PostQuitMessage(code): the game ends
    // (window_risp.cpp quitOnErrorRisp sets Engine::quitPosted, Runtime::frame stops)
    bool quitOnErrorPosts = false;
    // risp's CWindow::QuitOnError(CXObject*, CXString) 0x10063430 as its callers reach it (CAnimo::Load 0x10005e30,
    // CImage::Load 0x10023bb0, CPSD::Load 0x1004a110, CTarga::Load 0x10057630): the object's LastError as the code,
    // its CError type (+0x14, always 1) and the name (window_risp.cpp quitOnErrorRisp). null: the other games' paths
    bool (*quitOnError)(Engine& e, int32_t code, int32_t type, const std::string& text) = nullptr;

    // risp-scene (game_scene_risp.cpp): false / null keeps rikn, rikwa,
    // riwc, ric and riu as they are
    // CMElementsLoader::load 0x100426b0: every token CXString::Upper'd (0x10053f50) as it is read, and no DEF line
    bool cnvUpperTokens = false;
    // PIKLib61's line interpreter on top of lineInterp (script/interp_risp.h, the functions the shared code calls): CMC_Behaviour::run 0x1002ab70 runs
    // every line (no BREAK), runLine 0x1002ac90 has no @ lines, resolveParameter 0x1002b4d0 one static form, the
    // names looked up upper-cased, and every runner dispatches by name with equalsIgnoreCase, unknown names going
    // to CMC_Runner::run 0x10037f60 (methodnames_risp.cpp)
    const script::RispInterp* lineInterpRisp = nullptr;
    // CXString::toString(bool) 0x100550d0 (CMC_Bool::toString 0x1002c400, convert(2) 0x1002bfc0): "true" when the
    // byte is 1, else "false" (0x100a2350 / 0x100a2348), lower case
    bool boolStringsLower = false;
    // CStringHashCode(CXString) 0x10055590: the hash the CHashtables of riu's model take % size (the scene's names,
    // container_riu.cpp; an object's behaviours, behaviourpairs_riu.cpp). null: riu's 0x10095ca0, the plain sum
    int (*stringHashCode)(const std::string& key) = nullptr;
    // CXObject::toString 0x10046e20 (vt 0x14 of every script class but the variables'): getClassName (+4) and
    // "\n" (0x100a15c0). CMC_Object's ctors 0x10036d70 / 0x10036ce0 name the class "CMC_Object" (0x100a1ea8) and no
    // subclass names it again (the copy ctor 0x1000d600 copies +4), so every object, GROUP included, gives this
    // text. null keeps the object's name (and GROUP's own)
    const char* objectToString = nullptr;
    // the runner bodies each group answers for risp, asked in this order by runMethodRisp once the name is in the
    // runner's chain (script/methodnames_risp.cpp), before the object's own call: one slot per port group (0 core,
    // 1 scene, 2 animo, 3 seq, 4 text, 5 coll, 6 btn, 7 plug). true: the slot took the call, its answer in out
    bool (*runnerRisp[8])(objects::Object& o, script::Ctx& ctx, const std::string& m, script::Args& a,
                          script::Value& out) = {};
    // risp-scene2b's (the second half of the scene group's wave 2)
    // CMElementsLoader::load 0x10042df0's CTextCoder 0x1005a7c0 over a CFile (fopen "rt", fgets, feof): the lines the
    // loader gets (formats/textcoder_risp.cpp readTextLinesRisp). null: the CTextFileReader coder (readTextLines)
    std::vector<std::string> (*textLinesRisp)(const std::string& data) = nullptr;
    // CMElement::getPropertyDoubleValue 0x10041ad0 -> CMProperty::getDoubleValue 0x10043570, one body with
    // CXString::toDouble: 0.0 whatever the text (script/xstring.h toDoubleRisp). null: atof of the value
    double (*cnvDouble)(const std::string& value) = nullptr;

    // risp-animo (game_animo_risp.cpp): false / null keeps rikn, rikwa,
    // riwc, ric and riu as they are
    // CImage::Load(CFile*) of risp 0x100239f0 on a "PIK" header: w (+4), h (+8), the depth (+0xc) and the alpha size
    // (+0x1c) only; +0x10, +0x14 and +0x18 (the compression) are not read and there is no size test, so +0xc4 stays the
    // ctor's 0, and the pixels are __get_data_size(w, h, depth) bytes from 0x28 with the alpha right after them
    bool imgPikRaw = false;
    // CMC_Animo(CWindow*, CMC_Scene*, CMElement*) of risp 0x100256e0 reads FILENAME, TOCANVAS, VISIBLE, PRIORITY,
    // PRELOAD, FLUSHAFTERPLAYED, MONITORCOLLISION and MONITORCOLLISIONALPHA only: no ASBUTTON, no ONFIRSTFRAME
    bool animoNoButtonProps = false;
    // CMC_Animo::onPlayableTick of risp 0x10025ee0: a named frame raises ONFRAMECHANGEDFRAME^<frame name> (not
    // ONFRAMECHANGED^<frame name>), an unnamed one ONFRAMECHANGEDFRAME^<frame>; then ONFRAMECHANGED^<event>, then
    // ONFRAMECHANGED
    bool animoTickFrameName = false;
    // CMC_Animo::onCollision / onCollisionFinished of risp 0x10026190 / 0x10026330: no handler flag test; both try
    // ONCOLLISIONFINISHED^<event>^<other> first (onCollision too), then <signal>^<other>, then the plain signal
    bool animoCollisionRisp = false;
    // CAnimo::Set(int) of risp 0x1000a600: the frame's size and position (updateWithCurrentFrame) before the
    // notify(2), so ONFRAMECHANGED's handlers see the new frame's; the later dlls notify first
    bool animoSetNotifyLast = false;
    // risp's CMC_Animo is not a CMouseListener (no such vtable, no verifyBehaviour, ~CMC_Animo 0x10025b70 removes no
    // listener): an ANIMO never registers with the window, its mouse signals never come
    bool animoNoMouse = false;
    // CAnimo::PlaySoundFX of risp 0x10006970 (not streamed): a frame sound with ';' is a new CSound4 of one token,
    // rand() % count, on every play (no CRandomizedSound); the sound in +0x284 is stopped without a notify and the
    // frame's plays from 0 (CSound4::Play 0x10051fb0), not from its kept position
    bool animoFrameSoundRisp = false;
    // CGraphicsObject::GetPixel(_channel, CXPoint) of risp 0x10020cc0: an index past the plane's size (+0xac) returns
    // the low byte of the channel argument (its result register is the argument's slot, never set there): 0xff for
    // the alpha channel -1; the later dlls return 0
    bool gfxPixelPastIsChannel = false;
    // risp-animo2: CAnimo6::Redraw of risp 0x1000b120 records no drawn frame (riu's +0x1cc) and risp has no
    // CAnimo::GetPixel: an animo's alpha at a point (getGraphicsAt 0x1004d640, the alpha collision) is the current
    // frame's, which CAnimo::Set 0x1000a600 copied into the animo, not the one the last redraw drew
    bool animoAlphaCurrentFrame = false;
    // CGraphicsObject::mergeAlpha of risp 0x10022350 (objects/image.cpp's mergeAlpha): restoreAlpha 0x100222a0 first,
    // then the region = the point to the point plus the mask's size with no cut and no size test, saved on this
    // object (not the mask), the mask's alpha rows (+0xbc, the mask's width apart) copied in at (t + row) * Width + l
    bool mergeAlphaUnclamped = false;
    // CMC_Animo::getBehavioursList of risp 0x10025c00: ten names, ONINIT to ONCOLLISIONFINISHED (Animo::signalNames)
    bool animoBehavioursRisp = false;
    // CRefreshScreen::getGraphicsAt(x, y, min, max) of risp 0x1004d640 (gfx::graphicsAtRisp): no visibility test,
    // the alpha always read for an object with one; the max test compares with min, and an object the min / max
    // test refuses never moves the loop on (the next call sits after those tests): a hang
    // CAnimo::Load(CXString) of risp 0x10005e30: an open (not in the big file either) or load error goes to
    // CWindow::QuitOnError(window, the name), which in risp posts the quit for every CError (type 1):
    // the call site for risp-core2a's quitOnErrorRisp(engine, code, 1, text) at integration. null: nothing
    void (*animoLoadError)(objects::Animo& an) = nullptr;
    gfx::Drawable* (*canvasGraphicsAt)(const gfx::Canvas&, int x, int y, int minPrio, int maxPrio) = nullptr;

    // risp-seq (game_seq_risp.cpp): false / null keeps rikn, rikwa,
    // riwc, ric and riu as they are
    // risp's sequences, sounds and music are riu's model (seqOps, soundOps, soundObjOps set to risp's tables in
    // game_seq_risp.cpp); these are where PIKLib61 differs from PIKLIB71 there.
    // the music timer callback 0x100506a0 has no loopStarted call: a looping stream wraps with no ONMUSICLOOPED
    bool musicNoLoopSignal = false;
    // CMultimediaSequenceCreator::load 0x10044ec0: names and the ADD parent lower cased, property names and
    // true / false compared as lower case, and the read stops at a line equal to the one before (two blank lines)
    bool seqLoaderRisp = false;
    // CSequencedPlayable play / seek / next (0x1004df50, 0x1004e2a0, 0x1004e390) and CSpeakingAnimation::play
    // 0x10052b30: no accure, the child (or the sound) keeps its own volume, panning and frequency
    bool seqNoAccure = false;
    // CPlayable::getLastPlayedEvent 0x10047b80: gives +0x90 and empties it
    bool seqEventClears = false;
    // CSpeakingAnimation::playOnOf 0x10052460: a talk event is <prefix>_ + anything but "start", "end", "stop" in
    // lower case (the other dlls compare upper case names)
    bool seqTalkLowerCase = false;
    // risp-seq2: CUnit6::loadDefaultPlaylist 0x1005dd60's new CPlaylist(window, unit) 0x10048240
    // (objects/playlist_risp.h; objects::makePlaylistRisp). null: the dll has no CPlaylist
    std::unique_ptr<objects::PlaylistRisp> (*playlistMake)(Engine& eng, objects::PlaylistUnitRisp* unit,
                                                           const std::string& dir) = nullptr;
    // CSequencedPlayable::get(CXString) 0x1004e9b0: the children through CXArray::at 0x10063e30 (index -1 the last
    // child by getRealPosition 0x10063b90, any other outside index null). null: the shared SeqGroup::get
    objects::SeqNode* (*seqGet)(objects::SeqGroup& g, const std::string& n) = nullptr;

    // risp-text (game_text_risp.cpp): false / null keeps rikn, rikwa,
    // riwc, ric and riu as they are
    // CMC_Text::resolveJustify 0x1003ef30: "left", "right", "top", "bottom", "center" through equalsIgnoreCase
    // (0x10054f80), not CXString::equals; anything else center
    int (*resolveJustify)(const std::string& s) = nullptr;
    // CMC_Text::onCollision 0x1003f040 / onCollisionFinished 0x1003f070: only the text itself (+8) is asked, no
    // handler flag; onSignal (CMC_Object vt 0x38) of "onCollision^" / "onCollisionFinished^" (0x100a16d8,
    // 0x100a16e8), the ^ with nothing after it
    void (*textCollision)(objects::Text& t, gfx::Drawable* a, const char* signal) = nullptr;
    // PIKLib61 has no CPath::resolveFileName: a "$", "&" or "?" name is a plain one, CFile::Open 0x1001a3c0 puts
    // GetCurrentDirectoryA + "\" before it (unless [1] is ':')
    bool noResolveFileName = false;
    // risp-text2: ~CMC_EditBox 0x10030100 deletes the CEditBox6 with no removeNotifier and no removeEditBox (the
    // unit keeps the freed box; objects::editBoxDtorRisp). null: the other games' dtor
    void (*editBoxDtor)(objects::EditBox& b) = nullptr;
    // risp-text2: CFile::Read 0x1001a730 / Write 0x1001a770 with no count test (engine::fileReadRisp /
    // fileWriteRisp). null: a count below 1 reads / writes nothing (filemisc.cpp fileRead / fileWrite)
    int32_t (*fileRead)(VfsFile& f, void* buf, int32_t n, size_t cap) = nullptr;
    int32_t (*fileWrite)(VfsFile& f, const void* buf, int32_t n) = nullptr;

    // risp-coll (game_coll_risp.cpp): false / null keeps rikn, rikwa,
    // riwc, ric and riu as they are
    // CMC_Variable::onChange where a game's is its own (risp 0x10040ef0: ONBRUTALCHANGED on every call, no flag test,
    // no NETNOTIFY; objects/variable_risp.cpp). null: the shared onChange
    void (*variableOnChange)(objects::Variable& v, bool changed, bool tail) = nullptr;
    // CMC_Variable::getBehavioursList without ONNETCHANGE (risp 0x10040dc0: ONINIT, ONDONE, ONSIGNAL, ONCHANGED,
    // ONBRUTALCHANGED)
    bool variableNoNetChange = false;
    // CXArchive::operator<<(CXString) with one length byte (risp 0x1000e200: fwrite of strlen & 0xff as one byte, then
    // that many bytes of the text), where the others write four
    bool archiveStringLenByte = false;
    // CResourcesManager::insertAt where a game's is its own (risp 0x1004da30: nothing for an empty name, a CXPair of the
    // lowered name; engine/xvalues_risp.cpp). null: N's entry with a use count of 1
    ResourceEntry* (*resourcesInsertAt)(ResourcesManager& m, const std::string& name, void* resolver, int32_t i) = nullptr;

    // risp-btn (game_btn_risp.cpp): false / null keeps rikn, rikwa,
    // riwc, ric and riu as they are
    // PIKLib61 raises the BUTTON, MOUSE and KEYBOARD signals without the CMC_Object +0x34 flag test
    // (CMC_Button::onControl* 0x1002ce60 .. 0x1002cfe0, CMC_Mouse::onMouseMove 0x10035870 .. onDblClick 0x10035a70,
    // CMC_Keyboard::onKeyDown 0x10034fd0 / onKeyUp 0x100350c0 / onChar 0x100351b0: vt 0x38 straight away)
    bool btnSignalsNoFlag = false;
    // CMC_Button(CWindow*, CMC_Scene*, CMElement*) 0x1002c530: riu's order (createButtonRiu) with no PRIORITY read and
    // no setPriority: the hotspot keeps the CHotSpot ctor's (button_risp.cpp)
    bool buttonCtorNoPriority = false;
    // the button's hotspot (vtable 0x10071418) getPriority 0x10013120: the standard graphic's (+0xa8) canvas
    // priority, else CHotSpot::getPriority 0x1000ad30's 0
    bool buttonPrioFromStd = false;
    // CButton::DisableButVisible 0x10012da0: +0x24 = 0 and CHotSpot::Enable(false) only, no graphic shown or hidden
    bool buttonDisableButVisibleBare = false;
    // CMC_Mouse 0x10035550: CMC_Object("Mouse", 0x64) whatever the element's name; CMC_Keyboard 0x10034a30:
    // CMC_Object("Keyboard", 0x65)
    bool inputObjectsDllNames = false;
    // CMC_Mouse's handlers 0x10035870 .. 0x10035a70: only +0x50 (enable) is tested, no active rect, no signal switch,
    // no latest button; CMC_Keyboard's onKeyDown / onKeyUp test nothing, onChar only +0x51 (button_risp.cpp)
    bool inputHandlersRisp = false;
    // risp-btn2: the IMAGE and CANVAS_OBSERVER runner cases of a game whose own differ (risp: CMC_Image_Runner::run
    // 0x100333a0, CMC_CanvasObserver_Runner::run 0x1002dc80; objects/image_risp.cpp), asked before the shared ones;
    // true when it took the call (the result in out)
    bool (*imageRunner)(objects::Object& o, script::Ctx& ctx, const std::string& m, script::Args& a,
                        script::Value& out) = nullptr;
    bool (*observerRunner)(objects::Object& o, script::Ctx& ctx, const std::string& m,
                           script::Args& a, script::Value& out) = nullptr;
    // CMC_Image of risp (0x100326a0, vtables 0x10071da4 / 0x10071d9c): no mouse handlers, no verifyBehaviour and no
    // ASBUTTON read; the signal list is ONINIT ONDONE ONSIGNAL ONCOLLISION ONCOLLISIONFINISHED (0x10033050)
    bool imageNoMouse = false;
    // CMC_Image::onCollision 0x10033180 / onCollisionFinished 0x10033230: "SIG^other" then the plain SIG with no
    // parameters, both through vt 0x38 with no +0x34 flag test (risp: imageCollisionRisp)
    void (*imageCollisionOwn)(objects::Image& im, const char* sig, gfx::Drawable* a, gfx::Drawable* b) = nullptr;
    // ~CMC_Image of risp 0x10032fe0: removeCollisionsMonitoring 0x1003f0a0 and the screen's operator>> of +0x50, no
    // Visible(0) and no delete (image_risp.cpp)
    void (*imageDtorOwn)(objects::Image& im) = nullptr;
    // CMC_Image of risp 0x100326a0: the CImage keeps the visibility its load left through CRefreshScreen::put, then
    // CImage::setVisibility (vt 0x84 of +0x140, 0x1000ac30) with VISIBLE: show / hide (image_risp.cpp)
    void (*imageInitVisibility)(objects::Image& im, bool visible) = nullptr;
    // the CMC_Image vtable of risp (0x10071da4) has 0x1000ad30 (`return 0`) at clone's slot 0x10
    bool imageCloneNull = false;
    // CMC_CanvasObserver of risp (ctor 0x1002d7e0): its CCanvasObserver vtable has the three slots onInitialUpdate
    // 0x1002da90 / onUpdate 0x1002dac0 / onUpdated 0x1002daf0 (vt 0x38, no flag test), and CRefreshScreen::notify
    // 0x1004c7a0 knows codes 0..2 only: no focus or InitialUpdated signal
    bool observerEventsRisp = false;
    // risp-btn3a: CImageFile::Load 0x100243f0 of risp (tga, bmp, img, psd, ann; no jpg) and CTarga::Load(CXString)
    // 0x10057630's QuitOnError for a file that does not open (objects::setBackgroundFile)
    bool imageFileRisp = false;
    // CImage::Load3 0x10023f80 of risp: the 0x25 byte NVI header and the blocks as read, no CLZWCompression for
    // compression 2 (formats/image.cpp loadNviImg)
    bool nviNoLzw = false;

    // risp-plug (game_plug_risp.cpp): false / null keeps rikn, rikwa,
    // riwc, ric and riu as they are
    // (risp-plug's fields go here)

    // risp-scene2a (game_scene_risp.cpp, engine/scene_risp.cpp):
    // false / null keeps rikn, rikwa, riwc, ric and riu as they are
    // PIKLib61 has no signal flags: CMC_Object::init 0x10036ed0 / done 0x10036f00 send onInit / onDone with no test,
    // CMC_Episode::unload 0x10030ba0 its onDone, CMC_Scene::restart 0x100392c0 its onRestart (and the restart's
    // first sub scene by CXVector::at, null when there is none), CMC_Scene::domodal 0x10039120 ends with onDoModal on
    // itself; CMC_Scene has no onSignal of its own (vt 0x38 is CMC_Object's 0x10037280: no "__NAME__" behaviour) and
    // its find 0x1003aac0 compares with equalsIgnoreCase
    bool sceneSignalsUnflagged = false;
    // CMC_Scene::_goto(scene, scene) 0x1003ac00: this->unload(this->current) (vt 0x58), so the episode hands the
    // scene it unloads itself (CMC_Scene::unload's CUnit6::done gets the scene's own unit: no StopMusic)
    bool gotoUnloadsCurrent = false;
    // CMC_Condition(scene, element) 0x1002ee20: equal .. greaterequal by equalsIgnoreCase, anything else 1 (no
    // INSTANCEOF)
    bool conditionNoInstanceOf = false;
    // CMC_Scene::getGraphicsObject 0x10039300: NAME#FRAME, getObject (the table, then the parents), and only ANIMO
    // (0x7d0: getAnimo, or its getFrame with a frame part) and IMAGE (0x7d8) answer; getGraphicsObjectName 0x100394e0:
    // ANIMO and IMAGE of the table in getElements' slot order, no parent, else "UNKNOWN"
    bool graphicsAnimoImageOnly = false;

    // risp-int2a (game_int2a_risp.cpp): false keeps rikn, rikwa,
    // riwc, ric and riu as they are
    // CAnimo::Load(CFile*) 0x100052b0 compares NVI, NV+, NVP, PAK, PIK and PI2 only (the strings at 0x100a1070 ..
    // 0x100a1090): a "PI3" file is the old layout's type 0, the animo's +0xd4 as it was (formats/ann.cpp parseOld)
    bool annNoPi3 = false;
    // CFrame::SaveHeaderNew 0x10004110 strcpy's the frame's CXObject name (+8) into the header at 0x20 before the
    // dwords go in from 0x10; CAnimo::AddFrame 0x10006550 names the new frame after the source's file name (+0x18)
    bool annSaveHeaderName = false;
    // CSurface::ShowFPS(CXPoint, CDirectDrawSurface*) 0x10056000: "FPS: " and the count, no "   " after it
    bool fpsTextNoPad = false;

    // risp-int2b (game_int2b_risp.cpp, objects/multiimage_risp.cpp):
    // null keeps rikn, rikwa, riwc, ric and riu as they are
    // CMC_Scene::resolveObjects 0x10039d60 / resolve 0x100395c0's MULTIIMAGE (in the BUTTON group): a CMC_Image(window,
    // scene, name, element) 0x10032b30 for each name of "names", or for "from" up to "to" (not included) the element's
    // name with the number, each added to the scene; the MULTIIMAGE itself makes no object
    void (*multiImage)(Engine& e, objects::Container* c, const script::CnvElement& el,
                       std::vector<objects::Object*>& out) = nullptr;

    // rispalisada (set by applyRiuAnimo for riu and risp, the two
    // games whose LOAD reloads the player in place): false keeps rikn, rikwa, riwc and ric as they are (their LOAD
    // makes a fresh CAnimo6, whose position starts at 0 anyway)
    // CAnimo::Load(CXString) (risp 0x10005e30, riu 0x10006040) runs CAnimo::Flush (risp 0x10004ab0 vt 0x40, riu
    // 0x10004cd0 vt 0x44) before the open: the global position 0, image and frame -1, stopped, the CSndStream
    // deleted; and Visible(true) (risp vt 0x3c, riu vt 0x40) once the file opened and loaded
    bool animoLoadFlush = false;

    // rispspeed-60hz: 0 keeps the shown game's passes on the
    // 4 ms grid (kPassMs). the exes go fullscreen unless "window" was given, and there CWindow::Redraw flips once
    // something changed, CSurface::Flip waiting in GetFlipStatus(DDGFS_ISFLIPDONE) for the vblank before it: one
    // CWindow::Tick a refresh while anything moves. n: a shown game's passes on a fixed grid of 1000 / n ms of game
    // time (the picture still shown on every screen refresh)
    uint32_t logicHz = 0;
    // the list class behind CMC_Array +0x48 and CMC_Groupped +0x48 and the body of its functions (objects/
    // collections_block.cpp): rikn / rikwa's ARRAY a CXArray, every game's GROUP a CXVector
    ListKind arrayList = ListKind::CXArrayN;
    ListKind groupList = ListKind::CXVectorKeep;

    // fix4: the address of the dll's CXString vftable, the first dword of a CXString (rikn 0x101917d0, rikwa
    // 0x101917d8, riwc 0x101122c4, ric 0x1010725c, riu 0x100b3264, risp 0x100734d4). CMC_Sequence_Runner::play
    // reads an ARRAY item's value slot as a raw dword: a STRING's slot is its CXString, so this vftable
    uint32_t cxStringVftable = 0;
    // fix4: risp's CMC_Double keeps its double at +0x50, past the +0x4c value slot the other variables use (risp
    // CMC_Double::getValue 0x1002fc10, CMC_Bool::getValue 0x1002c2f0); the other games keep it in the slot
    bool varDoublePastSlot = false;
    // fix4: risp's runners keep the scene they were made with (runner +0x18) and look names up there, not in the
    // calling line's scene: CMC_Button_Runner::run 0x1002d230 (getGraphicsObject), CMC_Groupped_Runner::run 0x10032280
    // and CMC_Rand_Runner::run 0x10037b80 (CMC_Scene::getObject 0x10038c90). false: the call's container
    bool runnersOwnScene = false;
    // fix4: the name CMC_System's ctor gives the object (read): "SYSTEM" in rikn 0x10092880 (0x1019b4fc), rikwa
    // 0x10092d10 (0x1019b554), riwc 0x100aea40 (0x1016bf20), ric 0x100a5ce0 (0x1010ec94), riu 0x10070070
    // (0x100f3588); "System" in risp 0x1003dc60 (0x100a2160)
    const char* systemObjectName = "SYSTEM";
};

extern const GameProfile gameRikn;
extern const GameProfile gameRikwa;
// riwc's row (game_riwc.cpp)
extern const GameProfile gameRiwc;
// the language codes and folders of riwc and ric (7 and 8 entries; game.cpp)
extern const LanguageCode kLanguagesRiwcRic[];
extern const char* const kLanguageFoldersRiwcRic[];
// CMC_Object's table of one CXPair per signal, riwc's and ric's (objects/behaviourpairs_riwc_ric_risp.cpp)
extern const objects::BehaviourPairs behaviourPairsRiwc;
// riu's CMC_Object table (objects/behaviourpairs_riu_risp.cpp)
extern const objects::BehaviourPairs behaviourPairsRiu;
// ric's row (game_ric.cpp): built from the groups' applyRic<Group> (game_<group>_ric.cpp)
extern const GameProfile& gameRic;
const GameProfile& ricRow();
void applyRicCore(GameProfile& g);
// riu's row (game_riu.cpp): built from the groups' applyRiu<Group> (game_<group>_riu.cpp)
extern const GameProfile& gameRiu;
const GameProfile& riuRow();
void applyRiuCore(GameProfile& g);
// risp's row (game_risp.cpp): built from the groups' applyRisp<Group> (game_<group>_risp.cpp)
extern const GameProfile& gameRisp;
const GameProfile& rispRow();
void applyRispCore(GameProfile& g);
void applyRispScene(GameProfile& g);
void applyRispAnimo(GameProfile& g);
void applyRispSeq(GameProfile& g);
void applyRispText(GameProfile& g);
void applyRispColl(GameProfile& g);
void applyRispBtn(GameProfile& g);
void applyRispPlug(GameProfile& g);
void applyRispInt2a(GameProfile& g);
void applyRispInt2b(GameProfile& g);

const GameProfile& game();
// by key, any case; false when there is no such row and the running game stays
bool setGame(const std::string& key);
// the row itself, for the tests of a game that is not built in (riwc's row is linked only into them):
// the row before is returned, to be put back
const GameProfile* swapGame(const GameProfile* g);
// CImage::Load's name test as RiKN has it (game.cpp)
bool imageNameIsImgRikn(const std::string& name);
// the game a data folder holds, by the exe's own ini ("rex5.ini" for RiKWA): the row's key, or ""
std::string gameOfData(const std::string& dataDir);

}
