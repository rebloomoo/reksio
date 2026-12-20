// TIMR of a save state (state/registry.h): CXTimer's entries in list order, each with its numbers (elapse, count,
// start, paused and the flags), so a timer part way to its tick ticks on the pass it would have. who an entry calls
// (a unit, the window, a notificator) is made by its owner's own start or load: an entry is matched to the started
// game's by its form and its owner and put at its saved place; an entry no owner made again (a timer a script added
// with no serializer for it) or one too many refuses the load
#include "engine/timers_state.h"
#include "engine/runtime.h"
#include "engine/timers.h"

namespace bloomoo::engine::state {

namespace {
std::vector<std::function<std::string(Ctx&, const void*)>>& ownerNamers() {
    static std::vector<std::function<std::string(Ctx&, const void*)>> v;
    return v;
}
}

void timerOwnerNames(std::function<std::string(Ctx&, const void* id)> name) { ownerNamers().push_back(std::move(name)); }

template <>
struct StateIo<TimerList> {
    // an entry's form and owner: the object its id is, when it is one, else what its owner's part calls it
    static std::string who(Ctx& c, const TimerEntry& e) {
        std::string s = e.unit ? "unit" : e.window ? "window" : e.fire ? "notificator" : "none";
        auto it = c.index.paths.find(static_cast<const objects::Object*>(e.id));
        if (it != c.index.paths.end()) return s + " " + it->second;
        for (auto& n : ownerNamers())
            if (std::string name = n(c, e.id); !name.empty()) return s + " " + name;
        return s + " -";
    }

    static void save(SaveCtx& c, Writer& w, const TimerList& t) {
        w.flag(TimerList::enabled);
        w.u32((uint32_t)t.list_.size());
        for (auto& e : t.list_) {
            w.str(who(c, *e));
            w.u32(e->elapse), w.u32(e->count), w.u32(e->start), w.u32(e->paused);
            w.flag(e->check), w.flag(e->removed), w.flag(e->dangling), w.flag(e->freed);
        }
    }

    static void load(LoadCtx& c, Reader& r, TimerList& t) {
        bool enabled = r.flag();
        uint32_t n = r.u32();
        struct Saved {
            std::string who;
            uint32_t elapse, count, start, paused;
            bool check, removed, dangling, freed;
        };
        std::vector<Saved> saved;
        for (uint32_t i = 0; i < n && !r.bad; i++) {
            Saved s;
            s.who = r.str();
            s.elapse = r.u32(), s.count = r.u32(), s.start = r.u32(), s.paused = r.u32();
            s.check = r.flag(), s.removed = r.flag(), s.dangling = r.flag(), s.freed = r.flag();
            saved.push_back(std::move(s));
        }
        if (r.bad) return;
        // each saved entry takes the first entry of its form and owner the started game has and none took yet (who
        // makes an entry at its load, a RUNONTIMER behaviour, adds it at the end): the list gets the saved order
        std::vector<std::shared_ptr<TimerEntry>> order;
        std::vector<bool> taken(t.list_.size(), false);
        std::string first;
        for (size_t i = 0; i < saved.size() && first.empty(); i++) {
            size_t k = 0;
            while (k < t.list_.size() && (taken[k] || saved[i].removed != t.list_[k]->removed || saved[i].who != who(c, *t.list_[k]))) k++;
            if (k == t.list_.size()) {
                // an entry CXTimer::remove flagged and the next domodal takes out (a scene left a pass ago): nobody
                // is called through it any more, it only holds its place until then
                if (saved[i].removed) {
                    auto gone = std::make_shared<TimerEntry>();
                    if (saved[i].who.rfind("unit", 0) == 0) gone->unit = std::make_shared<TimerUnit>();
                    else if (saved[i].who.rfind("window", 0) == 0) gone->window = [](const void*) { return 0; };
                    else if (saved[i].who.rfind("notificator", 0) == 0) gone->fire = [] {};
                    order.push_back(std::move(gone));
                    continue;
                }
                first = "entry " + std::to_string(i) + ", " + saved[i].who;
                break;
            }
            taken[k] = true;
            order.push_back(t.list_[k]);
        }
        if (first.empty() && saved.size() != order.size()) first = "end of the list";
        // (an entry of the start's that CXTimer::remove flagged, a FILTER's of the scene the load came from, only
        // waits for the next domodal to take it out: the state's list has none, it goes now)
        for (size_t k = 0; k < taken.size() && first.empty(); k++)
            if (!taken[k] && !t.list_[k]->removed) first = "an entry the state does not have, " + who(c, *t.list_[k]);
        if (!first.empty()) {
            // changed scripts make other entries: the start's list stays as they made it
            if (c.dataChanged) return;
            c.notSerialized("the timer list as scripts changed it (" + std::to_string(saved.size()) + " entries saved, " +
                            std::to_string(t.list_.size()) + " after the start; " + first + ")");
            return;
        }
        t.list_ = std::move(order);
        TimerList::enabled = enabled;
        for (size_t i = 0; i < saved.size(); i++) {
            TimerEntry& e = *t.list_[i];
            const Saved& s = saved[i];
            e.elapse = s.elapse, e.count = s.count, e.start = s.start, e.paused = s.paused;
            e.check = s.check, e.removed = s.removed, e.dangling = s.dangling, e.freed = s.freed;
        }
    }
};

void registerTimerState(Registry& reg) {
    SectionIo s;
    s.tag = kTimr;
    s.version = 1;
    s.save = [](SaveCtx& c, Writer& w) { StateIo<TimerList>::save(c, w, c.rt.timers()); };
    s.load = [](LoadCtx& c, Reader& r) { StateIo<TimerList>::load(c, r, c.rt.timers()); };
    reg.section(std::move(s));
}

}
