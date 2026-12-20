// risp's CPlaylist (RiSP-piklib61/PIKLib61.dll), read with rea
// ghidra (the decompiles and the listings of 0x10048240..0x10049460, 0x1000c440, 0x1000c550). made only by
// CUnit6::loadDefaultPlaylist 0x1005dd60 when <unit name>.pls exists: RiSP-piklib61 ships no .pls, so no playlist runs
// in the game. the unit's side is core's (PlaylistUnitRisp, PlaylistItemRisp); GameProfile::playlistMake is
// makePlaylistRisp. every log line of the class goes through CWindow::toLog with write false (CXObject::log
// 0x10046db0 passes its false, tick pushes 0): nothing is written
#include "objects/playlist_risp.h"

#include "engine/engine.h"
#include "engine/paths.h"
#include "objects/behaviour.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/xstring.h"

#include <vector>

namespace bloomoo::objects {

namespace {

// a heap block the dll's copies share by pointer: deleted once, a second delete (the copy's dtor) is a double free
template <class T>
struct Shared {
    std::unique_ptr<T> v;
    bool freed = false;
};

template <class T>
void release(std::shared_ptr<Shared<T>>& p, const char* fn) {
    if (!p) return;
    if (p->freed) {
        if (strictMode()) strictCrash(fn);
    } else {
        p->freed = true;
        p->v.reset();
    }
    p.reset();
}

template <class T>
T* live(const std::shared_ptr<Shared<T>>& p, const char* fn) {
    if (!p) return nullptr;
    if (p->freed) {
        // the other copy deleted it: read through freed memory
        if (strictMode()) strictCrash(fn);
        return nullptr;
    }
    return p->v.get();
}

// CXString::toVector 0x10054dd0: CStringTokenizer on ", " (0x100a18c0) into a new CXArray(0x65, 0.75)
std::vector<std::string> toVector(const std::string& s) { return script::tokenize(s, ", "); }

// CXArray::at 0x10063e30 (vt 0x54): past the end it gives null, and the CXString copy (0x10053710) or toNumber
// (0x10054d50) of that reads through null
const std::string& at(const std::vector<std::string>& v, size_t i, const char* fn) {
    static const std::string none;
    if (i < v.size()) return v[i];
    if (strictMode()) strictCrash(fn);
    return none;
}

class Playlist final : public PlaylistRisp {
public:
    // CPlaylist(CWindow*, CUnit6*) 0x10048240: CXObject("CPlaylist"), +0x24 "", +0x44 the window, +0x48 the unit,
    // +0x4c..+0x54 and +0x60 0, the five flag bytes 0, +0x70 empty, +0x4c a new CXArray(10, 0.75), then
    // CXTimer::add(window +0xfc, this, 10, the CTimerNotificator side) 0x1005b890: onTimer every 10 ms
    Playlist(engine::Engine& eng, PlaylistUnitRisp* unit, std::string dir)
        : eng_(&eng), unit_(unit), dir_(std::move(dir)) {
        notifiers_ = std::make_shared<Shared<std::vector<PlaylistNotifierRisp*>>>();
        notifiers_->v = std::make_unique<std::vector<PlaylistNotifierRisp*>>();
        eng.timers().add(this, 10, [this] { onTimer(0); });
    }

    // the copy 0x1000c440: every field as it is (CXObject's, both strings copied, the pointers shared); the vtables
    // its own. no timer entry
    Playlist(const Playlist&) = default;

    // ~CPlaylist 0x10048350: CXTimer::remove(window +0xfc, this) (the first entry of that id), the notifier array
    // (+0x4c) and the elements (+0x50) deleted through their vt 0, both pointers 0, the strings freed
    ~Playlist() override {
        if (eng_) eng_->timers().remove(this);
        release(notifiers_, "CPlaylist::~CPlaylist 0x10048350 (the notifier array a copy deleted already)");
        release(elements_, "CPlaylist::~CPlaylist 0x10048350 (the elements a copy deleted already)");
    }

    std::unique_ptr<PlaylistRisp> copy() override { return std::make_unique<Playlist>(*this); }

    // operator= 0x1000c550: the CXObject bytes, then every field from +0x24 on (the strings by CXString::operator=),
    // the old pointers dropped with no delete
    PlaylistRisp& assign(PlaylistRisp& o) override {
        auto& p = static_cast<Playlist&>(o);
        file_ = p.file_;
        eng_ = p.eng_;
        unit_ = p.unit_;
        notifiers_ = p.notifiers_;
        elements_ = p.elements_;
        index_ = p.index_;
        element_ = p.element_;
        current_ = p.current_;
        f60_ = p.f60_;
        playing_ = p.playing_;
        paused_ = p.paused_;
        canvasWait_ = p.canvasWait_;
        delayWait_ = p.delayWait_;
        playWait_ = p.playWait_;
        delay_ = p.delay_;
        last_ = p.last_;
        dir_ = p.dir_;
        return *this;
    }

    // addNotifier 0x10048410: find (vt 0x44) -1: add (vt 0x28)
    void addNotifier(PlaylistNotifierRisp* n) override {
        auto* v = notifiers("CPlaylist::addNotifier 0x10048410");
        if (!v) return;
        for (auto* x : *v)
            if (x == n) return;
        v->push_back(n);
    }

    // removeNotifier 0x10048440: CXArray::remove (vt 0x3c)
    void removeNotifier(PlaylistNotifierRisp* n) override {
        auto* v = notifiers("CPlaylist::removeNotifier 0x10048440");
        if (!v) return;
        for (size_t i = 0; i < v->size(); i++)
            if ((*v)[i] == n) {
                v->erase(v->begin() + (long)i);
                return;
            }
    }

    const script::CnvFile* getAllElements() override { return elements_ && !elements_->freed ? elements_->v.get() : nullptr; }
    std::string getLastPlaylist() override { return last_; }

    // load(CXString) 0x10048450: the elements deleted (vt 0) and 0, +0x24 = the name, CMElementsLoader::load(window,
    // name) 0x10042df0 into +0x50 (null when the file does not open), preinitialize (vt 0x30) whatever it gave, true
    // when +0x50 is set
    bool load(const std::string& file) override {
        release(elements_, "CPlaylist::load 0x10048450 (the elements a copy deleted already)");
        file_ = file;
        auto data = platform::vfs().read(engine::resolveFile(file, dir_));
        if (data) {
            elements_ = std::make_shared<Shared<script::CnvFile>>();
            elements_->v = std::make_unique<script::CnvFile>(script::parseCnv(*data));
        }
        preinitialize();
        return elements_ != nullptr;
    }

    // preinitialize 0x10048540: every element's every property (vt 0x58 / 0x50 of each); one named "RANDOMPLAY"
    // (operator== 0x100546f0, exact) takes its list (getListValue, toVector): the name its [0] (none: a log line,
    // the name ""), the frequency toNumber([1]) * 0.1 (0x10072fb8) with more than one item, else 1.0, the count
    // toNumber([2]) with more than two, else 1; getPlayable(name) (unit vt 0x60): found, addRandomPlayable(it, the
    // frequency, the count, [2]) with [2] read whatever the size; none, a log line. the list's strings and the list
    // deleted. a null +0x50 (a file that did not open) is called through
    void preinitialize() override {
        if (!elements_ && strictMode()) strictCrash("CPlaylist::preinitialize 0x10048540 (vt 0x58 of a null +0x50)");
        auto* f = elements("CPlaylist::preinitialize 0x10048540 (the elements a copy deleted)");
        if (!f) return;
        for (size_t i = 0; i < f->elements.size(); i++) {
            script::CnvElement* e = f->elements[i].get();
            for (size_t j = 0; j < e->props.size(); j++) {
                const script::CnvProperty& p = e->props[j];
                if (p.name != "RANDOMPLAY") continue;
                std::vector<std::string> list = toVector(p.value);
                std::string name;
                int count = 1;
                double freq = 1.0;
                if (!list.empty()) name = list[0];
                if (list.size() > 1) freq = (double)script::toNumber(list[1]) * 0.1;
                if (list.size() > 2) count = script::toNumber(list[2]);
                PlaylistUnitRisp* u = unit("CPlaylist::preinitialize 0x10048540 (vt 0x60 of a null unit)");
                if (!u) continue;
                if (PlaylistItemRisp* pl = u->getPlayable(name)) {
                    const std::string& s = at(list, 2, "CPlaylist::preinitialize 0x10048540 (the CXString of a null [2])");
                    u->addRandomPlayable(pl, freq, count, s);
                }
            }
        }
    }

    // onCanvasRefreshed 0x100484f0: playing (+0x64) and +0x66 set: +0x66 = 0, tick (vt 0x24). paused is not asked
    void onCanvasRefreshed() override {
        if (playing_ && canvasWait_) {
            canvasWait_ = false;
            tick();
        }
    }

    // onTimer 0x10048510 (the CTimerNotificator side): playing and +0x67 set: --(+0x6c), below 1: +0x67 = 0, tick.
    // paused is not asked
    void onTimer(int) override {
        if (playing_ && delayWait_ && --delay_ < 1) {
            delayWait_ = false;
            tick();
        }
    }

    // play() 0x100488d0: playing: stop(false) (vt 0x3c); loaded (vt 0x48): playing 1, paused 0, +0x6c +0x60 +0x5c 0,
    // the three wait bytes 0, +0x54 0, +0x58 the first element (vt 0x50 with 0), notify(1, ""), tick
    void play() override {
        if (isPlaying()) stop(false);
        if (!isLoaded()) return;
        playing_ = true;
        paused_ = false;
        delay_ = 0;
        f60_ = 0;
        current_ = nullptr;
        canvasWait_ = delayWait_ = playWait_ = false;
        index_ = 0;
        element_ = elements_->v->elements[0].get();
        notify(1, "");
        tick();
    }

    // play(CXString) 0x10048950: playing: stop(false); loaded: +0x6c +0x60 +0x54 +0x5c 0, +0x70 = the name,
    // CMElements::get(name) 0x100422e0 (both names upper cased) into +0x58; found: playing 1, paused and the three
    // wait bytes 0, notify(1, ""), tick
    void play(const std::string& name) override {
        if (isPlaying()) stop(false);
        if (!isLoaded()) return;
        delay_ = 0;
        f60_ = 0;
        index_ = 0;
        current_ = nullptr;
        last_ = name;
        element_ = nullptr;
        const std::string u = script::upper(name);
        for (auto& e : elements_->v->elements)
            if (script::upper(e->name) == u) {
                element_ = e.get();
                break;
            }
        if (!element_) return;
        playing_ = true;
        paused_ = false;
        canvasWait_ = delayWait_ = playWait_ = false;
        notify(1, "");
        tick();
    }

    // stop(bool) 0x10048a20: playing: notify(2, "") when asked, playing and paused 0, the current playable (+0x5c)
    // stop(true) (vt 0x30). its notifier stays
    void stop(bool n) override {
        if (!playing_) return;
        if (n) notify(2, "");
        playing_ = false;
        paused_ = false;
        if (current_) current_->stop(true);
    }

    // pause 0x10048a70 / resume 0x10048aa0: playing and not paused (paused): the current playable's vt 0x34 (0x38),
    // then paused 1 (0)
    void pause() override {
        if (!playing_ || paused_) return;
        if (current_) current_->pause();
        paused_ = true;
    }
    void resume() override {
        if (!playing_ || !paused_) return;
        if (current_) current_->resume();
        paused_ = false;
    }

    // isLoaded 0x10048ad0: +0x50 set and its count (vt 0x58) above 0
    bool isLoaded() override {
        auto* f = elements("CPlaylist::isLoaded 0x10048ad0 (the elements a copy deleted)");
        return f && !f->elements.empty();
    }
    bool isPlaying() override { return playing_; }
    bool isPaused() override { return paused_; }

    // onPlayableFinished 0x10048b10 (the CPlayableObserver side): playing, not paused and +0x68 set: removeNotifier
    // from the playable that called (whichever it is), +0x68 = 0, tick. false
    bool onPlayableFinished(PlaylistItemRisp* p) override {
        if (playing_ && !paused_ && playWait_) {
            p->removeNotifier(this);
            playWait_ = false;
            tick();
        }
        return false;
    }

    // notify(int, CXString) 0x10048b50: every notifier of +0x4c, the count read again each turn; 1 slot 0, 2 slot 8,
    // 3 slot 4, 4 slot 0xc with the string; any other code calls nothing
    void notify(int code, const std::string& s) override {
        auto* v = notifiers("CPlaylist::notify 0x10048b50");
        if (!v) return;
        for (size_t i = 0; i < v->size(); i++) {
            PlaylistNotifierRisp* n = (*v)[i];
            switch (code) {
            case 1: n->onPlaylistStarted(this); break;
            case 2: n->onPlaylistFinished(this); break;
            case 3: n->onPlaylistNext(this); break;
            case 4: n->onPlaylistObjectNotFound(this, s); break;
            default: break;
            }
        }
    }

    // tick 0x10048c20 (listing 0x10048c41..0x10049435): not playing, nothing. a pass: the properties of +0x58; +0x54
    // below their count: that property's name upper cased and its list, the command run, the list released
    // (releaseToVector 0x10054f10), +0x54 + 1; else, playing: notify(2, ""), playing and paused 0. the pass repeats
    // while playing and the command left the go-on byte ([esp+0x13], 0 at each pass) set
    void tick() override {
        if (!playing_) return;
        bool go;
        do {
            go = false;
            const auto& props = element_->props;
            if (index_ < (int)props.size()) {
                const script::CnvProperty& p = props[(size_t)index_];
                const std::string name = script::upper(p.name);
                std::vector<std::string> list = toVector(p.value);
                go = command(name, list);
                index_++;
            } else {
                if (!playing_) return;
                notify(2, "");
                playing_ = false;
                paused_ = false;
            }
        } while (playing_ && go);
    }

private:
    // one property of the pass; the go-on byte comes back
    bool command(const std::string& name, const std::vector<std::string>& list) {
        bool go = false;
        if (name == "DELAY") {
            // +0x67 = 1, +0x6c = toNumber([0]) / 10 (the C division): onTimer counts it down
            delayWait_ = true;
            delay_ = script::toNumber(at(list, 0, "CPlaylist::tick 0x10048cc4 (toNumber of a null [0])")) / 10;
            return go;
        }
        if (name == "SHOW") {
            // [0] named: getObject (vt 0x50) found: its vt 0x3c with 1 (Visible); else getPlayable (vt 0x60): its
            // show (vt 0x88). more than one item: NOWAIT compared with [0] (0x10048d94 push 0, not [1]): equal, go
            // on; else (and with one item) +0x66 = 1, the pass waits for the canvas
            const std::string n = at(list, 0, "CPlaylist::tick 0x10048d0f (the CXString of a null [0])");
            PlaylistUnitRisp* u = unit("CPlaylist::tick 0x10048d37 (vt 0x50 of a null unit)");
            if (u) {
                if (PlaylistItemRisp* o = u->getObject(n))
                    o->visible(true);
                else if (PlaylistItemRisp* pl = u->getPlayable(n))
                    pl->show();
            }
            if (list.size() > 1 && list[0] == "NOWAIT") go = true;
            if (!go) canvasWait_ = true;
            return go;
        }
        if (name == "HIDE") {
            // getObject found: its CPlayable side (+0x140) hide (vt 0x8c); else getPlayable: its hide. more than one
            // item: [1] NOWAIT goes on, else +0x66 = 1
            const std::string n = at(list, 0, "CPlaylist::tick 0x10048e32 (the CXString of a null [0])");
            PlaylistUnitRisp* u = unit("CPlaylist::tick 0x10048e5a (vt 0x50 of a null unit)");
            if (u) {
                if (PlaylistItemRisp* o = u->getObject(n))
                    o->hide();
                else if (PlaylistItemRisp* pl = u->getPlayable(n))
                    pl->hide();
            }
            if (list.size() > 1 && list[1] == "NOWAIT") go = true;
            if (!go) canvasWait_ = true;
            return go;
        }
        if (name == "PLAYS" && unit_) {
            // [0] and [1] copied first; getPlayable([0]): none, a log line (toLog, write 0); found: addNotifier(this),
            // play([1]) (vt 0x28), +0x68 = 1, +0x5c = it. more than two items: [2] NOWAIT goes on and +0x68 = 0
            const std::string n = at(list, 0, "CPlaylist::tick 0x10048f58 (the CXString of a null [0])");
            const std::string param = at(list, 1, "CPlaylist::tick 0x10048f76 (the CXString of a null [1])");
            if (PlaylistItemRisp* pl = unit_->getPlayable(n)) {
                pl->addNotifier(this);
                pl->play(param);
                playWait_ = true;
                current_ = pl;
            }
            if (list.size() > 2 && list[2] == "NOWAIT") {
                go = true;
                playWait_ = false;
            }
            return go;
        }
        if (name == "PLAYA" && unit_) {
            // [0] the animation; +0x68 = 1; more than one item: [1] NOWAIT goes on and +0x68 = 0, else [1] is the
            // event; more than two: [1] once more (0x100491be push 1, not [2]), NOWAIT the same. getPlayable([0]):
            // none, a log line, +0x68 stays 1; found: its stop(true) (vt 0x30), addNotifier(this), with an event the
            // CAnimo's Play(event, 0) (vt 0xb0), else Play() (vt 0xb8); +0x5c = it
            const std::string n = at(list, 0, "CPlaylist::tick 0x10049125 (the CXString of a null [0])");
            std::string ev;
            playWait_ = true;
            if (list.size() > 1) {
                if (list[1] == "NOWAIT") {
                    go = true;
                    playWait_ = false;
                } else {
                    ev = list[1];
                }
            }
            if (list.size() > 2 && list[1] == "NOWAIT") {
                go = true;
                playWait_ = false;
            }
            if (PlaylistItemRisp* pl = unit_->getPlayable(n)) {
                if (!pl->isAnimo() && strictMode())
                    strictCrash("CPlaylist::tick 0x100492ae (a playable taken as a CAnimo6's +0x140 side)");
                pl->stop(true);
                pl->addNotifier(this);
                if (!ev.empty())
                    pl->animoPlay(ev, 0);
                else
                    pl->animoPlay();
                current_ = pl;
            }
            return go;
        }
        if (name == "ENTER" && unit_) {
            // setRetCode((toNumber([0]) - 1) | 0x100)
            unit_->setRetCode((script::toNumber(at(list, 0, "CPlaylist::tick 0x1004935f (toNumber of a null [0])")) - 1) |
                              0x100);
            return go;
        }
        if (name == "BACK" && unit_) {
            unit_->setRetCode(2);
            return go;
        }
        if ((name == "QUIT" || name == "EXIT") && unit_) {
            unit_->setRetCode(1);
            return go;
        }
        // any other name (or a command above with no unit) goes on to the next property
        return true;
    }

    PlaylistUnitRisp* unit(const char* fn) {
        if (!unit_ && strictMode()) strictCrash(fn);
        return unit_;
    }
    script::CnvFile* elements(const char* fn) {
        return elements_ ? live(elements_, fn) : nullptr;
    }
    std::vector<PlaylistNotifierRisp*>* notifiers(const char* fn) { return live(notifiers_, fn); }

    std::string file_;                                                     // +0x24
    engine::Engine* eng_ = nullptr;                                        // +0x44 the window
    PlaylistUnitRisp* unit_ = nullptr;                                     // +0x48
    std::shared_ptr<Shared<std::vector<PlaylistNotifierRisp*>>> notifiers_;  // +0x4c
    std::shared_ptr<Shared<script::CnvFile>> elements_;                    // +0x50
    int index_ = 0;                                                        // +0x54 the property
    script::CnvElement* element_ = nullptr;                                // +0x58
    PlaylistItemRisp* current_ = nullptr;                                  // +0x5c
    int f60_ = 0;                                                          // +0x60 (written, never read)
    bool playing_ = false;                                                 // +0x64
    bool paused_ = false;                                                  // +0x65
    bool canvasWait_ = false;                                              // +0x66
    bool delayWait_ = false;                                               // +0x67
    bool playWait_ = false;                                                // +0x68
    int delay_ = 0;                                                        // +0x6c
    std::string last_;                                                     // +0x70
    std::string dir_;                                                      // the folder load reads from
};

}  // namespace

std::unique_ptr<PlaylistRisp> makePlaylistRisp(engine::Engine& eng, PlaylistUnitRisp* unit, const std::string& dir) {
    return std::make_unique<Playlist>(eng, unit, dir);
}

}
