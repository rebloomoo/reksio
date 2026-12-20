#pragma once
// riwc's own handlers, where RiWC-Patched/BlooMooDLL.dll (vc6, 2004) differs from the rikn / rikwa dlls the
// shared code follows. each one gives true when it took the call, false to leave it to the shared handler.
#include "engine/runners_riwc_ric.h"
#include "engine/sceneupdate_riwc.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace bloomoo::script {
struct Value;
class Args;
struct Ctx;
struct CnvElement;
}
namespace bloomoo::objects::x87 {
struct DD;
}
namespace bloomoo::objects {
class Object;
class Variable;
class Array;
class Animo;
class Text;
class Mouse;
class Button;
class Database;
struct BehaviourPairs;
class TextLine;
class SimpleFont;
// animo.cpp: CAnimo::SetEventFrame's offset, RiKN's, which riwc 0x100074e0 has too
void frameOffsetRikn(int& px, int& py, int& baseX, int& baseY, int dx, int dy);
}
namespace bloomoo::formats {
struct Bitmap;
// targa.cpp: CTarga::Load(CFile*) 0x100e09b0
void targaLoadRiwc(const std::string& file, Bitmap& out);
// formats/image.cpp (riwc and ric): __get_convert_code 0x1002a810, __convert_bpp 0x1002a850, CGraphicsObject::Convert(int)
// 0x1002de70 on a strip (bpp the object's +0x48, depth the argument)
int convertCodeRiwc(int from, int to);
bool convertBppRiwc(std::vector<uint8_t>& d, int w, int h, int from, int to);
void convertStripRiwc(std::vector<uint8_t>& d, int w, int h, int& bpp, int depth);
}
namespace bloomoo::gfx {
struct Surface;
// surface.cpp (riwc and ric): CGraphicsObject::Scale 0x10030520, the alpha rows nh apart
void scaleRiwc(formats::Bitmap& b, double sx, double sy);
// surface.cpp (riwc and ric): __copy_alpha16 0x1002ab60's blend, __copy_blend16 0x1002b620 / __copy_alpha_blend16 0x1002b3d0's,
// ToGrayScale 0x10030200
uint16_t blendAlpha16Riwc(uint16_t d, uint16_t s, uint8_t a);
uint16_t blendOpacity16Riwc(uint16_t d, uint16_t s, uint8_t a);
void toGrayScaleRiwc(Surface& s, int bpp);
}
namespace bloomoo::gfx::kernels {
struct Canvas;
// kernels.cpp (riwc and ric): __copy_alpha15 0x1002a8f0, __copy 0x1002a8c0, __copy_alpha 0x1002af40, __copy_blend 0x1002b830
// (nullopt where the 16 bit kernel or __copy_bpp15_16 is taken), copyToCanvas 0x1002a350
bool copyAlpha15Riwc(const Canvas& s, Canvas& d);
std::optional<bool> copyRiwc(const Canvas& s, Canvas& d);
std::optional<bool> copyAlphaRiwc(const Canvas& s, Canvas& d);
std::optional<bool> copyBlendRiwc(const Canvas& s, Canvas& d, uint8_t opacity);
bool copyToCanvasRiwc(const Canvas& s, Canvas& d);
// copyToCanvas 0x1002a350's step for a pixel whose source alpha a is not 0, by the source depth (16 or 15): the
// one copyToCanvasRiwc and gfx/surface.cpp's blitRiwc both take
void copyToCanvasPixelRiwc(uint16_t& d, uint8_t& da, uint16_t s, uint8_t a, int bpp);
}

namespace bloomoo::engine {

// keyboard_riwc.cpp: riwc's CKeyboard (4 lower than rikn's): the key states +0x20, the press times +0x120, the repeat
// bytes +0x520, auto repeat +0x14, the press / up / character lists +0x624 / +0x628 / +0x62c (CInteger codes), the
// local table +0x630 by language. tick 0x10035fb0, flushSignals 0x100362c0, getChar 0x10036440
int keyCharRiwc(int code, bool shift, bool alt, int language);
// the profile's keyboard hooks: Input's records into KeyboardRiwc::tick at now, KeyboardRiwc::flush(true) into Input's
// onKeyDown / onKeyUp / onChar (shift and alt from its key states, as GetKeyState sees them)
class Input;
void keyboardTickRiwc(Input& in, uint32_t now);
void keyboardFlushRiwc(Input& in);
struct KeyboardRiwc {
    // a DIDEVICEOBJECTDATA record: the scan code and the data (bit 0x80 down)
    struct Record {
        uint32_t ofs;
        uint32_t data;
    };
    uint8_t state[0x100] = {};
    uint32_t pressedAt[0x100] = {};
    uint8_t repeating[0x103] = {};
    // the ctor 0x10035d20 sets +0x14 to 1; setAutoRepeat 0x10036690
    bool autoRepeat = true;
    std::vector<int> downs, ups, chars;
    int language = 1;
    // records null: GetDeviceData failed (the Acquire loop)
    void tick(const std::vector<Record>* records, uint32_t now);
    void flush(bool fire, bool shift, bool alt, const std::function<void(int)>& onKeyDown,
               const std::function<void(int)>& onKeyUp, const std::function<void(int)>& onChar);
};

class SceneBase;
struct XArraySlots;
// game_riwc.cpp: the GetTickCount step of CAnimationManager::add 0x100010e0 / domodal 0x10001170.
// tickStepMsRiwc: BLOOMOO_TICKSTEP_MS's value (test only), 0 when unset or not a positive number;
// animTickRiwcStep: the tick for the port's ms, 15.625 ms steps for a step of 0, else floor(ms / step) steps
double tickStepMsRiwc(const char* env);
uint32_t animTickRiwcStep(uint32_t ms, double stepMs);
// CXArray::insertAt 0x100eb020: ric's is the same (runners_riwc_ric.h, xvalues_riwc_ric.cpp)
inline constexpr auto& xarrayInsertAtRiwc = xarrayInsertAtRiwcRic;
class Episode;
class Application;

// CMC_Variable_Runner sind 0x100b7f10, cosd 0x100b7f70, length 0x100b7c90, arcTanEX 0x100b7e40, get 0x100b7080 and
// the rest: ric's are the same (runners_riwc_ric.h, variable_riwc_ric.cpp)
inline constexpr auto& variableCallRiwc = variableCallRiwcRic;
// collections_riwc.cpp: CMC_Array_Runner changeAt 0x1004b080, then insertAt 0x1004aff0, removeAt 0x1004b040, mind
// 0x1004be90 (collections_riwc_ric.cpp, ric's too)
bool arrayCallRiwc(objects::Array& arr, const std::string& m, script::Args& a, script::Value& out);
// misc_riwc_ric.cpp: CMC_Text_Runner setPosition 0x100b2a50 (= ric 0x100aa350)
bool textCallRiwc(objects::Text& t, const std::string& m, script::Args& a, script::Value& out);
// CMC_Mouse_Runner move 0x10083050, CMC_Button_Runner setStd 0x10059560, CMC_Database::select 0x10064840,
// CMC_Double::convert 0x100674c0 (to an INTEGER), CMC_Variable::resolve 0x100b5f50's number test: ric's are the
// same (runners_riwc_ric.h, runners_riwc_ric.cpp)
inline constexpr auto& mouseCallRiwc = mouseCallRiwcRic;
inline constexpr auto& buttonCallRiwc = buttonCallRiwcRic;
inline constexpr auto& databaseSelectRiwc = databaseSelectRiwcRic;
inline constexpr auto& doubleToIntRiwc = doubleToIntRiwcRic;
inline constexpr auto& literalIsNumberRiwc = literalIsNumberRiwcRic;
// runners_riwc.cpp: CMC_Application_Runner upgrade 0x10046610 (run case 0xd), needsUpgrade 0x10046680 (0xe), and
// getUpgradeProgress 0x10046710, which no case of run 0x10045a10 calls
bool applicationCallRiwc(Application& app, const std::string& m, script::Args& a, script::Value& out);
script::Value applicationGetUpgradeProgressRiwc(Application& app, script::Args& a);
// misc_riwc_ric.cpp: CText6::Redraw 0x100e1020 (= ric 0x100d8940), CSimpleFont6's letter redraw (CGraphicsObject::redraw
// 0x1002f230 with +0x50 set)
void textRedrawRiwc(objects::TextLine& t, gfx::Surface* dst);
void fontRedrawRiwc(objects::SimpleFont& f, gfx::Surface& dst);
// scene_riwc.cpp: CMC_Application::initialize 0x10044240, CMC_Episode::initialize 0x1006e2f0, the episode
// ctor's loadCnv 0x1006dcf0, CMC_Scene::initialize 0x1009d080's objects
bool applicationInitRiwc(Application& app);
bool episodeInitRiwc(Episode& ep);
void episodeParsedRiwc(Episode& ep);
void sceneAfterCnvRiwc(SceneBase& s);
// scene_riwc.cpp: the CMC_Scene ctor's VERSION 0x1009af30, _goto's NETSERVER 0x1009dad0, CMC_Application::domodal
// 0x10044560
void sceneCtorRiwc(SceneBase& s, const script::CnvElement& e);
void afterGotoRiwc(SceneBase& s);
void applicationDomodalRiwc(Application& app);
// soundcodec_riwc.cpp: CSoundCodec::init_codecs 0x100d9990, done_codecs 0x100d9a60 (no null test)
void initCodecsRiwc();
void doneCodecsRiwc();
// timers.cpp (shared with ric): CXTimer::pause 0x100e4ff0, resume 0x100e5030
struct TimerEntry;
void timerPauseRiwc(TimerEntry& e, uint32_t now);
void timerResumeRiwc(TimerEntry& e, uint32_t now);
// dllmisc_riwc.cpp: ?OnWindowCommand 0x1001aea0 (Wehikul.exe's import)
struct DllWindow;
void onWindowCommandRiwc(DllWindow* window, void* instance, int id);
// cmdline_riwc.cpp: CCommandLine6(char*) 0x100188b0 and parse 0x10018cf0
struct CommandLine6;
void commandLineRiwc(CommandLine6& cl, const std::string& text);
// startup_riwc.cpp: Wehikul.exe's WinMain 0x402540 up to the CApplication
std::string exeStartupRiwc();
// snddll_riwc.cpp: sndDLL.dll's loader and CSoundCodec_ADPCM::initialize WC 0x100d9c10
struct AdpcmHost;
AdpcmHost& sndDllHostRiwc();
void adpcmInitializeRiwc();
// objects/behaviourpairs_riwc_ric_risp.cpp (shared with ric): CMC_Object addBehaviour 0x1008ce40, onSignal 0x1008c3b0 / 0x1008c480, one CXPair per signal
extern const objects::BehaviourPairs behaviourPairsRiwc;
// methodids_riwc.cpp: the names riwc's prepareMthHashSet tables lack
bool runnerLacksRiwc(int type, const std::string& m);
// unreached_riwc.cpp: CMC_Image_Runner::getSlideComps 0x1007a4d0's turns, CMC_Joystick_Runner::getPosition
// 0x1007f330's scale, CMC_StructureParser::load 0x100adf80's per element update step
void imageSlideCompsRiwc(double& a0, double& a1, int ox, int oy, bool (*at)(void* c, int x, int y), void* c);
int joystickPositionRiwc(int v);
void parserAfterElementRiwc(SceneBase* app);

}
