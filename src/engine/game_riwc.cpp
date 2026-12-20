#include "engine/game.h"
#include "engine/game_riwc.h"
#include "crt/msvcrt_xp.h"
#include "engine/runners_riwc_ric.h"
#include "gfx/surface.h"
#include "engine/rvecstatics.h"
#include "engine/anim.h"
#include "objects/savescale_riwc_ric.h"
#include "engine/collision.h"
#include "engine/timers.h"
#include "engine/scene.h"
#include "engine/dllmisc.h"

#include "objects/animo.h"
#include "objects/behaviour.h"
#include "objects/button.h"
#include "objects/collections.h"
#include "objects/database.h"
#include "objects/misc.h"
#include "objects/container.h"
#include "objects/variable.h"
#include "objects/archive_riwc.h"
#include "formats/ann_riwc.h"
#include "script/value.h"

#include <cmath>
#include <cstdlib>

namespace bloomoo::gfx {
uint16_t blendAlpha16Riwc(uint16_t d, uint16_t s, uint8_t a);
void blitRiwc(Surface& dst, const formats::Bitmap& src, int dx, int dy, uint8_t opacity, const Rect* clip);
}
namespace bloomoo::objects {
int cxAppendAtRikn(const CxBuf& acc);
void registerWorldDll(engine::Engine& eng);
void loadModulesWorldDll(engine::SceneBase& s);
}

namespace bloomoo::engine {

void soundPauseRikn(SoundPlayer& p);
void collisionTickRiwc(CollisionInspector& ci);

// the runners whose riwc handlers differ (game_riwc.h): by the object's class
static bool runnerOverrideRiwc(objects::Object& o, script::Ctx& ctx, const std::string& m, script::Args& a,
                               script::Value& out) {
    if (auto* v = dynamic_cast<objects::Variable*>(&o)) return variableCallRiwc(*v, m, a, out);
    if (auto* arr = dynamic_cast<objects::Array*>(&o)) return arrayCallRiwc(*arr, m, a, out);
    // ANIMO: isPlaying / setOpacity are shared with ric (animoIsPlayingByName, animoOpacityNoMod)
    if (dynamic_cast<objects::Animo*>(&o)) return false;
    if (auto* t = dynamic_cast<objects::Text*>(&o)) return textCallRiwc(*t, m, a, out);
    if (auto* mo = dynamic_cast<objects::Mouse*>(&o)) return mouseCallRiwc(*mo, m, a, out);
    if (auto* b = dynamic_cast<objects::Button*>(&o)) return buttonCallRiwc(*b, ctx, m, a, out);
    if (auto* app = dynamic_cast<Application*>(&o)) return applicationCallRiwc(*app, m, a, out);
    return false;
}



// riwc: RiWC-Patched/BlooMooDLL.dll, the vc6 build of 2004 (sha256 c157a2b2..), with Wehikul.exe, World.dll,
// Sekai.dll and sndDLL.dll. what is filled in here was compared with the dll. the hooks
// left null are rikn's behaviour or unreachable in riwc: folderLocation, productPath, rootPath (riwc's SYSTEM runner lacks the names), cxStringVtable / cxStringVtableText
// (CMC_Expression::resolveOp unreachable, no CXVersion in riwc's CMC_Application)
// the car is driven by holding up (SAMOCHODZIK.cnv's BEH_ELAPSE reads ISKEYDOWN of UP, DOWN, LEFT and RIGHT, no
// space): the action button is up there
static int touchActionKeyRiwc(const std::string& scene) { return scene == "SAMOCHODZIK" ? 0xc8 : 0; }
// the labyrinths read their arrows through ARRAYKEYBOARD^GET(0..3) (LABIRYNTY.cnv, filled with DOWN, UP, RIGHT, LEFT in
// BFITMP208 / 237 / 238), which keyuse.cpp cannot follow: the stick
static const char* touchKeysShownRiwc(const std::string& scene) { return scene == "LABIRYNTY" ? "UP,DOWN,LEFT,RIGHT" : nullptr; }
// and its player keys: KEYBOARD:ONKEYDOWN^2 (LABIRYNTY.cnv:1151) picks the second player only while VARLEVEL < 4
static const char* touchDigitsIdleRiwc(const objects::Container& scene) {
    if (scene.name() != "LABIRYNTY") return nullptr;
    auto* v = dynamic_cast<objects::Variable*>(scene.getVariable("VARLEVEL"));
    return v && v->value().toInt() >= 4 ? "2" : nullptr;
}

const GameProfile gameRiwc = {
    .key = "riwc",
    // the dll imports MSVCRT.dll, windows xp's (src/crt)
    .crt = &crtMsvcrtXp,
    .touchActionKey = touchActionKeyRiwc,
    .touchKeysShown = touchKeysShownRiwc,
    .touchDigitsIdle = touchDigitsIdleRiwc,
    // __copy_alpha16 0x1002ab60 (unreachable in riwc); the blit is not compared yet
    .blendAlpha16 = gfx::blendAlpha16Riwc,
    // what CGraphicsObject::redraw 0x1002f230 copies with: __copy_bpp15_16, __copy_alpha16, copyToCanvas
    // 0x1002a350, __copy_blend16 / __copy_alpha_blend16 (gfx/surface.cpp)
    .blit = gfx::blitRiwc,
    // CImage::Load(CXString, bool) 0x10034830: CXString::endsWith(".IMG") 0x100dde30, as RiKN
    .imageNameIsImg = imageNameIsImgRikn,
    // CAnimo::SetEventFrame 0x100074e0: dx, dy once, as RiKN
    .frameOffset = objects::frameOffsetRikn,
    // the save handlers 0x1005c500 / 0x1005eb00: the scales as doubles into Scale 0x10030520
    .canvasSaveScaleDbl = objects::canvasSaveScaleRiwc,
    .observerSaveScaleDbl = objects::observerSaveScaleRiwc,
    // CXTimer::pause 0x100e4ff0, resume 0x100e5030, domodal 0x100e4ee0 (due at start + elapse, start rebased to
    // now after each firing), reset 0x100e4ec0 (the start only)
    .timerPause = timerPauseRiwc,
    .timerResume = timerResumeRiwc,
    .timerRebase = true,
    // CCollisionInspector::tick 0x10017d00 (unreachable in riwc)
    .collisionTick = collisionTickRiwc,
    // CSound4::pause 0x100d98b0: as RiKN, no buffer test
    .soundPause = soundPauseRikn,
    // CKeyboard::tick 0x10035fb0 / flushSignals 0x100362c0 (from CWindow::Tick 0x100e9ae0): KeyboardRiwc
    .keyboardTick = keyboardTickRiwc,
    .keyboardFlush = keyboardFlushRiwc,
    // CMC_Database_Runner::add 0x10064d90: rikn's 0x10051220 instruction for instruction (getParameterString of
    // argument 0, its name, getObject, CMC_Database::add); no riwc script calls ADD
    .databaseAddName = objects::parameterStringName,
    // CXString::operator+=(CXString&) 0x100dbcc0: at buffer + len, as RiKN
    .cxAppendAt = objects::cxAppendAtRikn,
    // CWindow::Tick 0x100e9ae0: nothing of the tick while +0xac is not 1
    .tickOnlyWhenActive = true,
    // CLanguageOSVer ctor 0x10037570, setLanguageFolder 0x10037c90, getSubFolder 0x100377f0
    .languages = kLanguagesRiwcRic,
    .languageCount = 7,
    .languageFolders = kLanguageFoldersRiwcRic,
    .languageFolderCount = 8,
    // World.dll's WORLD, made by CMC_Scene::resolveEx 0x1009e7f0 through the module (objects/world_riwc_ric.cpp)
    .registerPlugins = objects::registerWorldDll,
    .runnerOverride = runnerOverrideRiwc,
    .runnerLacks = runnerLacksRiwc,
    .applicationInit = applicationInitRiwc,
    .episodeInit = episodeInitRiwc,
    .episodeParsed = episodeParsedRiwc,
    .sceneAfterCnv = sceneAfterCnvRiwc,
    // no CMC_Scene::saveStats export or body in the dll; CMC_Scene::initialize 0x1009d080 keeps no +0x134
    .noSceneStats = true,
    // CMC_CNVLoader_Runner::load 0x100616e0: getParameterString, load (vt 0x90), flush; no setScene
    .cnvLoaderOwnScene = true,
    // CMC_Double::convert 0x100674c0: _ftol, no CMC_Double::round in the dll
    .doubleToInt = doubleToIntRiwc,
    // CMC_Double 0x10067800 / 0x100674c0 / 0x10067680: a NaN tests as equal (game.h)
    .doubleC3Only = true,
    // CMC_Variable::resolve 0x100b5f50: '-' or a digit first makes a number
    .literalIsNumber = literalIsNumberRiwc,
    // CMC_Database::select 0x10064840: no bounds, no null test
    .databaseSelect = databaseSelectRiwc,
    // CMC_Object 0x1008ce40 / 0x1008d0a0 / 0x1008c3b0 / 0x1008c480 / 0x1008c6d0 / 0x1008d640: one CXPair per signal
    .behaviourPairs = &behaviourPairsRiwc,
    // CMC_Scene::unload 0x1009d620 starts at CMC_Mouse::reset(true): no onSubSceneDone (vt 0xac), no saveStats
    .noSubSceneDone = true,
    // CMC_Scene::getBehavioursList 0x1009be10 (ONUPGRADED); no CMC_Application::getBehavioursList
    .sceneOnUpgraded = true,
    .sceneCtor = sceneCtorRiwc,
    .afterGoto = afterGotoRiwc,
    // CMC_Application ctor 0x10043c80: EPISODES only, no BLOOMOO_VERSION
    .applicationEpisodesOnly = true,
    .applicationDomodal = applicationDomodalRiwc,
    // CMC_Behaviour_Entry::run 0x10053ee0: getRunner(getType) for a *name target of any type
    .derefFactoryOnly = true,
    // resolve 0x1008ee40, resolveObjects 0x1008fcf0, CMC_RunnerFactory 0x1009a630 / 0x10099970, CMC_Scene::domodal
    // 0x1009d5e0
    .noGrBufferInternet = true,
    // resolveObjects 0x1008fcf0: no getObject before MOUSE, KEYBOARD, CANVAS_OBSERVER
    .inputObjectsAlwaysNew = true,
    // getGraphicsObjectName 0x1008ec50
    .graphicsNameNoCanvasNoParent = true,
    // CMC_CanvasObserver::getGraphicsAt 0x1005e230: getGraphicsObjectName of this + 0x3c
    .graphicsAtOwnContainer = true,
    // CSoundCodec::init_codecs 0x100d9990 / done_codecs 0x100d9a60 (soundcodec_riwc.cpp)
    .codecsInit = initCodecsRiwc,
    .codecsDone = doneCodecsRiwc,
    // CSoundCodec_ADPCM::initialize WC 0x100d9c10 / done 0x100d9c90 on sndDLL.dll's loader (snddll_riwc.cpp)
    .adpcmInitialize = adpcmInitializeRiwc,
    .adpcmHost = sndDllHostRiwc,
    // Wehikul.exe's WinMain 0x402540 (startup_riwc.cpp)
    .exeStartup = exeStartupRiwc,
    // preinitializeApplication 0x1000dba0: findCD(+0x2c) first, always
    .findCdAlways = true,
    // CMC_Scene::resolveDLLs 0x1009e610: World.dll (and Sekai.dll under it) for DLLS=WORLD
    .loadModules = objects::loadModulesWorldDll,
    .commandLine = commandLineRiwc,
    .doubleToString = script::doubleToStringRiwcRic,
    // CXArray::insertAt 0x100eb020: the shift from arr[cap], the grow loop against i as a float
    .xarrayInsertAt = xarrayInsertAtRiwc,
    // the gfx family (gfx rows)
    .animTick = animTickRiwc,
    .pixelSizeAlways2 = true,
    .colorConvert = colorConvertRiwc,
    .colorGetInBPP = colorGetInBPPRiwc,
    .frameOpacityOnlyWhenUnset = true,
    .animoIsAtAbsolute = true,
    .animoReleaseFalse = true,
    .imageFileTgaBmp = true,
    .targaLoad = formats::targaLoadRiwc,
    .textNoNbsp = true,
    .textNoHypertext = true,
    .fontClipThroughRedraw = true,
    .textRedraw = textRedrawRiwc,
    .fontRedraw = fontRedrawRiwc,
    .buttonSetNoAlpha = true,
    .mouseNoActiveRect = true,
    .mouseListenerDuplicates = true,
    .noSecondaryDisplay = true,
    .noInitialUpdated = true,
    .patternAddNoNullCheck = true,
    .isNearNanTrue = true,
    .testHitAlwaysAlpha = true,
    .buttonNoCtorSyn = true,
    .editBoxOneLine = true,
    .joystickSingleton = true,
    // CXArchive >> double 0x100111e0 (fmul 0.001) / << double 0x10011370 (fmul 1000.0, _ftol)
    .archiveDoubleIn = objects::archiveDoubleInRiwc,
    .archiveDoubleOut = objects::archiveDoubleOutRiwc,
    // CAnimo::Load3 0x1000a980 / Save3 0x1000b500: the frame record's +4 block as a counted block, saved as a string
    .annLoadExtra = formats::annLoadExtraRiwc,
    .annSaveExtra = formats::annSaveExtraRiwc,
    // CDXMouse::tick 0x1001d5e0: no updateSignal, a new {1, pt} per X or Y record
    .mouseMoveEachRecord = true,
    .editBoxDtorKeepsBox = true,
    .imageSlideComps = imageSlideCompsRiwc,
    .joystickPosition = joystickPositionRiwc,
    .multiArrayStrideSecond = true,
    .scrollInvalidateAppends = true,
    .parserNoDemoRename = true,
    .parserAfterElement = parserAfterElementRiwc,
    // riwcsweep4
    .seqCreatorFlagUnset = true,
    .bkgMode3Single = true,
    .fontFindNoRemap = true,
    .fontKerningOneFrame = true,
    .mouseListenersUngated = true,
    // CXRandom::random_vector 0x100cf0b0: the 10000 test, but its buffer 0x10330a20 holds 1000 ints (the next xref
    // 0x103319c0) and .data ends at 0x10331a88: slot (0x10332000 - 0x10330a20) / 4 = 1400 is the first word of the
    // read-only .reloc (list_segments). the statics between: engine/rvecstatics.h
    .randomVectorBuffer = 1000,
    .randomVectorFaultAt = 1400,
    .randomVectorSlots = rvec::kRvecSlotsRiwc,
    .animoIsPlayingByName = true,
    .animoOpacityNoMod = true,
    // CMC_Timer::set 0x100b54a0: the argument into the tick counter +0x54 (enable 0x100b5410 clears it, onTimer
    // 0x100b52b0 counts it at the notificator's +0xc), the limit +0x58 kept
    .timerSetWritesTicks = true,
    // softedge: the refresh regions in strict mode (gfx/refreshregion_riwc_ric_riu_risp.cpp, model 3): __redraw
    // 0x100d2380, the region add 0x100d0aa0 (riu's split), Invalidate() 0x1002fbd0 (slot 0x104)
    .refreshRegions = 3,
    .regionMergeAlphaAtPos = true,
    // Wehikul.exe's window procedure 0x402380: WM_ACTIVATEAPP (0x1c) -> OnActivateApp(wParam != 0) (vt 0x38), then
    // CWindow::Invalidate(NULL) (0x407f20) while +0xac is 1 (0x402455..0x402472)
    .regionActivateInvalidates = true,
    // port-riwc, port-riwc-2, port-riwc-3: STATICFILTER, FILTER and the dummy runner, the kernels ric's dll shares
    .staticFilterKeysRiwcRic = true,
    .staticRotate = gfx::rotateFilterRiwcRic,
    .staticWavesFsin = true,
    .staticFilterNoBackupTest = true,
    .filterFtol = riwc::crt::ftol,
    .filterSinCos = fsinFcos,
    .dynFilterRiwcRic = true,
    .builtinNoFor = true,
    // dllfix: @LOOP 0x1006a680's put-back of an old _I_ (ric's code; its step is read once, as N's)
    .loopPutBackRiwcRic = true,
    // port-riwc-3
    .vgoTestHitRiwcRic = true,
    .netClientNoSleep = true,
    // CWindow::Redraw 0x100ea1d0: CSurface::Flip 0x100e07c0 (GetFlipStatus wait, Flip DDFLIP_WAIT), Wehikul.exe
    // fullscreen unless isWindowMode
    .logicHz = 60,
    // CMC_Array's list: a CXArray (ctor 0x100476b0 -> CXArray::CXArray 0x100eaf30), its insertAt 0x100eb020
    .arrayList = ListKind::CXArrayWC,
    // CMC_Groupped's: a CXVector (ctor 0x10074990), removeAll 0x100eb0c0 the count only
    .groupList = ListKind::CXVectorKeep,
    .cxStringVftable = 0x101122c4,
};

}
