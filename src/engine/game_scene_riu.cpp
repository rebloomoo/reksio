// the scene group's fields of riu's GameProfile (RiU-piklib71/PIKLIB71.dll, read with rea ghidra)
#include "engine/game.h"
#include "engine/game_riwc.h"
#include "engine/game_scene_riu.h"
#include "objects/collections.h"
#include "script/xstring.h"

namespace bloomoo::engine {

namespace {
// CMC_Scene::getBehavioursList 0x10063ce0: six names (ric's 0x10093c90 has the same); no CMC_Application list
const std::vector<std::string> kSceneSignalsRiu = {"ONINIT", "ONDONE", "ONSIGNAL", "ONDOMODAL", "ONRESTART",
                                                   "ONMUSICLOOPED"};
}

namespace {
// CMC_Scene::resolve 0x10065600 / resolveObjects 0x10065eb0: the operator== chain's names (0x100f3278 .. 0x100f3400).
// MULTIIMAGE (0x100f3400) is tested and makes nothing, and every other name goes to resolveEx (vt 0x68, the DLLS
// modules): no STRUCT, DATABASE, CLASS, MULTIARRAY, VIRTUALGRAPHICSOBJECT, DIALOG, CANVAS, PATTERN, SCROLL, FIFO,
// LIFO, GRBUFFER, INTERNET, MOVIE, INERTIA, JOYSTICK or WORLD; a cnv's RAND, CNVLOADER or MUSIC makes nothing either
bool typeKnownRiu(const std::string& t) {
    static const char* const kTypes[] = {"BEHAVIOUR", "BOOL", "DOUBLE", "INTEGER", "STRING", "CONDITION",
                                         "COMPLEXCONDITION", "EXPRESSION", "ARRAY", "IMAGE", "ANIMO", "FONT",
                                         "SOUND", "VECTOR", "MOUSE", "KEYBOARD", "TIMER", "BUTTON", "SEQUENCE",
                                         "CANVAS_OBSERVER", "GROUP", "TEXT", "FILTER", "STATICFILTER", "EDITBOX",
                                         "PATH"};
    for (const char* k : kTypes)
        if (t == k) return true;
    return false;
}
}

void applyRiuScene(GameProfile& g) {
    applyRiuSceneRunners(g);
    // CMC_Behaviour 0x1003db00 / run 0x1003e4c0 / runLine 0x1003e6d0, CMC_Behaviour_Runner 0x10040710, the dummy
    // runner 0x10049380, CMC_Condition::valid 0x10047570 / 0x100477b0, CMC_ComplexCondition::valid 0x10046820,
    // CMC_BasicCondition 0x1003c9f0, CMC_Expression 0x1004cce0 / calculate 0x1004d330, CMC_Variable::resolve
    // 0x100775a0, CMC_Scene::getObject 0x100644c0
    g.lineInterp = true;
    g.paramRead = 1;
    // CMElementsLoader::load 0x1007ec30 (getLine 0x1007e8c0 is the shared loaderLine)
    g.cnvSpaceDelimits = true;
    // CXString::toString(double) 0x100952b0: two decimals, no "0." before a fraction
    g.doubleToString = script::doubleToStringRiu;
    // CMC_Object +0x24 is a CHashtable of one CXPair(behaviour +0x18, params +0x1c) per signal: getBehaviour
    // 0x1005f5d0, and onSignal(CXString) 0x1005eb60 runs the pair's behaviour (this, params, 1) with no null test,
    // as ric's 0x100846f0. PIKLIB71's CHashtable (open addressing, put never looks for the key) and clone's
    // pairing of slot order keys with put order values: objects/behaviourpairs_riu_risp.cpp
    g.behaviourPairs = &behaviourPairsRiu;
    // CMC_CanvasObserver::getBehavioursList 0x10044490
    g.canvasObserverSixSignals = true;
    // CMC_Scene(window, parent, element, type) 0x100630a0: VERSION into a new 0x18-byte object at +0x74
    // (0x100a18e0): three dwords 0, a CStringTokenizer on "." (0x100f2144) and up to three tokens, each
    // hasMoreTokens (vt 0x20) / nextToken (vt 0x24) / toNumber, into +0xc, +0x10, +0x14: riwc's
    g.sceneCtor = sceneCtorRiwc;
    g.signalNullBehaviourCalls = true;
    // every prepareMthHashSet of the group's runners (script/methodids_riu.cpp); core's riu row asks the other
    // groups' lists as well
    g.runnerLacks = runnerLacksRiuScene;
    // CMC_Scene::getBehavioursList 0x10063ce0, the application's too (no export of its own)
    g.sceneOnUpgraded = false;
    g.sceneSignals = &kSceneSignalsRiu;
    // wave 2 (engine/scene_riu_risp.cpp): the scene's table made and filled by its initialize 0x10064710, emptied by its
    // unload 0x10064d90; the parser's ctors put no scene in an episode's or the application's table
    g.sceneTablesAtInit = true;
    g.sceneInit = sceneInitRiu;
    g.sceneUnload = sceneUnloadRiu;
    g.episodeInit = episodeInitRiu;
    g.applicationInit = applicationInitRiu;
    g.applicationDomodal = applicationDomodalRiu;
    // CMC_Episode(window, parser, element) 0x1004b740 loads its cnv at the end, as riwc's 0x1006dcf0
    g.episodeParsed = episodeParsedRiwc;
    // CMC_Application(window, parser, element, cmdline) 0x10034910 reads EPISODES and STARTWITH only (no SCENES, no
    // BLOOMOO_VERSION)
    g.applicationEpisodesOnly = true;
    // CMC_Scene::unload 0x10064d90: no onSubSceneDone, no saveStats; PIKLIB71's CMC_Scene (0xe4) has no +0x134
    g.noSubSceneDone = true;
    g.noSceneStats = true;
    // CMC_Scene::domodal 0x10064d50: the pending _goto (vt 0x98), then the current scene's domodal; no +0x50 list
    g.noGrBufferInternet = true;
    // CMC_Episode::next 0x1004bd20 by CMC_Scene::getId 0x10066f50 (0 when absent)
    g.sceneIdMissingZero = true;
    // CMC_Scene_Runner::runClones 0x10068610: no "temp" behaviour
    g.runClonesNoTemp = true;
    // CMC_Runner::msgBox 0x10062150
    g.runnerMsgBox = true;
    // resolve / resolveObjects: the riu switch's types; MOUSE, KEYBOARD and CANVAS_OBSERVER made new every time
    // (no reuse of one up the chain), the made element removed from the copy (vt 0x38)
    g.typeKnown = typeKnownRiu;
    g.inputObjectsAlwaysNew = true;
    // CMC_CNVLoader_Runner::run 0x10045dd0: load 0x100459f0 / release 0x10045c20 in the loader's own scene (+0x30)
    g.cnvLoaderOwnScene = true;
    g.cnvLoaderLoad = objects::cnvLoaderLoadRiu;
    g.cnvLoaderRelease = objects::cnvLoaderReleaseRiu;
    // CMC_Scene::getGraphicsObject 0x10065100: NAME#FRAME; TEXT, CANVAS_OBSERVER (window +0x68), ANIMO (getFrame
    // with a frame part), IMAGE. getGraphicsObjectName 0x100654d0: ANIMO, TEXT, IMAGE of the table, no parent, else
    // "UNKNOWN" (0x100f33f8), riwc's shape
    g.graphicsFrameSep = '#';
    g.graphicsNameNoCanvasNoParent = true;
    // CMC_Scene::createObject 0x10067390
    g.createObjectButtonOnly = true;
    // CMC_Scene_Runner::removeClones 0x100696d0, setMusicPan 0x100699a0
    g.removeClonesRiu = true;
}

}
