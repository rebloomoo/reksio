#include "engine/game.h"
#include "engine/rvecstatics.h"

#include "formats/ann_rikwa.h"
#include "formats/image.h"
#include "objects/inertia_rikwa.h"
#include "objects/container.h"
#include "objects/variable.h"
#include "script/value.h"
#include "script/xstring.h"

#include <cctype>
#include <cstdlib>

#ifdef _WIN32
#include <shlobj.h>
#else
#include <SDL3/SDL_filesystem.h>
#endif

namespace bloomoo::gfx {
uint16_t blendAlpha16Rikwa(uint16_t d, uint16_t s, uint8_t a);
void blitRikwa(Surface&, const formats::Bitmap&, int, int, uint8_t, const Rect*);
void scaleNearest(formats::Bitmap& b, float sx, float sy);
}
namespace bloomoo::objects {
void frameOffsetRikwa(int& px, int& py, int& baseX, int& baseY, int dx, int dy);
int cxAppendAtRikwa(const CxBuf& acc);
void animoRotateRZRikwa(int& px, int& py, int baseX, int baseY);
}

namespace bloomoo::engine {

void timerPauseRikwa(TimerEntry& e, uint32_t now);
void timerResumeRikwa(TimerEntry& e, uint32_t now);
void soundPauseRikwa(SoundPlayer& p);
void collisionTickRikwa(CollisionInspector& ci);

// CMC_Canvas_Runner::save 0x1004aa90 (RiKWA): Scale 0x100bb8b0 really resizes whatever is being saved,
// and without a crop that is the canvas itself, so its picture stays small
static void canvasSaveScaleRikwa(formats::Bitmap& target, float sx, float sy, bool, float&, float&) {
    if (sx != 1.0f || sy != 1.0f) gfx::scaleNearest(target, sx, sy);
}

// CMC_CanvasObserver_Runner::save 0x1004cdf0 (RiKWA): the same, on its copy of the surface
static void observerSaveScaleRikwa(formats::Bitmap& copy, float sx, float sy) {
    if (sx != 1.0f || sy != 1.0f) gfx::scaleNearest(copy, sx, sy);
}

// CMC_Database_Runner::add 0x100516a0 (RiKWA): the argument's string value
static std::string databaseAddNameRikwa(const script::Value& arg) { return arg.toStr(); }

// CImage::Load(CXString, bool) 0x100c1c30 (RiKWA): CXString::FindSubString(".IMG", 0) 0x1000435e,
// a strstr, >= 0: anywhere in the name, the case counts
static bool imageNameIsImgRikwa(const std::string& name) { return name.find(".IMG") != std::string::npos; }

// CMC_System::getFolderLocation W 0x10093320 (RiKWA): SHGetSpecialFolderPathA(0, buf, csidl, TRUE)
// into a 260 byte buffer the function never sets; the result is a BOOL and the `< 0` test after it
// (JGE 0x10093374) never holds, so "ERROR" is never written and a failure hands back the stack's
// bytes. no script of the game asks. away from windows the folder each CSIDL names on the
// platform, without the trailing separator as windows gives it; the bytes of a failure are not
// the port's to give, an empty string stands for them
static std::string folderLocationRikwa(int csidl) {
#ifdef _WIN32
    char buf[260] = {};
    SHGetSpecialFolderPathA(nullptr, buf, csidl, TRUE);
    return buf;
#else
    std::string p;
    auto user = [&](SDL_Folder f) {
        const char* s = SDL_GetUserFolder(f);
        p = s ? s : "";
    };
    switch (csidl) {
    case 0x00:  // CSIDL_DESKTOP
    case 0x10:  // CSIDL_DESKTOPDIRECTORY
        user(SDL_FOLDER_DESKTOP);
        break;
    case 0x05:  // CSIDL_PERSONAL (My Documents)
        user(SDL_FOLDER_DOCUMENTS);
        break;
    case 0x0d:  // CSIDL_MYMUSIC
        user(SDL_FOLDER_MUSIC);
        break;
    case 0x0e:  // CSIDL_MYVIDEO
        user(SDL_FOLDER_VIDEOS);
        break;
    case 0x27:  // CSIDL_MYPICTURES
        user(SDL_FOLDER_PICTURES);
        break;
    case 0x28:  // CSIDL_PROFILE
        user(SDL_FOLDER_HOME);
        break;
    case 0x1a:    // CSIDL_APPDATA, the runner's default
    case 0x1c: {  // CSIDL_LOCAL_APPDATA
        user(SDL_FOLDER_HOME);
        if (p.empty()) break;
#ifdef __APPLE__
        p += "Library/Application Support";
#else
        const char* x = std::getenv(csidl == 0x1a ? "XDG_CONFIG_HOME" : "XDG_DATA_HOME");
        p = x && *x ? std::string(x) : p + (csidl == 0x1a ? ".config" : ".local/share");
#endif
        break;
    }
    default: break;
    }
    while (p.size() > 1 && p.back() == '/') p.pop_back();
    return p;
#endif
}

// CMC_System_Runner::getProductPath 0x100940d0 -> CMC_System::getProductPath 0x10093450: the config
// file's name without its file part, backslash added. the CApplication ctor 0x100176e0 names it
// CWindow::rootPath + INI, and the CWindow ctor 0x10102f40 sets rootPath to the current directory at
// start, so this is the game's folder. that folder is the vfs root here, which "$" names to
// resolveFile; the dll's string is an absolute path no port can give. no script asks. with a
// PRODUCT the config file is the product folder's copy (objects::productFolder): that folder
static std::string productPathRikwa() {
    std::string pf = objects::productFolder();
    if (pf.empty()) return "$\\";
    for (char& c : pf)
        if (c == '/') c = '\\';
    return "$\\" + pf + "\\";
}

// CMC_System_Runner::getRootPath 0x10094130: CWindow::gameProductPath, what WinMain 0x407380 of Rex5.exe read as
// ROOTPATH under [MAIN] for the CWindow ctor 0x10102f40, as written. BlooMoo.ini has none
static std::string rootPathRikwa() { return objects::bloomooIniMain("ROOTPATH"); }

// CLanguageOSVer ctor 0x100f9f30, setLanguageFolder 0x100f9b60, getSubFolder 0x100f97f0 (RiKWA): the
// German ones are new, and 9, the ctor's default, is one of them now. "0c07" keeps its lower case c:
// the ctor's upper cased code never equals it, only setLanguage's does
static const LanguageCode kLanguages[] = {{"0405", 2}, {"0402", 3}, {"0418", 4},  {"0419", 5},
                                          {"040E", 6}, {"041B", 7}, {"0415", 1},  {"0422", 8},
                                          {"0407", 9}, {"0c07", 10}, {"0807", 11}};
static const char* const kFolders[] = {"",    "POL", "CZE", "BUL",  "ROM",  "RUS",
                                       "HUN", "SLO", "UKR", "NIEM", "NIEM", "NIEM"};

// the outro (Mg.cnv:297 BEHEXIT, CutScenki.cnv:49..58): OUTROA0x, OUTROB0x, OFERTA, OUTROC, which ends the game
static const char* const kOutroNames[] = {"OUTROA00", "OUTROA01", "OUTROA02", "OUTROA03", "OUTROB00",
                                          "OUTROB01", "OUTROB02", "OUTROB03", "OFERTA",   "OUTROC"};
static const OutroCutscenes kOutro = {"CUTSCENKI", "GSAVE", "CS_NAME", nullptr, nullptr, kOutroNames,
                                      (int)(sizeof kOutroNames / sizeof *kOutroNames)};

// the labyrinths' player keys: KEYBOARD:ONKEYDOWN^3 (Labirynty.cnv:999) does something only while IPC is 3
// (BEHINITPLAYERS sets it to the players less one: four players); 1 and 2 always change the player
static const char* touchDigitsIdleRikwa(const objects::Container& scene) {
    std::string s = scene.name();
    for (auto& c : s) c = (char)std::toupper((unsigned char)c);
    if (s != "LABIRYNTY") return nullptr;
    auto* v = dynamic_cast<objects::Variable*>(scene.getVariable("IPC"));
    return v && v->value().toInt() != 3 ? "3" : nullptr;
}

const GameProfile gameRikwa = {
    .key = "rikwa",
    .crt = &crtMsvcr80,
    .touchDigitsIdle = touchDigitsIdleRikwa,
    .outroCutscenes = &kOutro,
    .blendAlpha16 = gfx::blendAlpha16Rikwa,
    .blit = gfx::blitRikwa,
    .imageNameIsImg = imageNameIsImgRikwa,
    .frameOffset = objects::frameOffsetRikwa,
    .animoRotateRZ = objects::animoRotateRZRikwa,
    .frameExtra = nullptr,
    .rotozoom = nullptr,
    .turnFrame = nullptr,
    .canvasSaveScale = canvasSaveScaleRikwa,
    .observerSaveScale = observerSaveScaleRikwa,
    .timerPause = timerPauseRikwa,
    .timerResume = timerResumeRikwa,
    .timerSetClearsTicks = true,
    .collisionTick = collisionTickRikwa,
    .soundPause = soundPauseRikwa,
    .databaseAddName = databaseAddNameRikwa,
    .cxAppendAt = objects::cxAppendAtRikwa,
    .pollersOnlyWhenActive = true,
    .fileTilde = true,
    .copyFileMakesDirs = true,
    .exeProduct = true,
    .getPathColonAnywhere = true,
    .fileNetPath = true,
    .languages = kLanguages,
    .languageCount = 11,
    .languageFolders = kFolders,
    .languageFolderCount = 12,
    .registerPlugins = objects::registerInertiaRikwa,
    .folderLocation = folderLocationRikwa,
    .productPath = productPathRikwa,
    .rootPath = rootPathRikwa,
    // resolveOp W 0x1005a3ce
    .cxStringVtable = 0x101917d8,
    // the vtable's first bytes, up to the nul at its third
    .cxStringVtableText = "\x06\x2d",
    // CAnimo::Load3 W 0x100aa650: the +4 block a u32 count and that many bytes into new(0x14)
    .annLoadExtra = formats::annLoadExtraRikwa,
    // CXRandom::random_vector 0x100fbdb0: its buffer 0x10465d28 holds 1200 ints (the next xref 0x10466fe8, the main
    // CWindow); the 10000 test lets the write run on over the statics after it (engine/rvecstatics.h)
    .randomVectorBuffer = 1200,
    .randomVectorSlots = rvec::kRvecSlotsRikwa,
    // dllfix: operator+=(CXString&) W 0x100fd130 (strcat) for the XStr helpers (replaceOnce W 0x100ff2b0)
    .xAppendCx = script::xAppendRikwa,
    // CWindow::Redraw W 0x10103800: CSurface::Flip 0x100d0150 (GetFlipStatus wait, Flip DDFLIP_WAIT), Rex5.exe
    // fullscreen by default
    .logicHz = 60,
    .cxStringVftable = 0x101917d8,
};

}
