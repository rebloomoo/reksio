#include "objects/system.h"
#include "engine/rvecstatics.h"

#include "engine/engine.h"
#include "engine/paths.h"
#include "engine/game.h"
#include "objects/behaviour.h"
#include "objects/bloomooweb.h"
#include "objects/container.h"
#include "platform/vfs.h"
#include "script/xstring.h"

#include <SDL3/SDL_init.h>
#include <SDL3/SDL_timer.h>
#include <SDL3/SDL_video.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#ifdef _WIN32
#include <windows.h>
#elif !defined(__EMSCRIPTEN__)
#include <pwd.h>
#include <unistd.h>
#endif

#include <cstring>

namespace bloomoo::objects {

using namespace script;

namespace {
struct CommandLine {
    std::string full;
    std::vector<std::string> tokens;
};

CommandLine& cmdLine() {
    static CommandLine c;
    return c;
}

// CMC_System::getCurTime: time() and gmtime() of the game's crt. xp's 32 bit time_t is negative from 2038-01-19
// 03:14:08 and its gmtime then gives null, which the callers read through
std::tm utcNow() {
    const engine::Crt& crt = *engine::game().crt;
    std::tm out{};
    if (!crt.gmtime(crt.time((int64_t)SystemObj::now()()), out) && !guardsOn())
        strictCrash("CMC_System::getCurTime: gmtime gave null");
    return out;
}

// the name tables of getDayOfWeekString 0x100028ba / getMonthString 0x10006cdf
const char* const kDays[] = {"Niedziela", "Poniedzialek", "Wtorek", "Sroda", "Czwartek", "Piatek", "Sobota"};
const char* const kMonths[] = {"Styczen", "Luty", "Marzec", "Kwiecien", "Maj", "Czerwiec", "Lipiec",
                               "Sierpien", "Wrzesien", "Pazdziernik", "Listopad", "Grudzien"};

// both index the table with (field + 1): one past the end is the saved exception record of
// the frame, copied as a string with capacity -1 (malloc fails, the copy writes to null)
std::string dayName(const std::tm& t) {
    int i = t.tm_wday + 1;
    if (i < 7) return kDays[i];
    if (strictMode()) strictCrash("CMC_System::getDayOfWeekString 0x100929d0");
    return "";
}

std::string monthName(const std::tm& t) {
    int i = t.tm_mon + 1;
    if (i < 12) return kMonths[i];
    if (strictMode()) strictCrash("CMC_System::getMonthString 0x10092b50");
    return "";
}

// CCommandLine6::findToken 0x100049b7: "-name" or "/name", case sensitive
bool findToken(const std::string& name) {
    for (auto& t : cmdLine().tokens)
        if (t == "-" + name || t == "/" + name) return true;
    return false;
}

// CCommandLine6::getNextToken 0x10005fb0: the token after the first "-name", "/name" or
// "name", "" when that one is the last
std::string nextTokenIn(const std::vector<std::string>& v, const std::string& name);
std::string nextToken(const std::string& name) { return nextTokenIn(cmdLine().tokens, name); }

std::string nextTokenIn(const std::vector<std::string>& v, const std::string& name) {
    size_t i = v.size();
    for (size_t k = 0; k < v.size(); k++)
        if (v[k] == "-" + name || v[k] == "/" + name || v[k] == name) {
            i = k;
            break;
        }
    if (v.empty() || i + 1 >= v.size()) return "";
    return v[i + 1];
}

// CMC_System::getMHz N 0x10092910 / runner N 0x10093300 -> N 0x10092660(1, 50, 15, 0x100): the dll
// measures the time stamp counter. priority class 0x100 (REALTIME) and thread priority 15 while it
// runs; rdtsc around a 50 ms QueryPerformanceCounter busy wait (N 0x10092540) minus rdtsc around a
// wait that ends at its first read (N 0x100925d0); the difference / count / ms / 1000 (__alldiv,
// signed), the low dword: the machine's own number.
// not ported, the owner's exception: 3000
// on every target, so a run is the same on every machine. only RiC reads it (Dragon.cnv and
// Miotly.cnv __INIT__, where above 799 is the fast branch)
constexpr int kMHz = 3000;

// CMC_System::getUserName N 0x10092dd0 / W 0x10093260: GetUserNameA into a zeroed 0x104 byte
// buffer (the size in and out), "ERROR" when it fails, as when the name and its 0 do not fit.
// away from windows the account's login name stands for it; the web has none (fails)
std::string userName() {
    if (!SystemObj::pinnedUser().empty()) return SystemObj::pinnedUser();
#if defined(_WIN32)
    char buf[0x104] = {};
    DWORD n = 0x104;
    if (!GetUserNameA(buf, &n)) return "ERROR";
    return buf;
#elif defined(__EMSCRIPTEN__)
    return "ERROR";
#else
    const passwd* pw = getpwuid(geteuid());
    if (!pw || !pw->pw_name || std::strlen(pw->pw_name) + 1 > 0x104) return "ERROR";
    return pw->pw_name;
#endif
}
}

std::string& SystemObj::pinnedUser() {
    static std::string u;
    return u;
}

std::function<std::time_t()>& SystemObj::now() {
    static std::function<std::time_t()> f = [] { return std::time(nullptr); };
    return f;
}

void setCommandLine(const std::string& full, const std::vector<std::string>& tokens) {
    cmdLine().full = full;
    cmdLine().tokens = tokens;
}

void setCommandLine(int argc, char** argv) {
    std::string full;
    std::vector<std::string> tokens;
    for (int i = 0; i < argc; i++) {
        std::string a = argv[i] ? argv[i] : "";
        if (i > 0) {
            full += ' ';
            tokens.push_back(a);
        }
        // GetCommandLineA keeps the quotes the program path was started with
        bool quote = i == 0 || a.find(' ') != std::string::npos;
        full += quote ? "\"" + a + "\"" : a;
    }
    setCommandLine(full, tokens);
}

// CMC_System(container) stores the name it is given as it is: the game's (GameProfile::systemObjectName)
SystemObj::SystemObj(Container* c) : Object(c, engine::game().systemObjectName, TSystem) {}

int SystemObj::getDayOfWeek() { return utcNow().tm_wday + 1; }

std::tm SystemObj::curTime() { return utcNow(); }
std::string SystemObj::monthString(const std::tm& t) { return monthName(t); }

bool SystemObj::isFileExistPath(const std::string&) {
    if (strictMode()) strictCrash("CMC_System::isFileExist 0x10092f40 (PathFileExistsA)");
    return false;
}

// CMC_System_Runner::run 0x10006ce9
Value SystemObj::call(Ctx& ctx, const std::string& m, script::Args& a) {
    // risp's runner by name (GameProfile::runnerOverrideColl, game_coll_risp.cpp); null or false for the others
    if (auto own = engine::game().runnerOverrideColl)
        if (Value r; own(*this, ctx, m, a, r)) return r;
    // a missing argument is read from past the end of the argument vector
    auto need = [&](size_t n, const char* fn) {
        if (a.size() >= n) return true;
        if (strictMode()) strictCrash(fn);
        return false;
    };
    if (m == "GETDATE") {
        // getDate 0x1000506f: (year*100 + mon)*100 + mday - 999899, i.e. YYMMDD with the
        // month and the day one too high (the -999899 adds 1 + 100)
        std::tm t = utcNow();
        return Value::ofInt((t.tm_year * 100 + t.tm_mon) * 100 - 0xf41db + t.tm_mday);
    }
    if (m == "GETDATESTRING") {
        // runner N 0x10094d20 (thunk 0x1000422d) -> CMC_System::getDateString N 0x10094af0: sprintf
        // "%d/%s/%d" with mday + 2, the month CXString passed by value (%s reads its vtable
        // pointer, %d its length); the text would be "<mday+2>/\xde,/<month name length>"
        // (de 2c 00 are the bytes at the CXString vtable 0x101917d0). the runner then
        // writes it into an INTEGER (CMC_String::setValue 0x1000759a on allocInteger): its
        // CXString::operator= on +0x50 takes the integer's value for a vtable, writes the length
        // at +0x54 and reads the capacity and buffer from +0x58 / +0x5c, past the end of the
        // 0x58 byte object: heap corruption in the dll, the integer keeps its pooled value. the
        // month table is read first (December crashes there)
        monthName(utcNow());
        if (strictMode()) strictCrash("CMC_System_Runner::getDateString 0x10094d20");
        return Value::ofInt(0);
    }
    if (m == "GETDAY") return Value::ofInt(utcNow().tm_mday + 1);           // 0x100016f4
    if (m == "GETDAYOFWEEK") return Value::ofInt(utcNow().tm_mday + 1);     // 0x10007991, reads mday
    if (m == "GETDAYOFWEEKSTRING") return Value::ofStr(dayName(utcNow()));  // 0x10006497
    if (m == "GETMONTH") return Value::ofInt(utcNow().tm_mon + 1);          // 0x100053fd
    if (m == "GETMONTHSTRING") return Value::ofStr(monthName(utcNow()));    // 0x1000335f
    if (m == "GETYEAR") return Value::ofInt(utcNow().tm_year + 1900);       // 0x10006055
    if (m == "GETTIMESTRING") {
        // runner N 0x10094d60 / W 0x10095430 (thunk 0x100066d6): CMC_System::getTimeString N
        // 0x10094c10 is toNumber(sprintf("%d:%d", hour, min)), the hour (the minute from a first
        // _time64, the hour from a second). the runner builds a CXString by value of length 1,
        // capacity that hour and the buffer malloc(hour), never written (0x10094d7c..0x10094d97),
        // and CMC_String::setValue 0x1000759a copies it with operator= (strcpy): bytes of unset
        // heap up to a 0, past the block's end at hour 0. nothing the port can give; strict stops,
        // the guard answers ""
        (void)utcNow();
        (void)utcNow();
        if (strictMode()) strictCrash("CMC_System_Runner::getTimeString 0x10094d60 (unset heap)");
        return Value::ofStr("");
    }
    if (m == "GETHOUR") return Value::ofInt(utcNow().tm_hour);     // 0x10003427
    if (m == "GETMINUTES") return Value::ofInt(utcNow().tm_min);   // 0x1000696f
    if (m == "GETSECONDS") return Value::ofInt(utcNow().tm_sec);   // 0x100058b7
    if (m == "GETSYSTEMTIME") {
        // getSystemTime N 0x100932d0 / W 0x100937e0 (thunk 0x100026d5): a pooled INTEGER of
        // timeGetTime, the millisecond clock GetTickCount gives CXTimer::domodal too. here the game
        // clock the timers read (patch_dll.py --virtual-clock moves both imports with the passes)
        engine::Engine* en = container() ? container()->engine() : nullptr;
        return Value::ofInt((int)(en ? en->clock().now() : (uint32_t)SDL_GetTicks()));
    }
    if (m == "GETMHZ") return Value::ofInt(kMHz);  // runner N 0x10093300 (thunk 0x10001f55)
    if (m == "DELAY") {
        // delay N 0x10093340 / W 0x10093850 (thunk 0x10002db0): getParameterInteger 0 (vt 0x3c),
        // CMC_Integer::getValue, Sleep((DWORD)n) at 0x10093356, the whole runner stops. a negative n
        // is a DWORD past 2^31: -1 is INFINITE, the rest about 25 to 49 days, a hang either way;
        // only strict mode waits it out. Sleep(0) gives the rest of the time slice up
        if (!need(1, "CMC_System_Runner::delay 0x10093340")) return {};
        uint32_t ms = (uint32_t)a[0].toInt();
        if (ms >= 0x80000000u && !strictMode()) return {};
        if (ms == 0xffffffffu)
            for (;;) std::this_thread::sleep_for(std::chrono::hours(24));
#ifdef __EMSCRIPTEN__
        emscripten_sleep(ms);
#else
        if (ms == 0) std::this_thread::yield();
        else std::this_thread::sleep_for(std::chrono::milliseconds(ms));
#endif
        return {};
    }
    if (m == "COPYFILE") {
        // copyFile 0x10005641: both names through CPath::resolveFileName, CopyFileA
        // overwriting, bool result
        if (!need(2, "CMC_System_Runner::copyFile 0x10093370")) return Value::ofBool(false);
        std::string src = engine::resolveFile(a[0].toStr(), ""), dst = engine::resolveFile(a[1].toStr(), "");
        auto data = platform::vfs().readPlain(src);
        return Value::ofBool(data && platform::vfs().writePlain(dst, *data));
    }
    if (m == "MINIMIZE") {
        // minimize 0x10002338: ShowWindow(hwnd, SW_MINIMIZE)
        int n = 0;
        if (SDL_WasInit(SDL_INIT_VIDEO))
            if (SDL_Window** w = SDL_GetWindows(&n)) {
                if (n > 0) SDL_MinimizeWindow(w[0]);
                SDL_free(w);
            }
        return {};
    }
    if (m == "ISCMDLINEPARAMETER") {
        // isCmdLineParameter 0x100041c9 -> CCommandLine6::isParameter 0x100028f6
        if (!need(1, "CMC_System_Runner::isCmdLineParameter 0x10093540")) return Value::ofBool(false);
        return Value::ofBool(findToken(a[0].toStr()));
    }
    if (m == "GETCMDLINEPARAMETER") {
        // getCmdLineParameter 0x100033fa -> CCommandLine6::getParameter 0x10004b9c
        if (!need(1, "CMC_System_Runner::getCmdLineParameter 0x100935b0")) return Value::ofStr("");
        std::string n = a[0].toStr();
        return Value::ofStr(findToken(n) ? nextToken(n) : "");
    }
    if (m == "INSTALL") {
        // install N 0x10093620 (W 0x10093b30, the same listing; thunk 0x1000659b): arguments 0 and
        // 1 (vt 0x40), a CPath (leaked), _chdir to the cd path (here the sandbox, bmweb::sandbox),
        // CBlooMooWEB::install(null, arg 0, arg 1, "http://aidemmedia.pl"), _chdir back to the
        // CPath's current path; null. unreachable in RiKN/RiKwA: no SYSTEM^INSTALL( in either game
        if (!need(2, "CMC_System_Runner::install 0x10093620")) return {};
        bmweb::install(a[0].toStr(), a[1].toStr(), "http://aidemmedia.pl", (int64_t)now()());
        return {};
    }
    if (m == "UNINSTALL") {
        // uninstall N 0x10093780 (W 0x10093c90, the same listing; thunk 0x10001122): argument 0,
        // CBlooMooWEB::uninstall(it) in the current folder, no _chdir; null. unreachable in
        // RiKN/RiKwA: no SYSTEM^UNINSTALL( in either game
        if (!need(1, "CMC_System_Runner::uninstall 0x10093780")) return {};
        bmweb::uninstall(a[0].toStr());
        return {};
    }
    if (m == "GETUSERNAME") return Value::ofStr(userName());  // runner N 0x100937c0 (thunk 0x10005236)
    if (m == "GETFOLDERLOCATION") {
        // getFolderLocation N 0x10093800 (thunk 0x100070f9): 0x1a, or argument 0 (vt 0x3c) when
        // the parameter vector is there and its +0x18 > 0, then the game's
        // CMC_System::getFolderLocation (game_<game>.cpp). +0x18 is the vector's capacity: the
        // call entry makes it CXVector(0x65, 0.75) (CMC_Behaviour_Entry ctor 0x10042670, +0x98)
        // when the call has an argument text, else leaves it null. no argument is 0x1a, no crash
        return Value::ofStr(engine::game().folderLocation(a.empty() ? 0x1a : a[0].toInt()));
    }
    if (m == "GETPRODUCTPATH" && engine::game().productPath) return Value::ofStr(engine::game().productPath());
    if (m == "GETROOTPATH" && engine::game().rootPath) {
        // W 0x10094130: a copy of CWindow::gameProductPath; random_vector's length below 1 makes it ""
        if (engine::rvec::cxCopy(engine::game().randomVectorSlots.rootPathScript,
                                 "CMC_System_Runner::getRootPath (the copy of gameProductPath random_vector wrote)") ==
            engine::rvec::Cx::Empty)
            return Value::ofStr("");
        return Value::ofStr(engine::game().rootPath());
    }
    if (m == "GETCOMMANDLINE") return Value::ofStr(cmdLine().full);  // 0x10004d7c, GetCommandLineA
    if (m == "ISFILEEXIST") {
        // isFileExist N 0x100938b0 (thunk 0x10006e83): the name (vt 0x40) only when the parameter
        // vector is there and its +0x18 (capacity, 0x65 when there is one) is over 1 (0x10093918),
        // so no argument is "" and false, no crash; then CFile::Open(window, name, 0x11) == 0, an
        // empty name false
        std::string n = a.empty() ? std::string() : a[0].toStr();
        if (n.empty()) return Value::ofBool(false);
        return Value::ofBool(platform::vfs().exists(engine::resolveFile(n, "")));
    }
    if (m == "CREATEDIR") {
        // createDir N 0x10093a50 (thunk 0x1000599d): the same +0x18 > 1 test, so no argument is
        // false; MakeSureDirectoryPathExists, false for an empty name. the vfs has no
        // directories (a write makes them), so every non-empty path succeeds
        return Value::ofBool(!a.empty() && !a[0].toStr().empty());
    }
    // the run switch N 0x10094dc0 / W 0x10095490 has no default and never calls CMC_Runner::run:
    // any other id (0x1a..0x1f, the CMC_Runner methods 0x60..0x6d) returns null. a name no table
    // knows goes through vt 0x48, CMC_Runner::run(CXString) 0x1007e490 (thunk 0x10006b7c): vt 0x4c
    // looks it up, vt 0x44 runs the id, the same switch, the same null
    (void)ctx;
    return {};
}

std::string nextToken(const std::vector<std::string>& tokens, const std::string& name) {
    return nextTokenIn(tokens, name);
}

}
