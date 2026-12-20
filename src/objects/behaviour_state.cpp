// CMC_Behaviour in a save state (engine/state/registry.h). the code is the cnv's for a behaviour the start made and
// the block's for one a script made (a {...} argument's temp_N, RUNONTIMER's timer_N); the lines are parsed by the
// start and, where the saved ones were parsed later (setParams, an init after scripts took temp_N ids), parsed
// again the saved way before the objects' fields are loaded (state/objectset.h, the shaper)
#include "objects/behaviour_state.h"

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/state/objectset.h"
#include "objects/container.h"
#include "objects/structure_state.h"
#include "script/methodids.h"

namespace bloomoo::engine::state {

using objects::Behaviour;
using objects::ObjRef;
using script::Entry;

namespace {

// every object pointer a parsed line keeps, in the line's own order: the container (+0x3c), the call target
// (+0x6c), the holder of *NAME (+0xb8), each &NAME argument's variable, then the argument entries and the
// expressions' operands the same way
enum Slot { kCont, kBound, kHolder, kArg };

template <class F>
void eachRef(Entry& e, F&& f) {
    f(e.contRef, kCont, e, nullptr);
    f(e.bound, kBound, e, nullptr);
    f(e.holder, kHolder, e, nullptr);
    for (auto& a : e.args) {
        f(a.ref, kArg, e, &a);
        if (a.node) eachRef(*a.node, f);
        if (a.expr)
            for (auto& o : a.expr->operands) eachRef(o, f);
    }
    if (e.expr)
        for (auto& o : e.expr->operands) eachRef(o, f);
}

// a pointer of a line put to the saved one, with what the entry's ctor (0x10042670) makes of it: a call target
// that was found (+0x6c) has its runner and method id (+0x70, +0x84), a literal's object (+0xa4) gives its name as
// the text, an &NAME argument with no variable keeps the copy of resolve
void rebind(ObjRef& ref, Slot slot, Entry& e, script::Arg* a, objects::Object* o) {
    if (o == ref.live() && (o || !ref)) return;
    ref = o ? ObjRef(o) : ObjRef();
    if (slot == kCont) e.cont = static_cast<objects::Container*>(o);
    if (slot == kBound && e.kind == Entry::Call) {
        e.runnerBound = o != nullptr;
        e.methodId = o ? script::resolveMethod(o->type(), e.method.c_str()) : -1;
    }
    if (slot == kBound && e.kind == Entry::Literal) {
        e.literal = o ? o->name() : e.text;
        if (!o && !e.literal.empty() && e.literal.back() == ';') e.literal.pop_back();
    }
    if (slot == kArg && !o) a->refValue = script::resolveLiteral(a->text.substr(1));
}

// the lines' form, which is the text's and the temp_N counter's alone: told apart, not put back
void formOf(const Entry& e, std::string& t) {
    t += std::to_string((int)e.kind) + (e.allStatic ? "s" : "-") + "(";
    for (auto& a : e.args) {
        t += std::to_string((int)a.kind);
        if (a.kind == script::Arg::InlineBeh) t += ":" + a.behName;
        if (a.node) formOf(*a.node, t);
        if (a.expr)
            for (auto& o : a.expr->operands) formOf(o, t);
        t += ",";
    }
    t += ")";
    if (e.expr)
        for (auto& o : e.expr->operands) formOf(o, t);
}

}

std::string boundText(Ctx& c, const Entry& e) {
    std::string t;
    formOf(e, t);
    eachRef(const_cast<Entry&>(e), [&](ObjRef& ref, Slot, Entry&, script::Arg*) { t += "|" + (!ref ? std::string("-") : ref.live() ? pathFor(c, ref.p, "an operand's line") : std::string("!")); });
    return t;
}

namespace {

struct Head {
    bool enabled = true;
    int32_t breakpoint = -1;
    std::string code, condition;
    bool noLineArray = false, condResolved = false;
    bool parsed = false, filled = false;
    int32_t parsedAt = -1;
    std::vector<std::string> fill;
    void read(Reader& r) {
        enabled = r.flag();
        breakpoint = r.i32();
        code = r.str();
        condition = r.str();
        noLineArray = r.flag();
        condResolved = r.flag();
        parsed = r.flag();
        parsedAt = r.i32();
        filled = r.flag();
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) fill.push_back(r.str());
    }
};

}

// version 1:
//   the enabled byte (+0xc8), the breakpoint (+0xcc), the code (+0x48), the CONDITION (+0x5c), whether the ctor
//   made no line array (risp), whether the CONDITION found its object;
//   the parse: whether there are lines (+0x70), the temp_N counter they were parsed at, the parameters setParams
//   filled in; what the lines' parse decided, as a text; every object pointer of the lines (0 none, 1 a path, 2 an
//   object that is gone, 3 the path before again, 4 a structure field's place);
//   RUNONTIMER: under way, the round (+0xb4), the rounds (+0xb8), the params (+0xbc), the finish (+0xc0)
// (riu's and risp's text lines, +0x54, are the code cut at ";" by the ctor)
void StateIo<Behaviour>::save(SaveCtx& c, Writer& w, const Behaviour& b) {
    w.flag(b.enabled);
    w.i32(b.breakpoint);
    w.str(b.code_);
    w.str(b.condition);
    w.flag(b.noLineArray_);
    w.flag(b.condResolved_);
    w.flag(b.parsed_);
    w.i32(b.parsedAt_);
    w.flag(b.filled_);
    w.u32((uint32_t)b.fill_.size());
    for (auto& p : b.fill_) w.str(p);
    std::string form;
    Writer refs;
    uint32_t count = 0;
    if (b.lines_) {
        std::string before;
        for (auto& e : *b.lines_) {
            formOf(e, form);
            form += ";";
            eachRef(const_cast<Entry&>(e), [&](ObjRef& ref, Slot slot, Entry& of, script::Arg*) {
                count++;
                if (!ref) return refs.u8(0);
                if (!ref.live()) {
                    // (a literal whose object is gone still has that object's name as its text)
                    refs.u8(2);
                    if (slot == kBound && of.kind == Entry::Literal) refs.str(of.literal);
                    return;
                }
                // a structure's field (STRUCT|FIELD^METHOD) is in no container: its place (objects/structure_state.h)
                if (!c.index.paths.count(ref.p))
                    if (std::string place = fieldRef(c, ref.p); !place.empty()) {
                        refs.u8(4);
                        refs.str(place);
                        return;
                    }
                std::string path = pathFor(c, ref.p, "a line of " + b.name() + " (it names " + ref.p->name() + ")");
                if (path == before) return refs.u8(3);
                refs.u8(1);
                refs.str(path);
                before = std::move(path);
            });
        }
    }
    w.str(form);
    w.u32(count);
    w.raw(refs.b.data(), refs.b.size());
    w.flag(b.onTimer_);
    w.i32(b.rounds_);
    w.i32(b.roundsWanted_);
    w.u32((uint32_t)b.timerParams_.size());
    for (auto& p : b.timerParams_) w.str(p);
    w.str(b.onTimer_ ? pathFor(c, b.finish_, "RUNONTIMER's finish of " + b.name()) : std::string());
    if (!b.temps_.empty()) c.notSerialized("temporaries a behaviour's run left (" + b.name() + ")");
}

void StateIo<Behaviour>::load(LoadCtx& c, Reader& r, Behaviour& b) {
    Head h;
    h.read(r);
    std::string form = r.str();
    uint32_t count = r.u32();
    if (r.bad) return;
    const std::string who = b.name();
    // a cnv's code that is another one now: the class's, the CNVLOADER's or the scene's file changed. the state loads
    // (changed game data: no warning): the behaviour stays as the changed file made it, the rest of its
    // record passed over (its lines' bindings and its timer are of the other code)
    if (h.code != b.code_ || h.condition != b.condition) {
        c.dataChanged = true;
        r.at = r.size;
        return;
    }
    b.enabled = h.enabled;
    b.breakpoint = h.breakpoint;
    b.condResolved_ = h.condResolved;
    if (h.parsed != b.parsed_ || (h.parsed && (h.parsedAt != b.parsedAt_ || h.filled != b.filled_ || h.fill != b.fill_)))
        c.notSerialized("the lines of " + who + " as a script's call parsed them");
    std::string fresh;
    if (b.lines_)
        for (auto& e : *b.lines_) {
            formOf(e, fresh);
            fresh += ";";
        }
    // the same text parsed at the same counter is the same lines; anything else is another build's parser
    if (form != fresh) {
        c.notSerialized("the lines of " + who + " as this build parses them");
        return;
    }
    // the pointers are the saved parse's: what a line found when it was parsed, which is not what the start's
    // parse finds (an object made later, or gone since). a line bound to nothing looks its name up at every run
    uint32_t at = 0;
    std::string before;
    auto put = [&](ObjRef& ref, Slot slot, Entry& e, script::Arg* a) {
        at++;
        uint8_t kind = r.u8();
        if (kind == 1) before = r.str();
        if (kind == 4) {
            // the field is there once every record is loaded (a cursor's are its row's): put in with the links
            std::string place = r.str();
            ObjRef* slotRef = &ref;
            Entry* entry = &e;
            c.links.push_back([lines = b.lines_, slotRef, entry, slot, a, place, who](LoadCtx& lc) {
                auto field = fieldAt(lc, place);
                if (!field) lc.why.set(Refusal::GameChanged, "this state names the field " + place + " in a line of " + who + ", which the game no longer has");
                else rebind(*slotRef, slot, *entry, a, field.get());
            });
        } else if (kind == 2) {
            ref.p = StateIo<objects::Object>::gone();
            ref.uid = 0;
            if (slot == kBound && e.kind == Entry::Literal) e.literal = r.str();
        } else if (!r.bad) rebind(ref, slot, e, a, kind == 0 ? nullptr : c.object(before));
    };
    if (b.lines_)
        for (auto& e : *b.lines_) eachRef(e, put);
    if (at != count) r.bad = true;
    bool onTimer = r.flag();
    b.rounds_ = r.i32();
    b.roundsWanted_ = r.i32();
    b.timerParams_.clear();
    for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) b.timerParams_.push_back(r.str());
    b.finish_ = dynamic_cast<Behaviour*>(c.object(r.str()));
    if (r.bad) return;
    // CXTimer::add(this, interval): the entry is made here, its numbers and its place in the list are TIMR's
    engine::Engine* en = b.container_ ? b.container_->engine() : nullptr;
    if (onTimer && en && !en->timers().find(&b)) {
        Behaviour* bp = &b;
        en->timers().add(bp, 0, [bp] { bp->onTimer(); });
    }
    b.onTimer_ = onTimer;
}

std::unique_ptr<Behaviour> StateIo<Behaviour>::bare(objects::Container* box, const std::string& name, const std::vector<uint8_t>& block) {
    Reader r(block);
    Head h;
    h.read(r);
    if (r.bad) return nullptr;
    // the ctor cuts the code it is given; the kept one is past that
    auto b = std::make_unique<Behaviour>(box, name, "", h.condition);
    b->setCode(h.code);
    b->code_ = h.code;
    b->noLineArray_ = h.noLineArray;
    return b;
}

void StateIo<Behaviour>::unshape(LoadCtx&, Behaviour& b, const std::vector<uint8_t>* block) {
    if (!b.lines_) return;
    if (block) {
        Reader r(*block);
        Head h;
        h.read(r);
        if (r.bad || (h.parsed && h.parsedAt == b.parsedAt_ && h.filled == b.filled_ && h.fill == b.fill_)) return;
    }
    // CMC_Behaviour::done(false) without its ONDONE: every line goes with its temp_N
    for (auto& e : *b.lines_) {
        e.releaseTemps = true;
        script::dropEntry(e, true);
    }
    b.lines_.reset();
    b.parsed_ = false;
    b.parsedAt_ = -1;
}

void StateIo<Behaviour>::shape(LoadCtx& c, Behaviour& b, const std::vector<uint8_t>& block) {
    Reader r(block);
    Head h;
    h.read(r);
    if (r.bad || engine::game().lineInterp) return;
    if (!h.parsed || (b.parsed_ && h.parsedAt == b.parsedAt_ && h.filled == b.filled_ && h.fill == b.fill_)) return;
    unshape(c, b, nullptr);
    // getCodeLines of the code, the parameters filled in when setParams parsed it last, at the counter of then
    int counter = script::tempIds();
    script::setTempIds(h.parsedAt);
    auto v = std::make_shared<std::vector<Entry>>();
    for (auto& l : script::splitCode(h.filled ? script::fillParams(b.code_, &h.fill) : b.code_)) v->push_back(script::parseEntry(l, b.container_, &b));
    b.lines_ = std::move(v);
    b.parsed_ = true;
    b.parsedAt_ = h.parsedAt;
    b.filled_ = h.filled;
    b.fill_ = h.fill;
    script::setTempIds(counter);
}

void registerBehaviourState(Registry& reg) {
    reg.type<Behaviour>("BEHAVIOUR", 1, kObjs);
    // a {...} argument's temp_N whose line is gone, RUNONTIMER's timer_N copies: the bare object, as both were made
    reg.maker("BEHAVIOUR", [](LoadCtx& c, const std::string& path, const std::vector<uint8_t>& block, uint32_t) -> objects::Object* {
        Place at = placeOf(c, path);
        if (!at.box) return nullptr;
        auto b = StateIo<Behaviour>::bare(at.box, at.name, block);
        return b ? at.box->adopt(std::move(b)) : nullptr;
    });
    reg.unshaper("BEHAVIOUR", [](LoadCtx& c, objects::Object& o, const std::vector<uint8_t>* block, uint32_t) {
        StateIo<Behaviour>::unshape(c, static_cast<Behaviour&>(o), block);
    });
    reg.shaper("BEHAVIOUR", [](LoadCtx& c, objects::Object& o, const std::vector<uint8_t>& block, uint32_t) {
        StateIo<Behaviour>::shape(c, static_cast<Behaviour&>(o), block);
    });
}

}
