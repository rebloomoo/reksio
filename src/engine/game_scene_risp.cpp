// risp-scene's fields of risp's row: what PIKLib61.dll (RiSP-piklib61) does in the files risp-scene owns, read with rea
// ghidra against the twins. risp-core left this file empty for
// risp-scene to fill
#include "engine/game.h"
#include "engine/game_riwc.h"
#include "engine/game_scene_riu.h"
#include "engine/scene_risp.h"
#include "script/interp_risp.h"
#include "script/xstring.h"

namespace bloomoo::objects {
int stringHashCodeRisp(const std::string& key);
extern const BehaviourPairs behaviourPairsRisp;
}

namespace bloomoo::engine {

namespace {
// CMC_Scene::getBehavioursList 0x10038810: five names; CMC_Episode's and CMC_Application's vtables have the same
// slot (vt 0x2c)
const std::vector<std::string> kSceneSignalsRisp = {"ONINIT", "ONDONE", "ONSIGNAL", "ONDOMODAL", "ONRESTART"};

// CMC_Scene::resolveObjects 0x10039d60 (resolve 0x100395c0 has the same chain): the operator== tests of each pass
// over what is left of the elements. MULTIIMAGE makes CMC_Images (NAMES, or FROM..TO), which no RiSP script uses
// and the port has no type for; anything else (a cnv's MUSIC, the CANVASOBSERVER spelling) is left for
// CUnit6::resolveObjects 0x1005def0, whose IMAGE / ANIMO / SOUND / FONT / BUTTON / SWITCHBUTTON / TEXT / MTEXT /
// SEQUENCE / SIMPLEFONT / FONTSCOLLECTION tests none of those leftovers meet: they make nothing
bool typeKnownRisp(const std::string& t) {
    static const char* const kTypes[] = {"BEHAVIOUR", "BOOL",     "DOUBLE",          "INTEGER", "STRING",
                                         "CONDITION", "COMPLEXCONDITION", "EXPRESSION", "ARRAY",   "IMAGE",
                                         "ANIMO",     "FONT",     "SOUND",           "MOUSE",   "KEYBOARD",
                                         "TIMER",     "BUTTON",   "SEQUENCE",        "CANVAS_OBSERVER",
                                         "GROUP",     "TEXT",     "EDITBOX",         "MULTIIMAGE"};
    for (const char* k : kTypes)
        if (t == k) return true;
    return false;
}
}

// risp-scene2a: CMC_Scene, CMC_Episode and CMC_Application (engine/scene_risp.cpp and the shared steps)
void applyRispScene2a(GameProfile& g) {
    // the tables at initialize (riu's model), no signal flags, _goto unloading with the current scene
    g.sceneTablesAtInit = true;
    g.sceneSignalsUnflagged = true;
    g.gotoUnloadsCurrent = true;
    g.sceneInit = sceneInitRisp;
    g.sceneUnload = sceneUnloadRisp;
    // CMC_Episode::initialize 0x10030aa0: addObject of the parent, onInit, _goto(+0x1b4, null) and true, else +0x164
    // = 0 and false: riu's 0x1004bcd0
    g.episodeInit = episodeInitRiu;
    g.applicationInit = applicationInitRisp;
    // CMC_Application has no domodal of its own (vt 0x44 is CMC_Scene::domodal 0x10039120) and no flushTrash
    g.applicationDomodal = applicationDomodalRiu;
    // CMC_Episode(window, parser, element) 0x10030710: SCENES parented and added to +0x154, STARTWITH (else the first
    // scene), the runner, the table and the vector, then CMC_Scene::loadCnv at the end, as riwc's
    g.episodeParsed = episodeParsedRiwc;
    // CMC_Application(window, parser, element, cmdline) 0x10028ba0: EPISODES and STARTWITH
    g.applicationEpisodesOnly = true;
    // CMC_Scene::unload 0x10039170: no onSubSceneDone, no saveStats; domodal 0x10039120 has no +0x50 list
    g.noSubSceneDone = true;
    g.noSceneStats = true;
    g.noGrBufferInternet = true;
    // CMC_Episode::next 0x10030ae0 / prev 0x10030b20 by CMC_Scene::getId 0x1003ac40 (0 when absent)
    g.sceneIdMissingZero = true;
    g.sceneOnUpgraded = false;
    g.sceneSignals = &kSceneSignalsRisp;
    // resolveObjects 0x10039d60: MOUSE, KEYBOARD and CANVAS_OBSERVER (FUN_1002d7e0) made new every time
    g.typeKnown = typeKnownRisp;
    g.inputObjectsAlwaysNew = true;
    g.conditionNoInstanceOf = true;
    // CMC_Scene::getGraphicsObject 0x10039300 / getGraphicsObjectName 0x100394e0 (and getPlayingSeq 0x1003ae60's
    // slot order)
    g.graphicsFrameSep = '#';
    g.graphicsAnimoImageOnly = true;
    // CMC_Scene(window, parent, element, type) 0x10038230: VERSION into a CVersionizer (FUN_10060640, 0x24 bytes,
    // at +0xe8): three dwords 0, a CStringTokenizer on "." and up to three tokens' toNumber, riwc's
    g.sceneCtor = sceneCtorRiwc;
}
void applyRispScene2b(GameProfile& g);

void applyRispScene(GameProfile& g) {
    // a behaviour's code is kept as text lines and each line is parsed when it runs: CMC_Behaviour(scene, element)
    // 0x1002a500 cuts the code with CStringTokenizer(";") into +0x70, run 0x1002ab70 hands each to the static
    // runLine 0x1002ac90 (riu's model, script/interp_riu_risp.h), with PIKLib61's own interpreter on top
    // (script/interp_risp.h): no BREAK, no @ lines, the names upper-cased, the runners by name
    g.lineInterp = true;
    g.paramRead = 2;
    g.lineInterpRisp = &script::kRispInterp;
    // CMElementsLoader::load 0x100426b0: CStringTokenizer(line, " :=\n") (0x100a23ec), each token Upper'd, no DEF
    g.cnvSpaceDelimits = true;
    g.cnvUpperTokens = true;
    // CXString::toString(double) 0x10055140: _fcvt(v, 2)'s digits as they come
    g.doubleToString = script::doubleToStringRisp;
    // CXString::toString(bool) 0x100550d0
    g.boolStringsLower = true;
    // CStringHashCode(CXString) 0x10055590
    g.stringHashCode = objects::stringHashCodeRisp;
    // CMC_Object +0x3c: the CHashtable (0x65 slots, made by the first addBehaviour 0x10037730) of one CXPair per
    // signal; getBehaviour 0x10037850 looks the Upper'd name up, onSignal 0x10037280 runs the pair's behaviour (vt
    // 0x3c: this, the pair's params +0x3c, true) with no null test. addBehaviour puts a pair only when getBehaviour
    // finds none (the first of two same signals wins); riu's table (put with no look for the key, get stopping at
    // the first match) answers the same first pair. the scene's table: CMC_Scene::initialize 0x10038d70, 0x2711 slots
    g.behaviourPairs = &objects::behaviourPairsRisp;
    // CXObject::toString 0x10046e20: "CMC_Object" + "\n"
    g.objectToString = "CMC_Object\n";
    applyRispScene2a(g);
    // the second half (game_scene2b_risp.cpp)
    applyRispScene2b(g);
}

}
