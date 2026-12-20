#include "objects/behaviour.h"

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <mutex>
#include <thread>

#include "engine/engine.h"
#include "engine/game.h"
#include "objects/condition.h"
#include "objects/container.h"
#include "objects/strictaddr.h"
#include "script/interp_riu_risp.h"
#include "script/xstring.h"

#include <cstdio>

namespace bloomoo::objects {

using namespace script;

// CMC_Behaviour ctors 0x10002153 / 0x100030cb: trim, a leading '{' and a trailing '}' off, trim
static std::string stripBraces(std::string code) {
    code = allTrim(code);
    if (!code.empty() && code[0] == '{') code = fromIndex(code, 1);
    if (!code.empty() && code.back() == '}') code.pop_back();
    return allTrim(code);
}

Behaviour::Behaviour(Container* c, std::string name, std::string code, std::string cond)
    : Object(c, std::move(name), TBehaviour), condition(std::move(cond)), noLineArray_(code.empty()),
      code_(stripBraces(std::move(code))) {
    // riu's ctor 0x1003db00 cuts the code into its lines at once (CStringTokenizer on ";")
#if defined(BLOOMOO_HAS_riu) || defined(BLOOMOO_HAS_risp)
    if (engine::game().lineInterp) riuLines_ = codeLinesRiu(code_);
#endif
}

void Behaviour::setCode(std::string code) {
    noLineArray_ = code.empty();
    code_ = stripBraces(std::move(code));
    parsed_ = false;
#if defined(BLOOMOO_HAS_riu) || defined(BLOOMOO_HAS_risp)
    if (engine::game().lineInterp) riuLines_ = codeLinesRiu(code_);
#endif
}

// CMC_Behaviour_Entry::getCodeLines 0x10004c91 into +0x70
void Behaviour::parse() {
    parsedAt_ = script::tempIds();
    filled_ = false;
    fill_.clear();
    auto v = std::make_shared<std::vector<Entry>>();
    for (auto& l : splitCode(code_)) v->push_back(parseEntry(l, container_, this));
    lines_ = std::move(v);
    parsed_ = true;
}

void Behaviour::doneLines(bool arg) {
    if (lines_)
        for (auto& e : *lines_) {
            e.releaseTemps = !arg;
            dropEntry(e, e.releaseTemps);
        }
    lines_.reset();
    parsed_ = false;
    Object::done();
}

// CMC_Behaviour::init 0x10005696 (body 0x10041120): a '{' still in front takes the first and the
// last char off once more (mid(1, len-1) in place), done(false) through vtable 0x30 (0x1000303f)
// deletes the old lines, then the lines are parsed again from scratch
void Behaviour::init() {
    Object::init();
    // riu: CMC_Behaviour has no init of its own (vt slot CMC_Object::init 0x1005e500), its lines are text
    if (engine::game().lineInterp) return;
    if (!code_.empty() && code_[0] == '{') code_ = midRange(code_, 1, (int)code_.size() - 1);
    doneLines(false);
    if (!code_.empty()) parse();
}

void Behaviour::doneOnUnload() { doneLines(true); }

// ~CMC_Behaviour 0x10041c50: done(false) first. its ONDONE is left out here (no behaviour of
// either game has an ONDONE handler; ~Object stops strict mode for one)
Behaviour::~Behaviour() {
    if (lines_)
        for (auto& e : *lines_) dropEntry(e, e.releaseTemps);
}

// CMC_Behaviour::setParams 0x10003945 (body 0x10041180): $n filled into the code, done(false)
// (vtable 0x30 at 0x10041233) deletes the old lines, the filled code is parsed anew
void Behaviour::setParams(const std::vector<std::string>& params) {
    std::string filled = fillParams(code_, &params);
    doneLines(false);
    parsedAt_ = script::tempIds();
    filled_ = true;
    fill_ = params;
    auto v = std::make_shared<std::vector<Entry>>();
    for (auto& l : splitCode(filled)) v->push_back(parseEntry(l, container_, this));
    lines_ = std::move(v);
    parsed_ = true;
}

void Behaviour::flushTemps() {
    auto list = std::move(temps_);
    temps_.clear();
    for (Object* o : list)
        if (Container* c = o->container()) c->removeObject(o);
}

static int gDepth = 0;
static int gDeepest = 0;
int Behaviour::deepest() { return gDeepest; }

#ifdef __EMSCRIPTEN__
// the page's memory line: which behaviour ran last, read as text every 2 s
static const char* gLastBehaviour = "";
extern "C" EMSCRIPTEN_KEEPALIVE const char* bloomoo_last_behaviour() { return gLastBehaviour; }
#endif

namespace {
constexpr int kHopOff = 1 << 30;
#ifdef __EMSCRIPTEN__
constexpr int kHopDefault = 8;
#else
constexpr int kHopDefault = kHopOff;
#endif
int hopStart() {
    const char* e = std::getenv("BLOOMOO_HOP");
    if (!e) return kHopDefault;
    int n = std::atoi(e);
    return n < 0 ? kHopOff : n;
}
int gHopFrom = hopStart();
int gHops = 0;
bool gNextTail = false;
bool gLanding = false;
int gFrames = 0, gDeepestFrames = 0;
struct Hop {
    bool pending = false;
    Behaviour* beh = nullptr;
    Object* source = nullptr;
    std::vector<std::string> params;
    bool hasParams = false;
    bool condition = false;
    bool keepResult = true;
    int depth = 0;
} gHop;
}

void Behaviour::setHopFrom(int depth) { gHopFrom = depth < 0 ? kHopOff : depth; }
int Behaviour::hopFrom() { return gHopFrom; }
int Behaviour::hops() { return gHops; }
int Behaviour::deepestFrames() { return gDeepestFrames; }
void Behaviour::resetDeepest() { gDeepest = gDeepestFrames = 0; }
void Behaviour::armTail() { gNextTail = gHopFrom != kHopOff; }
bool Behaviour::hopPending() { return gHop.pending; }
void Behaviour::hopPassedSignal() { gHop.keepResult = false; }

bool strictFromEnv() {
    static const bool env = std::getenv("BLOOMOO_STRICT") != nullptr;
    return env;
}

bool& strictMode() {
    // the environment's at first; the app sets it again for each game from the launcher's enhanced mode
    static bool strict = strictFromEnv();
    return strict;
}

std::string strictCrashText(const char* dllFunction) {
    std::string t = std::string("the original crashes in ") + dllFunction + " here";
    // shared code names one dll's address: the running game's own is added (strictaddr.cpp)
    char notes[2048];
    if (strictAddrNotes(dllFunction, engine::game().key, notes, sizeof notes) > 0) {
        std::string n = notes;
        while (!n.empty() && n.back() == '\n') n.pop_back();
        t += "\n" + n;
    }
    return t;
}

namespace {
std::mutex gStopLock;
StrictStop gStop;
std::thread::id gStopThread;
// a crash another thread had, for the hook's thread to take
std::string gStopLeft;
std::atomic<bool> gStopPending{false};
}

void setStrictStopHook(StrictStop hook) {
    std::lock_guard<std::mutex> l(gStopLock);
    gStop = std::move(hook);
    gStopThread = std::this_thread::get_id();
    gStopLeft.clear();
    gStopPending.store(false);
}

bool strictStopHooked() {
    std::lock_guard<std::mutex> l(gStopLock);
    return (bool)gStop;
}

void strictStopTake() {
    if (!gStopPending.load(std::memory_order_acquire)) return;
    StrictStop stop;
    std::string text;
    {
        std::lock_guard<std::mutex> l(gStopLock);
        if (!gStop || std::this_thread::get_id() != gStopThread) return;
        stop = gStop;
        text = gStopLeft;
    }
    stop(text);
    std::abort();
}

void strictCrash(const char* dllFunction) {
    std::fprintf(stderr, "strict mode: the original crashes in %s here\n", dllFunction);
    strictAddrPrint(dllFunction);
    StrictStop stop;
    bool here = false;
    {
        std::lock_guard<std::mutex> l(gStopLock);
        stop = gStop;
        here = std::this_thread::get_id() == gStopThread;
    }
    if (stop && here) {
        stop(strictCrashText(dllFunction));
    } else if (stop) {
        // another thread's crash: the hook's thread shows it at its next frame, this one stays where it crashed
        {
            std::lock_guard<std::mutex> l(gStopLock);
            if (!gStopPending.load()) gStopLeft = strictCrashText(dllFunction);
        }
        gStopPending.store(true, std::memory_order_release);
        for (;;) std::this_thread::sleep_for(std::chrono::hours(1));
    }
    std::abort();
}

void Behaviour::resolveCondition() {
    // only with a non-empty CONDITION; a name that finds nothing leaves no condition
    if (condition.empty()) return;
    condResolved_ = container_ && container_->getObject(condition);
}

Object* Behaviour::getConditionInterface() const {
    return condResolved_ && container_ ? container_->getObject(condition) : nullptr;
}

// CMC_Behaviour::run 0x10041d90: enabled and initialised (no lines before init), the condition
// (when resolved and asked for) must hold, then entries in order until one returns a negative
// value (break -1, onebreak -2, continue -3), true only for -1. the line array is read again
// after every entry, so a setParams during the run takes effect at the next line
static bool gSuspended = false;
void suspendScripts(bool on) { gSuspended = on; }
bool scriptsSuspended() { return gSuspended; }

bool Behaviour::run(Object* source, const std::vector<std::string>* params, bool checkCondition) {
    if (gSuspended) return false;
    const bool tailIn = gNextTail;
    const bool landing = gLanding;
    gNextTail = gLanding = false;
    // nothing is left to do above: this run goes back to the first behaviour that has something
    if (tailIn && !landing && gDepth >= gHopFrom) {
        gHop.pending = true;
        gHop.beh = this;
        gHop.source = source;
        gHop.hasParams = params != nullptr;
        if (params) gHop.params = *params;
        else gHop.params.clear();
        gHop.condition = checkCondition;
        gHop.keepResult = true;
        gHop.depth = gDepth;
        return false;
    }
    struct Frames {
        Frames() { gDeepestFrames = std::max(gDeepestFrames, ++gFrames); }
        ~Frames() { gFrames--; }
    } frames;
#ifdef __EMSCRIPTEN__
    gLastBehaviour = name_.c_str();
    // a debug page with ?stackwatch: what is left of the browser's stack each few frames deeper
    static int nextWatch = 5;
    if (gFrames >= nextWatch) {
        nextWatch += 5;
        EM_ASM({ if (Module.stackWatch) Module.stackWatch($0, $1, UTF8ToString($2)); }, gFrames, gDepth, name_.c_str());
    }
#endif
    if (dllTraceOn()) dllTrace("beh", name_);
#if defined(BLOOMOO_HAS_riu) || defined(BLOOMOO_HAS_risp)
    if (engine::game().lineInterp) return runRiu(source, params, checkCondition);
#endif
    if (!enabled || !lines_) return false;
    if (guardsOn() && gDepth > 400) {
        std::fprintf(stderr, "behaviour recursion too deep at %s\n", name_.c_str());
        return false;
    }
    struct DepthGuard {
        DepthGuard() { gDeepest = std::max(gDeepest, ++gDepth); }
        ~DepthGuard() { gDepth--; }
    } guard;
    // the condition object only counts once resolved; it is asked with its signals on
    if (checkCondition && condResolved_)
        if (Object* c = container_ ? container_->getObject(condition) : nullptr) {
            if (auto* bc = dynamic_cast<BasicCondition*>(c)) {
                if (!bc->valid(true)) return false;
            } else if (strictMode()) {
                // any other object is called through its unrelated vtable slot 0xa0
                strictCrash("CMC_Behaviour::run 0x10041d90");
            }
        }
    Ctx ctx;
    ctx.cont = container_;
    ctx.beh = this;
    ctx.self = source;
    ctx.params = params;
    bool broke = false;
    // $n in the code can change its lines under a running entry (setParams), so that keeps the
    // plain call: the loop below has to look again
    const bool mayHop = gHopFrom != kHopOff && code_.find('$') == std::string::npos;
    // the current array stays alive while one of its entries runs
    for (size_t i = 0;; i++) {
        auto lines = lines_;
        if (!lines || i >= lines->size()) break;
        Value r = runEntry((*lines)[i], ctx, mayHop && i + 1 == lines->size());
        if (gHop.pending) {
            // nothing of this behaviour is left to do, and no temps to flush: the entry's check
            if (tailIn) return false;
            // the first with something left to do after: everything hopped runs from here, and
            // what it answers is what the frames it went through would have made of it
            bool keep = true, result = false;
            const int here = gDepth;
            while (gHop.pending) {
                Hop h = std::move(gHop);
                gHop = Hop{};
                gHops++;
                keep = keep && h.keepResult;
                gDepth = h.depth;
                gNextTail = gLanding = true;
                result = h.beh->run(h.source, h.hasParams ? &h.params : nullptr, h.condition);
                gDepth = here;
            }
            broke = keep && gHop.keepResult && result;
            break;
        }
        if (r.isFlow()) {
            broke = r.flow == Flow::Break;
            break;
        }
    }
    flushTemps();
    return broke;
}

// CMC_Behaviour_Runner::run 0x10002c43, getParams 0x10004ed0
Value Behaviour::call(Ctx& ctx, const std::string& m, script::Args& a) {
#if defined(BLOOMOO_HAS_riu) || defined(BLOOMOO_HAS_risp)
    if (engine::game().lineInterp) {
        bool done = false;
        Value r = callRiu(ctx, m, a, done);
        if (done) return r;
    }
#endif
    const bool tail = ctx.tail;
    ctx.tail = false;
    if (m == "RUN" || m == "RUNC") {
        // CMC_Behaviour_Runner::getParams: names of non-variable objects get quoted
        std::vector<std::string> params;
        for (size_t i = 0; i < a.size(); i++) {
            std::string s = a[i].toStr();
            Object* o = ctx.cont ? ctx.cont->getObject(s) : nullptr;
            if (o && !(o->type() >= TInteger && o->type() <= TDouble) && o->type() != 0) s = "\"" + s + "\"";
            params.push_back(s);
        }
        // an entry with nothing between its parens has no argument vector (entry ctor
        // 0x1000331e leaves +0x98 null when +0x8c is 0), so getParams 0x10004ed0 gives null
        if (tail) armTail();
        bool broke = run(nullptr, a.empty() ? nullptr : &params, m == "RUNC");
        if (gHop.pending) return {};
        if (broke) return Value::ofFlow(Flow::Break);
        if (ctx.cont)
            if (Object* r = ctx.cont->getObject("__RETURN__")) return r->value();
        return {};
    }
    if (m == "RUNLOOPED") {
        // CMC_Behaviour_Runner::runLooped 0x100450a0: from a[0] while below a[0] + a[1], step a[2]
        // (1 without it); $1 is the counter, then every argument from the third on (so the step
        // is $2 when given), quoted like RUN's when it names a non-variable object; condition
        // checked each round, a break ends the loop; returns the container's __RETURN__ itself.
        // arguments 0 and 1 are read unchecked, the count too (+0x1c of a null vector)
        if (a.size() < 2) {
            if (strictMode()) strictCrash("CMC_Behaviour_Runner::runLooped 0x100450a0 (under two arguments)");
            return {};
        }
        int from = a[0].toInt(), to = from + a[1].toInt(), step = a.size() > 2 ? a[2].toInt() : 1;
        std::vector<std::string> params(1);
        for (size_t i = 2; i < a.size(); i++) {
            std::string s = a[i].toStr();
            Object* o = ctx.cont ? ctx.cont->getObject(s) : nullptr;
            if (o && !(o->type() >= TInteger && o->type() <= TDouble) && o->type() != 0) s = "\"" + s + "\"";
            params.push_back(s);
        }
        int spin = 0;
        for (int i = from; i < to; i = addWrap(i, step)) {
            params[0] = std::to_string(i);
            if (run(nullptr, &params, true)) break;
            // no step test in the dll (rikn 0x100450a0, riwc 0x10055840, ric 0x1004fe30): a step of 0 or below runs until the body breaks. guarded: a million
            // rounds that do not count up end it
            if (step <= 0 && ++spin > 1000000 && guardsOn()) break;
        }
        // the object itself, not a copy as RUN gives
        if (ctx.cont)
            if (Object* r = ctx.cont->getObject("__RETURN__")) {
                Value v = r->value();
                v.var = r;
                return v;
            }
        return {};
    }
    if (m == "BREAK") {
        breakOff();
        return {};
    }
    if (m == "ENABLE") { enabled = true; return {}; }
    if (m == "DISABLE") { enabled = false; return {}; }
    return Object::call(ctx, m, a);
}

}

namespace bloomoo::objects {

void Behaviour::runOnTimer(int interval, int count, std::vector<std::string> params, Behaviour* finish) {
    roundsWanted_ = count;
    timerParams_ = std::move(params);
    finish_ = finish;
    rounds_ = 0;
    onTimer_ = true;
    // CMC_Behaviour::runOnTimer N 0x100415d0 / W 0x10041a20: CXTimer::add(this, interval, +0x48)
    // takes the interval as it is, unsigned: a negative one is a period near 2^32 whose deadline
    // elapse * (count + 1) + start wraps (a small negative one is due on every pass)
    // then the window's +0xa8, CPublicTrash, gets it (vt 0x2c CXVector::add)
    if (auto* en = container_ ? container_->engine() : nullptr) {
        en->timers().add(this, (uint32_t)interval, [this] { onTimer(); });
        en->publicTrash.add(this, alive_);
    }
}

// vt 0x08 CXObject::setToDelete 0x1000e7d0 (+0xc = 1), then the container's vt 0xa0 removeObject.
// the trash deletes what it holds on its next 10 s sweep; one it does not hold the dll never frees
// (the port's graveyard frees it next frame)
void Behaviour::retire() {
    auto* en = container_ ? container_->engine() : nullptr;
    if (!container_ || !en) return;
    auto own = container_->removeObject(this);
    if (!en->publicTrash.retire(own, this) && own) en->graveyard.push_back(std::move(own));
}

// CMC_Behaviour::onTimer 0x10007653
void Behaviour::onTimer() {
    rounds_++;
    if (timerParams_.empty()) timerParams_.push_back("");
    timerParams_[0] = std::to_string(rounds_);
    bool broke = run(this, &timerParams_, false);
    if (!broke && !(roundsWanted_ > 0 && rounds_ == roundsWanted_)) return;
    auto* en = container_ ? container_->engine() : nullptr;
    if (en) en->timers().remove(this);
    if (finish_) {
        finish_->run(this, &timerParams_, true);
        if (finish_->name() == "temp" && finish_->container())
            if (auto own = finish_->container()->removeObject(finish_)) en->graveyard.push_back(std::move(own));
    }
    onTimer_ = false;
    timerParams_.clear();
    retire();
}

void Behaviour::breakOff() {
    auto* en = container_ ? container_->engine() : nullptr;
    if (en) en->timers().remove(this);
    onTimer_ = false;
    timerParams_.clear();
    retire();
}

}
