#pragma once
// SYSTEM: CMC_System, the built-in object CMC_Application::initialize adds next to RANDOM,
// run by CMC_System_Runner (dates, command line, files, user name)
#include "objects/object.h"

#include <ctime>
#include <functional>

namespace bloomoo::objects {

class SystemObj : public Object {
public:
    // CMC_System ctor 0x10005c31: name "SYSTEM", type 11000, no handlers
    explicit SystemObj(Container* c);
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;

    // the clock the date methods read (_time64), replaceable for tests
    static std::function<std::time_t()>& now();
    // GETUSERNAME's answer when set (the tas tools: the same name on every machine), else the system's
    static std::string& pinnedUser();
    // port-rikn-2 (N and W the same; the runner does not call them, unreachable): getDayOfWeek N 0x100929a0 / W
    // 0x10092e30: _time64, _gmtime64 (no null test), tm_wday + 1. isFileExist(CXString) N 0x10092f40 / W 0x100933f0:
    // PathFileExistsA == 1, an os call refused (strict stop), false
    static int getDayOfWeek();
    static bool isFileExistPath(const std::string& name);
    // getCurTime (time, gmtime; a null gmtime a strict stop) and getMonthString's table (mon + 1; December reads past
    // it: a strict stop, else ""), for the per game runners (system_risp.cpp)
    static std::tm curTime();
    static std::string monthString(const std::tm& t);
};

// the process command line: GETCOMMANDLINE (GetCommandLineA) and the CCommandLine6 tokens
// behind ISCMDLINEPARAMETER / GETCMDLINEPARAMETER (the game exe parses its own arguments)
void setCommandLine(int argc, char** argv);
void setCommandLine(const std::string& full, const std::vector<std::string>& tokens);
// CCommandLine6::getNextToken 0x10005fb0 over a token list
std::string nextToken(const std::vector<std::string>& tokens, const std::string& name);

}
