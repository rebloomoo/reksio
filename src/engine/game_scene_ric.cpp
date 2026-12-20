// the scene group's fields of ric's GameProfile (RiC-Patched/PIKLIB8.dll, read with rea ghidra).
// every field this group answers is set here, also where ric's
// answer is riwc's, so the row does not depend on what it starts from
#include "engine/game.h"
#include "engine/game_scene_ric.h"
#include "engine/game_riwc.h"
#include "script/xstring.h"

namespace bloomoo::engine {

namespace {
// CMC_Scene::getBehavioursList 0x10093c90: a 0x1c-byte array of six names and the null
const std::vector<std::string> kSceneSignalsRic = {"ONINIT", "ONDONE", "ONSIGNAL", "ONDOMODAL", "ONRESTART",
                                                    "ONMUSICLOOPED"};
}

void applyRicScene(GameProfile& g) {
    // CMC_Variable::resolve 0x100ad850 = riwc 0x100b5f50: the first character decides
    g.literalIsNumber = literalIsNumberRiwc;
    // CXString::toString(double) 0x100d4cd0 = riwc 0x100de010 but for its Find('.') call
    g.doubleToString = script::doubleToStringRiwcRic;
    // CMC_Object: the CHashtable of pairs (addBehaviour 0x10085180, removeBehaviour 0x100853e0, onSignal 0x100847c0
    // = riwc's), but onSignal(CXString) 0x100846f0 calls the pair's behaviour without riwc's null test
    g.behaviourPairs = &behaviourPairsRiwc;
    g.signalNullBehaviourCalls = true;  // behaviourpairs_riwc_ric.cpp
    // CMC_RunnerFactory::getRunner 0x100926a0 / initialize 0x10091a80: no GRBUFFER, INTERNET, JOYSTICK or MOVIE
    // runner; CMC_Scene::domodal 0x10095350 = riwc's (no +0x50 list)
    g.noGrBufferInternet = true;
    g.factoryNoJoystickMovie = true;
    // CMC_Behaviour_Entry::run 0x1004e3d0 = riwc 0x10053ee0 (and a "Cannot execute: " OutputDebugString for a null
    // +0x6c, nothing a game sees): getRunner(getType) of a *name target whatever its type
    g.derefFactoryOnly = true;
    // CMC_ObjectsContainer::getGraphicsObjectName 0x10086ec0 = riwc 0x1008ec50
    g.graphicsNameNoCanvasNoParent = true;
    // CMC_Scene::getBehavioursList 0x10093c90: six names; no CMC_Application::getBehavioursList export
    g.sceneOnUpgraded = false;
    g.sceneSignals = &kSceneSignalsRic;
    // CMC_Scene(window, parent, element, type) 0x10092f20: riwc's ctor without DEAMON and VERSION
    g.sceneCtor = nullptr;
    // CMC_Scene::unload 0x10095390 = riwc 0x1009d620: no onSubSceneDone, no saveStats (no export)
    g.noSubSceneDone = true;
    g.noSceneStats = true;
    // CMC_Scene::initialize 0x10094ea0 = riwc 0x1009d080 after loadCnv: RANDOM, SYSTEM, CNVLOADER
    g.sceneAfterCnv = sceneAfterCnvRiwc;
    // CMC_Scene::_goto(next, prev) 0x10095840 = rikn / rikwa's (no NETSERVER step)
    g.afterGoto = nullptr;
    // CMC_Application(window, parser, element, cmdline) 0x1003e9b0 = riwc 0x10043c80 but for the ADPCM initialize
    g.applicationEpisodesOnly = true;
    g.applicationInit = applicationInitRic;
    g.applicationDomodal = applicationDomodalRic;
    // CMC_Episode(window, parser, element) 0x100689f0 = riwc 0x1006dcf0: the cnv loaded at the end of the ctor
    g.episodeParsed = episodeParsedRiwc;
    g.episodeInit = episodeInitRic;
    // CMC_StructureParser::load 0x100a5240 = riwc 0x100adf80 without the getUpdateIfc / createUpdates step
    g.parserNoDemoRename = true;
    g.parserAfterElement = nullptr;
    // CMC_Scene::monitorCollisions 0x10095bc0, CMC_Application_Runner::runEnv 0x100409d0
    g.monitorFlagAlwaysSet = true;
    g.runEnvNoSceneCheck = true;
    // every prepareMthHashSet (script/methodids_ric.cpp)
    g.runnerLacks = runnerLacksRic;
}

}
