// risp's runner method names (PIKLib61.dll, read with rea ghidra on the p6 server): each CMC_X_Runner::run(CXString,
// CXVector*) is an if / else chain of CXString::equalsIgnoreCase against these literals, in this order (the literals
// are lower / camel case in the dll, "show", "setPosition": equalsIgnoreCase upper-cases both sides, so they are
// kept here upper-cased). the runner each class's ctor makes (CMC_Object +0x44) decides the chain: the variables'
// (INTEGER, STRING, BOOL, DOUBLE, EXPRESSION: CMC_Variable 0x10040b80), the conditions' (CONDITION, and
// COMPLEXCONDITION through CMC_BasicCondition 0x10029e60), and one per other class. CMC_Condition_Runner (0x1002f2a0,
// no compare, no tail) is made by no ctor.
#include "script/interp_risp.h"

#include "objects/object.h"

namespace bloomoo::script {

using namespace objects;

namespace {
using Names = std::vector<std::string>;
// CMC_Animo_Runner::run 0x100266e0
const Names kAnimo = {"SHOW", "HIDE", "PAUSE", "RESUME", "SETPOSITION", "MOVE", "LOAD", "CLEARCLIPPING", "SETCLIPPING",
                      "PLAY", "SETFRAME", "STOP", "ISPLAYING", "ISPAUSED", "GETPOSITIONX", "GETPOSITIONY", "GETWIDTH",
                      "GETHEIGHT", "GETFRAME", "GETFRAMENAME", "GETFRAMENO", "GETEVENTNAME", "ISNEAR", "ISINSIDE",
                      "PLAYRAND", "MONITORCOLLISION", "REMOVEMONITORCOLLISION", "SETFORWARD", "SETBACKWARD",
                      "NEXTFRAME", "PREVFRAME", "SETPRIORITY", "GETALPHA", "GETPIXEL", "SETFPS", "MERGEALPHA",
                      "INVALIDATE"};
// CMC_Application_Runner::run 0x100294b0
const Names kApplication = {"EXIT", "RESTART", "GOTO"};
// CMC_Array_Runner::run 0x10029ab0
const Names kArray = {"ADD", "GETSIZE", "INSERTAT", "REMOVEAT", "CHANGEAT", "REMOVEALL", "GET"};
// CMC_BasicCondition_Runner::run 0x1002a1c0
const Names kCondition = {"CHECK"};
// CMC_Behaviour_Runner::run 0x1002bbd0
const Names kBehaviour = {"RUN", "RUNC"};
// CMC_Button_Runner::run 0x1002d230
const Names kButton = {"SETRECT", "ENABLE", "DISABLE", "ENABLEDRAGGING", "DISABLEDRAGGING", "DISABLEBUTVISIBLE",
                       "ACCENT", "SETSTD", "SETONMOVE", "SETONCLICK"};
// CMC_CNVLoader_Runner::run 0x1002e390
const Names kCnvLoader = {"LOAD", "RELEASE"};
// CMC_CanvasObserver_Runner::run 0x1002dc80
const Names kCanvasObserver = {"REFRESH", "ADD", "REMOVE", "SETBACKGROUND", "GETGRAPHICSAT"};
// CMC_Dialog_Runner::run 0x1002f440
const Names kDialog = {"SHOW"};
// CMC_EditBox_Runner::run 0x100306a0: no compare, straight to CMC_Runner::run
const Names kEditBox = {};
// CMC_Episode_Runner::run 0x10030c90
const Names kEpisode = {"NEXT", "PREV", "BACK", "RESTART", "GOTO", "GETLATESTSCENE"};
// CMC_Font_Runner::run 0x10031d80
const Names kFont = {"SETCOLOR", "SETFAMILY", "SETSTYLE"};
// CMC_Groupped_Runner::run 0x10032280
const Names kGroup = {"ADD", "ADDCLONE", "REMOVE", "REMOVEALL", "GETSIZE", "GETNAME"};
// CMC_Image_Runner::run 0x100333a0
const Names kImage = {"SHOW", "HIDE", "SETPOSITION", "MOVE", "LOAD", "CLEARCLIPPING", "SETCLIPPING", "GETPOSITIONX",
                      "GETPOSITIONY", "GETWIDTH", "GETHEIGHT", "ISNEAR", "ISINSIDE", "MONITORCOLLISION",
                      "REMOVEMONITORCOLLISION", "SETSCALEFACTOR", "SETPRIORITY", "GETALPHA", "GETPIXEL", "MERGEALPHA",
                      "INVALIDATE"};
// CMC_Keyboard_Runner::run 0x10035450
const Names kKeyboard = {"ENABLE", "DISABLE"};
// CMC_Mouse_Runner::run 0x10035f20
const Names kMouse = {"SHOW", "HIDE", "ENABLE", "DISABLE", "GETPOSX", "GETPOSY", "GETLASTCLICKPOSX",
                      "GETLASTCLICKPOSY", "SET", "SETPOSITION", "MOVE"};
// CMC_Rand_Runner::run 0x10037b80
const Names kRand = {"GET", "GETPLENTY"};
// CMC_Scene_Runner::run 0x1003b720 (scene, episode's scenes and the application's: CMC_Scene 0x10038230)
const Names kScene = {"STARTMUSIC", "STOPMUSIC", "GETDRAGGEDNAME", "GETPLAYINGSEQ", "RUN"};
// CMC_Sequence_Runner::run 0x1003bf90
const Names kSequence = {"PLAY", "STOP", "PAUSE", "RESUME", "SHOW", "HIDE", "ISPLAYING"};
// CMC_Sound_Runner::run 0x1003c880
const Names kSound = {"PLAY", "STOP", "PAUSE", "RESUME", "LOAD"};
// CMC_System_Runner::run 0x1003e310
const Names kSystem = {"GETDATE", "GETDATESTRING", "GETDAY", "GETDAYOFWEEK", "GETDAYOFWEEKSTRING", "GETMONTH",
                       "GETMONTHSTRING", "GETYEAR", "GETTIMESTRING", "GETHOUR", "GETMINUTES", "GETSECONDS"};
// CMC_Text_Runner::run 0x1003f4a0
const Names kText = {"SETTEXT", "SETJUSTIFY", "SHOW", "HIDE", "SETPOSITION", "MOVE", "LOAD", "CLEARCLIPPING",
                     "SETCLIPPING", "GETPOSITIONX", "GETPOSITIONY", "GETWIDTH", "GETHEIGHT", "ISNEAR",
                     "MONITORCOLLISION", "REMOVEMONITORCOLLISION", "SETPRIORITY"};
// CMC_Timer_Runner::run 0x100405b0
const Names kTimer = {"ENABLE", "DISABLE", "GETTICKS", "RESET", "SET"};
// CMC_Variable_Runner::run 0x100410f0
const Names kVariable = {"SET", "SWITCH", "CLEAR", "INC", "DEC", "ADD", "MUL", "RESETINI", "SETDEFAULT"};
}

const std::vector<std::string>* runnerNamesRisp(int type) {
    switch (type) {
    case TAnimo: return &kAnimo;
    case TApplication: return &kApplication;
    case TArray: return &kArray;
    case TCondition: case TComplexCondition: return &kCondition;
    case TBehaviour: return &kBehaviour;
    case TButton: return &kButton;
    case TCnvLoader: return &kCnvLoader;
    case TCanvasObserver: return &kCanvasObserver;
    case TDialog: return &kDialog;
    case TEditBox: return &kEditBox;
    case TEpisode: return &kEpisode;
    case TFont: return &kFont;
    case TGroup: return &kGroup;
    case TImage: return &kImage;
    case TKeyboard: return &kKeyboard;
    case TMouse: return &kMouse;
    case TRandom: return &kRand;
    case TScene: return &kScene;
    case TSequence: return &kSequence;
    case TSound: return &kSound;
    case TSystem: return &kSystem;
    case TText: return &kText;
    case TTimer: return &kTimer;
    case TInteger: case TString: case TBool: case TDouble: case TExpression: return &kVariable;
    default: return nullptr;
    }
}

bool hasRunnerRisp(int type) { return runnerNamesRisp(type) != nullptr; }

}
