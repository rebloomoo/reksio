#pragma once
// who writes what of a save state.
//
// every class writes its own part, in a file next to its code (foo.cpp -> foo_state.cpp, a game's split file
// foo_ric.cpp -> foo_state_ric.cpp), as a specialization of StateIo:
//
//     // foo.h
//     #include "engine/state/io.h"
//     class Foo : public Object { friend struct engine::state::StateIo<Foo>; ... };
//
//     // foo_state.cpp
//     template <> struct StateIo<objects::Foo> {
//         static void save(SaveCtx& c, Writer& w, const objects::Foo& o);   // every field the start does not make
//         static void load(LoadCtx& c, Reader& r, objects::Foo& o);         // the same fields, the same order
//     };
//     void registerFooState(Registry& r) { r.type<objects::Foo>("FOO", 1, kObjs); }
//
// and state/all.cpp calls registerFooState. a type is found by the object's exact class: a class derived from Foo
// with no entry of its own is not saved as a Foo, the save refuses ("not yet serialized: ...").
//
// a new field: write it last in save, read it in load, raise the version, and register how the old block becomes
// the new one: r.migrateType("FOO", 1, fn) turns a version 1 block into a version 2 block (the new field gets the
// value a fresh start gives it, and the function says why that is exact for every old state; when it is not, set
// the refusal in it). a load runs the chain k -> k+1 -> ... up to the build's version, then StateIo::load.
// the one migration that is not exact and does not refuse (old states keep loading): ANIMO 1 -> 2,
// riu's rleViewDecoded_ off for every player, wrong only for one whose last Set was onto its drawn frame, until its
// next Set (objects/animo_state.cpp); it touches strict mode's packed alpha reads only
// sections work the same (section, migrateSection). a game's statics that belong to no object go into the GAME
// section as a block per file (game)
#include "engine/state/bytes.h"
#include "engine/state/container.h"
#include "engine/state/io.h"

#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <typeindex>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace bloomoo::objects {
class Object;
}
namespace bloomoo::gfx {
class Drawable;
}

namespace bloomoo::engine {
class Runtime;
}

namespace bloomoo::engine::state {

// the sections, in load order
constexpr uint32_t kHead = tagOf("HEAD");
constexpr uint32_t kCnvs = tagOf("CNVS");
constexpr uint32_t kVars = tagOf("VARS");
constexpr uint32_t kObjs = tagOf("OBJS");
constexpr uint32_t kUnit = tagOf("UNIT");
constexpr uint32_t kSndp = tagOf("SNDP");
constexpr uint32_t kTimr = tagOf("TIMR");
constexpr uint32_t kCall = tagOf("CALL");
constexpr uint32_t kGfx = tagOf("GFX ");
constexpr uint32_t kGame = tagOf("GAME");
constexpr uint32_t kInpt = tagOf("INPT");
constexpr uint32_t kRand = tagOf("RAND");
constexpr uint32_t kClok = tagOf("CLOK");
constexpr uint32_t kAudi = tagOf("AUDI");

// what the main loop keeps outside the engine and a state holds too (platform/app_main.cpp fills it before a save
// and takes it back after a load)
struct HostLoop {
    bool headless = false;
    int32_t frame = 0;          // frames presented; a scripted run's input goes by it
    uint32_t fixedClock = 0;    // the headless run's clock
    uint32_t gameClock = 0;     // the shown game's
    double pacerOwed = 0;       // PassPacer
    double owed = 0;            // the vblank pacing's game time owed
    uint32_t vblankGap = 0;     // VblankPacer
    uint32_t vblankFlipDone = 0;
    // load only: the game's clock as the save had it (CLOK's first field, Runtime::clock().now())
    uint32_t now = 0;
    // the loop's clock a loaded game goes on from, the engine's own part (ahead: what the passes after a frame's first
    // and fast forward skipped) taken off the saved time: the game's clock answers the saved time whatever kind of run
    // saved it. before, the clock was picked by the state's headless flag (fixedClock or gameClock), and a save wrote
    // the flag of the state its run had loaded, not its own: a run on the fixed clock that loaded a shown game's state
    // and saved wrote "shown" with a gameClock it never moved (1000), a shown game that loaded such a run's state and
    // saved wrote "headless" with its frame count's clock. loaded, the game's clock stood seconds before the saved
    // one, and the vblank of the last flip (vblankFlipDone) that far ahead: the next pass waited for it, longer than
    // the loop ever owes (1000 ms), and no pass ran again
    uint32_t loopClock(uint32_t ahead) const { return now - ahead; }
};

// every object alive, each under its path: the names of its containers from the application down and its own,
// joined by '/' ("GAME/PRZYGODA/MENUSLOTY/BTN"); an object a container holds under a name another one of it has
// gets "#2", "#3" after it. the order is the containers' own, the application first
struct ObjectIndex {
    std::vector<std::pair<std::string, objects::Object*>> list;
    std::unordered_map<const objects::Object*, std::string> paths;
    std::unordered_map<std::string, objects::Object*> byPath;
    std::unordered_map<const gfx::Drawable*, std::string> drawables;
    // objects/gfx_state.cpp drawableId's lookups (the first object of the list that is the drawable, the first that
    // holds it), made at its first call after a build: not a walk of the whole list for each drawable a save names
    std::unordered_map<const gfx::Drawable*, std::string> asDrawable, asHeld;
    bool drawableLookups = false;
    void build(Runtime& rt);
};

struct Ctx {
    Ctx(Runtime& rt, HostLoop& host) : rt(rt), host(host) {}
    Runtime& rt;
    HostLoop& host;
    ObjectIndex index;
    Refusal why;
    // every thing with no serializer yet, all of them (the first one is why's text too)
    std::vector<std::string> missing;
    // what a part works out once for the whole save or load and other parts ask it for (the sound players' names),
    // under the part's own key
    std::map<std::string, std::shared_ptr<void>> scratch;
    // a load on game data that is not the state's (Opened::dataChanged, a file ref or a behaviour's code found other
    // on the way): from then on what
    // the start makes otherwise than the state has is the changed data's, not a part with no serializer, and stays
    // as the start made it. a save never sets it
    bool dataChanged = false;
    // false when dataChanged (nothing then): a load or save that cannot be whole
    void notSerialized(const std::string& what);
    bool ok() const { return !why; }
    // an object as its path, "" for null; one that is not in the tree is not yet serialized
    std::string pathOf(const objects::Object* o);
    // a graphics object as its owner's path, "" for null, "?" for one no object of the tree answers for
    std::string pathOfDrawable(const gfx::Drawable* d);
};

struct SaveCtx : Ctx {
    using Ctx::Ctx;
    // the pictures beside the state (thumb.webp, cursor.webp, screenshot.webp): none for the tas tools' states, which
    // keep only the game (a movie's start state, the rewind ring, the slots)
    bool pictures = true;
    // the screen under the refresh regions (gfx/canvas_state.cpp): the tas tools' ring and slots keep it beside the
    // state instead (platform/tas.h Point::screen), which is quicker to take every 30 passes than to pack
    bool screen = true;
    // the save folder's files in the zip (File::saves): off for the tas tools' points and starts, whose blob holds the
    // folder beside the state (platform/tas.h stateBlob)
    bool saves = true;
    // state.json's savedAt and the zip's file times (unix seconds), -1 the wall clock's now: a tas keyframe's are the
    // game's pinned time, so the same pass gives the same bytes on every run
    int64_t savedAt = -1;
    // the zip's entries deflated: off for a tas ring point (memory only; a deflate every 30 passes held the frame).
    // with pictures it is always deflated
    bool deflate = true;
};

struct LoadCtx : Ctx {
    using Ctx::Ctx;
    // the state being loaded (g1b object model: the object set's part reads the objects' records ahead of them)
    const File* file = nullptr;
    // the objects' records read ahead of their sections (state/objectset.h recordOf)
    std::shared_ptr<struct Ahead> ahead;
    // the objects the load made or made again (a maker, a clone, a class instance, a CNVLOADER file, a behaviour's
    // parse): the start has no word on them, so their load compares nothing with it
    std::unordered_set<const objects::Object*> made;
    bool wasMade(const objects::Object* o) const { return made.count(o) > 0; }
    // a file the state names: dataChanged from here on when it is not the saved one
    // (each file is read and hashed once a load: ric MAGIC's 2000 spell clones name the same two .ann, magicload
    // 2026-11-19. the load writes no file)
    void noteFile(const FileRef& ref) {
        auto it = sameFiles.find(ref);
        if (it == sameFiles.end()) it = sameFiles.insert({ref, sameRef(ref)}).first;
        if (!it->second) dataChanged = true;
    }
    struct RefLess {
        bool operator()(const FileRef& a, const FileRef& b) const {
            return std::tie(a.path, a.size, a.fnv, a.overlay) < std::tie(b.path, b.size, b.fnv, b.overlay);
        }
    };
    std::map<FileRef, bool, RefLess> sameFiles;
    // a real load lets go of every key and mouse button the state holds (the hands are not where they were): an
    // up for each as the device tells it, after INPT is in. a replay that feeds the saved run's input on clears it
    bool releaseHeld = true;
    // a path back to its object; "" is null. one the game no longer has refuses the load
    objects::Object* object(const std::string& path);
    // for what has no serializer yet but is told apart: the fresh start made it as the state has it, or the load
    // refuses ("not yet serialized: WHAT"). never a silent difference
    void sameAsStart(const std::string& what, const std::string& saved, const std::string& fresh);
    // what a record's load leaves for after every record is loaded: a link to something a later record makes (a
    // structure's fields that are a database row's). the LINK section runs them in order
    std::vector<std::function<void(LoadCtx&)>> links;
    // what the load's own redraw of the full picture writes on an object and the state has otherwise (the frame an
    // animation drew last: a save may come before the redraw of its pass): put back after that redraw
    std::vector<std::function<void()>> afterRedraw;
    // a pointer that is not known before the links run: the address standing in for it and what it names
    // (objects/structure_state.h)
    std::deque<std::pair<char, std::string>> standIns;
};

// a block of version k into one of version k + 1
using Migration = std::function<void(Reader& old, Writer& out, Refusal& why)>;

struct SectionIo {
    uint32_t tag = 0;
    uint32_t version = 1;
    bool optional = false;
    // read before the game is started again (HEAD, CNVS): load gets no objects
    bool beforeStart = false;
    std::function<void(SaveCtx&, Writer&)> save;
    std::function<void(LoadCtx&, Reader&)> load;
    // for a section that is read before the ones that fill it at a save (PIXL: the objects name their pixel
    // buffers while they are written, and need them back first): called after every section's save, its bytes
    // are the section's
    std::function<void(SaveCtx&, Writer&)> saveLast;
};

struct TypeIo {
    std::string name;
    uint32_t version = 1;
    uint32_t section = kObjs;  // kVars or kObjs
    std::function<void(SaveCtx&, Writer&, const objects::Object&)> save;
    std::function<void(LoadCtx&, Reader&, objects::Object&)> load;
    // for a type whose objects scripts make (CLONE, CLASS NEW, @ temporaries): the object of a record the start
    // did not make, made again and put into its container, from the record's path and the type's block (at its
    // saved version). null: such a record refuses the load. set with Registry::maker
    std::function<objects::Object*(LoadCtx&, const std::string& path, const std::vector<uint8_t>& block, uint32_t version)> make;
    // g1b object model (state/objectset.h)
    // an object the start made and the state does not have (a script removed it): taken out of its container and
    // of whatever else lists it, and destroyed. false refuses the load. unset: dropObject. set with Registry::remover
    std::function<bool(LoadCtx&, objects::Object&)> remove;
    // an object that is there (the start's or a made one), before any field is loaded: what it made in the tree
    // itself (a behaviour's temp_N, a database's cursor) brought to the saved form, from the type's block. set with
    // Registry::shaper
    std::function<void(LoadCtx&, objects::Object&, const std::vector<uint8_t>& block, uint32_t version)> shape;
    // the same object before anything is made or removed: what it made in the tree and the state has another way
    // is taken out first, so no name of the start's stands in a saved one's way (block null: the state has no
    // such object). set with Registry::unshaper
    std::function<void(LoadCtx&, objects::Object&, const std::vector<uint8_t>* block, uint32_t version)> unshape;
    // the objects an object of this type holds itself, in no container (a structure's fields): each with its name
    // inside the holder. the index gives them the path HOLDER/NAME, so a pointer to one is a path like any other;
    // they are no records of their own: the holder's block has their fields. set with Registry::inner
    std::function<void(const objects::Object&, std::vector<std::pair<std::string, objects::Object*>>& out)> inner;
};

// a game's block of the GAME section
struct GameIo {
    std::string name;   // the file it belongs to ("rooms_ric")
    std::string game;   // the game's key, "" for every game
    uint32_t version = 1;
    std::function<void(SaveCtx&, Writer&)> save;
    std::function<void(LoadCtx&, Reader&)> load;
};

class Registry {
public:
    // everything state/all.cpp lists, made once
    static Registry& get();

    void section(SectionIo s);
    void migrateSection(uint32_t tag, uint32_t from, Migration m);
    template <class T>
    void type(const std::string& name, uint32_t version, uint32_t section) {
        TypeIo t;
        t.name = name;
        t.version = version;
        t.section = section;
        t.save = [](SaveCtx& c, Writer& w, const objects::Object& o) { StateIo<T>::save(c, w, static_cast<const T&>(o)); };
        t.load = [](LoadCtx& c, Reader& r, objects::Object& o) { StateIo<T>::load(c, r, static_cast<T&>(o)); };
        addType(std::type_index(typeid(T)), std::move(t));
    }
    // the same for a class its file keeps to itself: the file gives typeid and the two functions (w2 newton)
    void addType(std::type_index t, TypeIo io);
    void migrateType(const std::string& name, uint32_t from, Migration m);
    void maker(const std::string& name, decltype(TypeIo::make) make);
    void remover(const std::string& name, decltype(TypeIo::remove) remove);
    void shaper(const std::string& name, decltype(TypeIo::shape) shape);
    void unshaper(const std::string& name, decltype(TypeIo::unshape) unshape);
    void inner(const std::string& name, decltype(TypeIo::inner) inner);
    // a condition of a legal save point that a game's code knows (a physics step under way, a lock held): the
    // function answers "" when quiet, else why not. game: the game's key, "" for every game
    void quiet(const std::string& game, std::function<std::string(Runtime&)> busy) { quiet_.push_back({game, std::move(busy)}); }
    const std::vector<std::pair<std::string, std::function<std::string(Runtime&)>>>& quiets() const { return quiet_; }
    void game(GameIo g);
    void migrateGame(const std::string& name, uint32_t from, Migration m);

    const std::vector<SectionIo>& sections() const { return sections_; }
    const SectionIo* findSection(uint32_t tag) const;
    const TypeIo* typeOf(const objects::Object& o) const;
    const TypeIo* typeNamed(const std::string& name) const;
    const std::vector<GameIo>& games() const { return games_; }
    // a block of version `from` brought to `to` through the chain registered under key; false with why when a
    // step is missing or the block is newer than this build
    bool migrate(const std::string& key, const std::string& what, uint32_t from, uint32_t to, std::vector<uint8_t>& data, Refusal& why) const;
    static std::string sectionKey(uint32_t tag) { return "section " + tagName(tag); }
    static std::string typeKey(const std::string& name) { return "type " + name; }
    static std::string gameKey(const std::string& name) { return "game " + name; }

private:
    std::vector<SectionIo> sections_;
    std::unordered_map<std::type_index, TypeIo> types_;
    std::vector<GameIo> games_;
    std::vector<std::pair<std::string, std::function<std::string(Runtime&)>>> quiet_;
    std::map<std::pair<std::string, uint32_t>, Migration> migrations_;
};

// state/all.cpp: every register function of the build
void registerAll(Registry& r);

}
