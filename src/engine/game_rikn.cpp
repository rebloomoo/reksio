#include "engine/game.h"
#include "engine/rvecstatics.h"

#include "formats/image.h"
#include "objects/database.h"
#include "objects/object.h"
#include "script/value.h"

namespace bloomoo::gfx {
uint16_t blendAlpha16Rikn(uint16_t d, uint16_t s, uint8_t a);
void blitRikn(Surface&, const formats::Bitmap&, int, int, uint8_t, const Rect*);
}
namespace bloomoo::objects {
void frameOffsetRikn(int& px, int& py, int&, int&, int dx, int dy);
int cxAppendAtRikn(const CxBuf& acc);
void frameExtraRikn(const std::vector<uint8_t>& extra, float& angle, float& sx, float& sy);
formats::Bitmap rotozoomRikn(const formats::Bitmap& src, float degrees);
bool turnFrameRikn(const formats::Bitmap& src, float angle, float sx, float sy, formats::Bitmap& out, int& moveX,
                   int& moveY);
}

namespace bloomoo::engine {

void timerPauseRikn(TimerEntry& e, uint32_t now);
void timerResumeRikn(TimerEntry& e, uint32_t now);
void soundPauseRikn(SoundPlayer& p);
void collisionTickRikn(CollisionInspector& ci);

// CMC_Canvas_Runner::save 0x1004a640 (RiKN): sx, sy only land in +0x148, +0x14c of the canvas
// itself, a cropped copy forgets them. Save does not read them
static void canvasSaveScaleRikn(formats::Bitmap&, float sx, float sy, bool isCopy, float& storeX, float& storeY) {
    if ((sx != 1.0f || sy != 1.0f) && !isCopy) {
        storeX = sx;
        storeY = sy;
    }
}

// CMC_CanvasObserver_Runner::save 0x1004c990 (RiKN): the same, on a copy that goes away
static void observerSaveScaleRikn(formats::Bitmap&, float, float) {}

// CMC_Database_Runner::add 0x10051220 (RiKN): getName of what getParameterString 0x10001730 gives, the
// argument itself when it is a string variable, its name and not its value. a literal or a converted
// argument is a pooled temporary, which resolve 0x10003364 gives a value and no name, so it finds no
// structure and that is the strict crash at the caller. no RiKN script calls ADD
static std::string databaseAddNameRikn(const script::Value& arg) { return objects::parameterStringName(arg); }

// CMC_System::getFolderLocation 0x10092e90 (RiKN) always gives "ERROR"
static std::string folderLocationRikn(int) { return "ERROR"; }

// CLanguageOSVer ctor, setLanguageFolder 0x100f9410, getSubFolder 0x100f90b0 (RiKN)
static const LanguageCode kLanguages[] = {{"0405", 2}, {"0402", 3}, {"0418", 4}, {"0419", 5},
                                          {"040E", 6}, {"041B", 7}, {"0415", 1}, {"0422", 8}};
static const char* const kFolders[] = {"", "POL", "CZE", "BUL", "ROM", "RUS", "HUN", "SLO", "UKR"};

// the tunnel is played by holding up, a phone has no key at hand for it
static int touchHoldKeyRikn(const std::string& scene) { return scene == "TUNEL" ? 0xc8 : 0; }

// the map's pieces turn with the right button while the left holds them
static bool touchRightClicksRikn(const std::string& scene) { return scene == "MAPA"; }

// konst_eczka's D, F and R (ONKEYDOWN^D / F / R) are the developers' keys: no button for them;
// the keyboard keeps them
static const char* touchKeysHiddenRikn(const std::string& scene) {
    std::string s = scene;
    for (auto& c : s) c = (char)std::toupper((unsigned char)c);
    return s == "KONST_ECZKA" ? "DFR" : nullptr;
}

// dorozka's space (dorozka.cnv:451 KEYBOARD:ONKEYUP^SPACE={@IF("SGAMEDIFFICULTY","_",""CHEAT"","BFITMP29","");}) does
// something only in the cheat difficulty: its button only then. SGAMEDIFFICULTY is przygoda.cnv's, set only
// by menusloty.cnv, so it holds while dorozka runs
static const TouchKeyIf kTouchKeysIfRikn[] = {{"DOROZKA", "SPACE", "SGAMEDIFFICULTY", "CHEAT"}, {nullptr, nullptr, nullptr, nullptr}};

// the outro (cutscenki.cnv:99..108): 39_OUTRO to 41C_SZKAP3, the last ones end the game (GAME^EXIT)
static const char* const kOutroNames[] = {"39_OUTRO",       "39B_OUTRO",        "39C_OUTRO",   "40_CREDITS", "40B_CREDITS",
                                          "41_SZKAP1_EASY", "41_SZKAP1_NORMAL", "41A_KRETONI", "41B_SZKAP2", "41C_SZKAP3"};
static const OutroCutscenes kOutro = {"CUTSCENKI", "GSAVE", "CS_SCENE_NAME", "GAME_STATUS", "INTRO_TYTUL", kOutroNames,
                                      (int)(sizeof kOutroNames / sizeof *kOutroNames)};

const GameProfile gameRikn = {
    .key = "rikn",
    .crt = &crtMsvcr80,
    .touchHoldKey = touchHoldKeyRikn,
    .touchRightClicks = touchRightClicksRikn,
    .touchKeysHidden = touchKeysHiddenRikn,
    .touchKeysIf = kTouchKeysIfRikn,
    .outroCutscenes = &kOutro,
    .blendAlpha16 = gfx::blendAlpha16Rikn,
    .blit = gfx::blitRikn,
    .imageNameIsImg = imageNameIsImgRikn,
    .frameOffset = objects::frameOffsetRikn,
    .animoRotateRZ = nullptr,
    .frameExtra = objects::frameExtraRikn,
    .rotozoom = objects::rotozoomRikn,
    .turnFrame = objects::turnFrameRikn,
    .canvasSaveScale = canvasSaveScaleRikn,
    .observerSaveScale = observerSaveScaleRikn,
    .timerPause = timerPauseRikn,
    .timerResume = timerResumeRikn,
    .timerSetClearsTicks = false,
    .collisionTick = collisionTickRikn,
    .soundPause = soundPauseRikn,
    .databaseAddName = databaseAddNameRikn,
    .cxAppendAt = objects::cxAppendAtRikn,
    .pollersOnlyWhenActive = true,
    .fileTilde = false,
    .copyFileMakesDirs = false,
    .exeProduct = false,
    .getPathColonAnywhere = false,
    .fileNetPath = false,
    .languages = kLanguages,
    .languageCount = 8,
    .languageFolders = kFolders,
    .languageFolderCount = 9,
    .registerPlugins = nullptr,
    .folderLocation = folderLocationRikn,
    .productPath = nullptr,
    .rootPath = nullptr,
    // resolveOp N 0x10059f4e
    .cxStringVtable = 0x101917d0,
    // the vtable's first bytes, up to the nul at its third
    .cxStringVtableText = "\xde\x2c",
    // CXRandom::random_vector 0x100fb560: its buffer 0x10467d20 holds 1200 ints (the next xref 0x10468fe0, the main
    // CWindow); the 10000 test lets the write run on over the statics after it (engine/rvecstatics.h)
    .randomVectorBuffer = 1200,
    .randomVectorSlots = rvec::kRvecSlotsRikn,
    // CWindow::Redraw N 0x10102f60: CSurface::Flip 0x100d00d0 (GetFlipStatus wait, Flip DDFLIP_WAIT), nemo.exe 0x408033
    // fullscreen by default
    .logicHz = 60,
    .cxStringVftable = 0x101917d0,
};

}
