#pragma once
// CMC_Behaviour: a block of script code
#include "objects/object.h"
#include "script/interp.h"

#include <functional>
#include <string>

namespace bloomoo::objects {

// a save state's start (engine/state/savestate.h): while on, no behaviour runs (run answers false at once), so the
// scene is made from its files with no ONINIT and no __INIT__. off in every other run
void suspendScripts(bool on);
bool scriptsSuspended();

class Behaviour : public Object {
public:
    Behaviour(Container* c, std::string name, std::string code, std::string condition = "");

    const std::string& code() const { return code_; }
    void setCode(std::string code);
    bool enabled = true;
    std::string condition;  // +0x5c, the CONDITION property as written
    // +0xcc, -1 from every ctor (N 0x10040a70, 0x10040da0, 0x100408d0); nothing but the three
    // setters below reads or writes it
    int breakpoint = -1;
    // the dll's export-only accessors of CMC_Behaviour: getBreakpoint N 0x10011840 / W 0x100119e0
    // (+0xcc), setBreakpoint N 0x10011850 / W 0x100119f0 (+0xcc = the int), resetBreakpoint N
    // 0x10011860 / W 0x10011a00 (+0xcc = -1), getLines N 0x10011870 / W 0x10011a10 (+0x70, the
    // lines' null-ended array: null before the parse and after done), getCodition N 0x10011880 / W 0x10011a20
    // (a copy of +0x5c), isEnabled N 0x100118f0 / W 0x10011a90 (the byte +0xc8), enable N 0x10011900
    // / W 0x10011aa0 (+0xc8 = the byte; ENABLE and DISABLE write it inline). unreachable in
    // RiKN/RiKwA: each body's only reference is its stub, whose only one is the export table
    int getBreakpoint() const { return breakpoint; }
    void setBreakpoint(int v) { breakpoint = v; }
    void resetBreakpoint() { breakpoint = -1; }
    const std::vector<script::Entry>* getLines() const { return lines_.get(); }
    std::string getCodition() const { return condition; }
    bool isEnabled() const { return enabled; }
    void enable(bool v) { enabled = v; }
    // CMC_Behaviour::resolveCondition 0x100047e1: the object named by CONDITION (+0x6c),
    // looked up once all conditions of a definition file exist
    void resolveCondition();
    // CMC_Behaviour::getConditionInterface N 0x100118b0 / W 0x10011a50 (port-rikn-2): +0x6c, the resolved CONDITION
    // object (null before resolveCondition or when the name finds nothing); unreachable: no dll caller, the stub
    // only from the export table
    Object* getConditionInterface() const;

    // CMC_Behaviour::run, true when stopped by a break
    bool run(Object* source, const std::vector<std::string>* params, bool checkCondition);
    // behaviours inside each other at the deepest so far (tests: what a script asks of the stack)
    static int deepest();
    // the tail hop, for a browser's small stack. CUTSCENKI's rows run one inside the other,
    // BEHNEXT -> SOBJACTION^SET -> ONBRUTALCHANGED -> BEHNEXT, as they do in the dll, and
    // TARGOWISKO's walk around a heart with SET -> ONCHANGED -> SET. a run at the very end of
    // everything above it (a RUN, an @IF, a signal's handler), from this depth on, returns through those frames and runs
    // from the first behaviour that still has something to do: the same order, less stack.
    // the depth a behaviour sees stays what it would be. off on the desktop; BLOOMOO_HOP=N sets it
    static void setHopFrom(int depth);
    // the depth the hop starts at (1 << 30 when off). riu's line interpreter hops its own way (behaviour_riu_risp.cpp)
    static int hopFrom();
    static int hops();
    // behaviour frames really inside each other at the deepest so far
    static int deepestFrames();
    static void resetDeepest();
    // the next run has nothing left to do in its callers
    static void armTail();
    static bool hopPending();
    // what is on the way passed a signal: its result no longer counts
    static void hopPassedSignal();
    bool hasTemps() const { return !temps_.empty(); }
    // CMC_Behaviour::setParams: textual $n substitution and reparse
    void setParams(const std::vector<std::string>& params);

    // temp objects made by @INT and friends while running
    void addTemp(Object* o) { temps_.push_back(o); }

    // CMC_Behaviour::runOnTimer 0x100056cd: every `interval` ms run with params ($1 the round),
    // `count` rounds (0: until a break), then `finish` runs and this behaviour leaves its
    // container (onTimer 0x10007653)
    void runOnTimer(int interval, int count, std::vector<std::string> params, Behaviour* finish);
    // CMC_Behaviour::_break 0x10003288: stops the timer and takes the behaviour out of its container
    void breakOff();

    std::vector<std::string> signalNames() const override { return {"ONINIT", "ONDONE", "ONSIGNAL"}; }
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;
    void init() override;
    // the unload's done(true): the lines go, keeping their temp_N
    void doneOnUnload() override;
    ~Behaviour() override;

private:
    template <class T>
    friend struct engine::state::StateIo;
    void parse();
    // CMC_Behaviour::done 0x100412b0 (vtable 0x30): every line is deleted with +0xbd = !arg, then
    // CMC_Object::done raises ONDONE when its flag is set
    void doneLines(bool arg);
    void flushTemps();
    // risp: the code as given was empty, so PIKLib61's ctors (0x1002a500 / 0x1002a7f0) made no line array (+0x70)
    bool noLineArray_ = false;
    std::string code_;
    std::shared_ptr<std::vector<script::Entry>> lines_;
    bool parsed_ = false;
    // for a save state (behaviour_state.cpp): the temp_N counter the lines were parsed at and the parameters
    // setParams filled in, so a load parses the same lines under the same temp_N names. nothing else reads them
    int parsedAt_ = -1;
    bool filled_ = false;
    std::vector<std::string> fill_;
    std::vector<Object*> temps_;
    void onTimer();
    // +0xb4 round, +0xb8 rounds, +0xbc params, +0xc0 finish
    int rounds_ = 0, roundsWanted_ = 0;
    std::vector<std::string> timerParams_;
    Behaviour* finish_ = nullptr;
    bool onTimer_ = false;
    // the window's CPublicTrash keeps a plain pointer; this tells it the object is gone
    std::shared_ptr<int> alive_ = std::make_shared<int>(0);
    // CXObject::setToDelete, then out of the container: the trash frees it when it holds it
    void retire();
    bool condResolved_ = false;
    // riu (GameProfile::lineInterp): the code's text lines, +0x54 of PIKLIB71's CMC_Behaviour, made by the ctor
    std::vector<std::string> riuLines_;
    bool runRiu(Object* source, const std::vector<std::string>* params, bool checkCondition);
    Value callRiu(script::Ctx& ctx, const std::string& m, script::Args& a, bool& done);
    // risp (GameProfile::lineInterpRisp): behaviour_risp.cpp
    friend bool behaviourRunRisp(Behaviour& b, Object* source, const std::vector<std::string>* params);
};

// safety guards: on by default, the runner returns safe values where the dll would hang, crash
// or read garbage (step 0 loops, endless recursion, missing arguments, division by zero).
// strict mode turns them off for the dll's own behaviour (hang, crash with a log line): BLOOMOO_STRICT=1 (the
// checks), or the launcher's enhanced mode off (settings.h enhanced), which the app sets before each game starts
// (app_main.cpp). every reader asks this each time; none keeps its own copy
bool& strictMode();
inline bool guardsOn() { return !strictMode(); }
// BLOOMOO_STRICT is set in the environment (read once)
bool strictFromEnv();
// the dll's 32-bit add: a loop counter wraps past INT_MIN / INT_MAX as on x86 (no undefined overflow)
inline int addWrap(int a, int b) { return (int)((unsigned)a + (unsigned)b); }
// strict mode: the dll would crash here; logs the dll function and stops. with no stop hook (the checks,
// BLOOMOO_STRICT=1, the tests) it aborts, as before; in a player's run with enhanced mode off the hook ends the game
// the way the original's crash does (strictStopHook)
[[noreturn]] void strictCrash(const char* dllFunction);
// the text strictCrash logs for dllFunction: "the original crashes in <fn> here", then the running game's own
// address of a function another game's address names (strictaddr.cpp)
std::string strictCrashText(const char* dllFunction);
// a player's run with enhanced mode off (app_main.cpp): the original's crash as the player sees it, the error box
// over the game and the game gone. called with strictCrashText's text on the thread that installed it; it never
// returns. a crash on another thread (a background decode) is left for that thread to take (strictStopTake), and
// the crashing thread waits for good. empty: strictCrash aborts
using StrictStop = std::function<void(const std::string& text)>;
void setStrictStopHook(StrictStop hook);
bool strictStopHooked();
// the main loop, once a frame: a crash another thread left is stopped here, on the hook's thread
void strictStopTake();

}
