#include "engine/state/savestate.h"

#include "engine/state/thumb.h"

#include "engine/input.h"
#include "engine/runtime.h"
#include "objects/behaviour.h"
#include "objects/object_state.h"
#include "platform/jobs.h"
#include "platform/savezip.h"
#include "platform/vfs.h"
#include "script/interp.h"
#include "script/xstring.h"

#include <SDL3/SDL_timer.h>

#include <cstdlib>
#include <ctime>

namespace bloomoo::engine::state {

namespace {

std::string tickStepText() {
    const char* e = std::getenv("BLOOMOO_TICKSTEP_MS");
    return e ? e : "";
}

// HEAD, version 1: what the start needs before any object exists
void saveHead(SaveCtx& c, Writer& w) {
    Runtime& rt = c.rt;
    SceneBase* app = rt.app();
    SceneBase* ep = rt.currentEpisode();
    SceneBase* sc = rt.currentScene();
    w.str(game().key);
    w.str(app->name());
    w.str(ep ? ep->name() : std::string());
    w.str(sc ? sc->name() : std::string());
    w.i32(app->tempsAtInit);
    w.i32(ep ? ep->tempsAtInit : 0);
    w.i32(sc ? sc->tempsAtInit : 0);
    // GetTickCount's step is the run's (BLOOMOO_TICKSTEP_MS): a state loads into a run of the same step
    w.str(tickStepText());
    if (!ep || !sc) c.notSerialized("a game with no current scene");
    if (app->binary) c.notSerialized("a binary application (application.bin)");
}

bool readHead(const Section& s, Opened& out, Refusal& why) {
    std::vector<uint8_t> data = s.data;
    if (!Registry::get().migrate(Registry::sectionKey(kHead), "HEAD part", s.version, Registry::get().findSection(kHead)->version, data, why)) return false;
    Reader r(data);
    std::string key = r.str();
    out.app = r.str();
    out.episode = r.str();
    out.scene = r.str();
    out.appTemps = r.i32();
    out.episodeTemps = r.i32();
    out.sceneTemps = r.i32();
    std::string step = r.str();
    if (!r.done()) return why.set(Refusal::Corrupt, "the state is cut short: HEAD");
    if (key != out.file.meta.game) return why.set(Refusal::Corrupt, "the state is damaged: two games named");
    if (step != tickStepText())
        return why.set(Refusal::GameChanged, "this state was saved with BLOOMOO_TICKSTEP_MS=" + (step.empty() ? std::string("(unset)") : step) +
                                                 ", this run has " + (tickStepText().empty() ? std::string("(unset)") : tickStepText()));
    return true;
}

// CNVS, version 1: the files the scene tree is made from, each as {path, size, fnv64}: the application's def and
// the cnv of the application, the episode and the scene
std::vector<std::string> cnvFiles(Runtime& rt, const std::string& def) {
    std::vector<std::string> v{def};
    for (SceneBase* s : {(SceneBase*)rt.app(), rt.currentEpisode(), rt.currentScene()})
        if (s) v.push_back(s->cnvPath());
    return v;
}

void saveCnvs(SaveCtx& c, Writer& w) {
    std::vector<std::string> files = cnvFiles(c.rt, c.rt.defPath);
    w.u32((uint32_t)files.size());
    for (auto& f : files) refOf(f).save(w);
}

bool checkCnvs(const Section& s, Refusal& why, bool& changed) {
    std::vector<uint8_t> data = s.data;
    if (!Registry::get().migrate(Registry::sectionKey(kCnvs), "CNVS part", s.version, Registry::get().findSection(kCnvs)->version, data, why)) return false;
    Reader r(data);
    uint32_t n = r.u32();
    for (uint32_t i = 0; i < n && !r.bad; i++) {
        FileRef f = FileRef::load(r);
        if (!r.bad && !sameRef(f)) changed = true;
    }
    if (!r.done()) return why.set(Refusal::Corrupt, "the state is cut short: CNVS");
    return true;
}

// VARS and OBJS, version 1: a record per object of the section's types, in the tree's order:
//   str path, str type, u32 type version, u32 length + the object's own block (CMC_Object's fields), u32 length +
//   the type's block
void saveObjects(SaveCtx& c, Writer& w, uint32_t section) {
    const Registry& reg = Registry::get();
    Writer body;
    uint32_t count = 0;
    for (auto& [path, o] : c.index.list) {
        const TypeIo* t = reg.typeOf(*o);
        if (!t) {
            // counted with the objects' section, once
            if (section == kObjs) c.notSerialized(objects::typeToString(o->type()) + ": " + path);
            continue;
        }
        if (t->section != section) continue;
        Writer base, own;
        StateIo<objects::Object>::save(c, base, *o);
        t->save(c, own, *o);
        body.str(path);
        body.str(t->name);
        body.u32(t->version);
        body.bytes(base.b);
        body.bytes(own.b);
        count++;
    }
    w.u32(count);
    w.raw(body.b.data(), body.b.size());
}

void loadObjects(LoadCtx& c, Reader& r, uint32_t section) {
    const Registry& reg = Registry::get();
    uint32_t count = r.u32();
    std::unordered_map<const objects::Object*, bool> got;
    for (uint32_t i = 0; i < count && !r.bad; i++) {
        std::string path = r.str(), type = r.str();
        uint32_t version = r.u32();
        std::vector<uint8_t> base = r.bytes(), own = r.bytes();
        if (r.bad) return;
        auto it = c.index.byPath.find(path);
        if (it == c.index.byPath.end()) {
            // a type that knows how its run time objects are made makes it now
            const TypeIo* maker = reg.typeNamed(type);
            if (maker && maker->make && maker->make(c, path, own, version)) {
                c.index.build(c.rt);
                it = c.index.byPath.find(path);
            }
        }
        if (it == c.index.byPath.end()) {
            // the scripts' files are the saved ones (CNVS): what the start did not make, a script made. on changed
            // scripts it may be one they no longer make: passed over
            if (!c.dataChanged) c.notSerialized("an object made at run time (" + type + ": " + path + ")");
            continue;
        }
        objects::Object& o = *it->second;
        const TypeIo* t = reg.typeOf(o);
        if (!t || t->name != type || t->section != section) {
            // changed scripts made it another type: it stays as they made it
            if (c.dataChanged) continue;
            c.why.set(Refusal::GameChanged, "this state has " + path + " as " + type + ", which it no longer is");
            return;
        }
        if (!reg.migrate(Registry::typeKey(type), type + " (" + path + ")", version, t->version, own, c.why)) return;
        Reader rb(base), ro(own);
        // (the base block begins with the object's type number: another one now, by changed scripts, stays as made)
        if (c.dataChanged) {
            Reader peek(base);
            if (peek.i32() != (int32_t)o.type()) continue;
        }
        got[&o] = true;
        StateIo<objects::Object>::load(c, rb, o);
        t->load(c, ro, o);
        if (!rb.done() || !ro.done()) {
            c.why.set(Refusal::Corrupt, "the state is damaged: " + type + " " + path + " does not read to its end");
            return;
        }
    }
    // what the start made and the state does not have, a script had removed (or changed scripts made it new: it
    // keeps its start)
    if (c.dataChanged) return;
    for (auto& [path, o] : c.index.list) {
        const TypeIo* t = reg.typeOf(*o);
        if (t ? t->section == section && !got.count(o) : section == kObjs)
            c.notSerialized(t ? "an object removed at run time (" + t->name + ": " + path + ")" : objects::typeToString(o->type()) + ": " + path);
    }
}

// GAME, version 1: u32 count, then per block: str name, u32 version, u32 length + bytes. a block of another game
// or one this build does not know refuses the load: it is that game's state
void saveGame(SaveCtx& c, Writer& w) {
    Writer body;
    uint32_t count = 0;
    for (auto& g : Registry::get().games()) {
        if (!g.game.empty() && g.game != game().key) continue;
        Writer own;
        g.save(c, own);
        body.str(g.name);
        body.u32(g.version);
        body.bytes(own.b);
        count++;
    }
    w.u32(count);
    w.raw(body.b.data(), body.b.size());
}

void loadGame(LoadCtx& c, Reader& r) {
    uint32_t count = r.u32();
    std::vector<std::string> seen;
    for (uint32_t i = 0; i < count && !r.bad; i++) {
        std::string name = r.str();
        uint32_t version = r.u32();
        std::vector<uint8_t> own = r.bytes();
        if (r.bad) return;
        const GameIo* io = nullptr;
        for (auto& g : Registry::get().games())
            if (g.name == name && (g.game.empty() || g.game == game().key)) io = &g;
        if (!io) {
            c.why.set(Refusal::UnknownSection, "this state has a part this build does not know (GAME " + name + ")");
            return;
        }
        if (!Registry::get().migrate(Registry::gameKey(name), "GAME " + name, version, io->version, own, c.why)) return;
        Reader ro(own);
        io->load(c, ro);
        if (!ro.done()) {
            c.why.set(Refusal::Corrupt, "the state is damaged: GAME " + name + " does not read to its end");
            return;
        }
        seen.push_back(name);
    }
    // a block this build writes and the state lacks: the state is of before it, and has no values for it
    for (auto& g : Registry::get().games())
        if ((g.game.empty() || g.game == game().key) && std::find(seen.begin(), seen.end(), g.name) == seen.end())
            c.why.set(Refusal::Corrupt, "the state lacks its GAME " + g.name + " part");
}

}

void registerHeadState(Registry& reg) {
    SectionIo head;
    head.tag = kHead;
    head.beforeStart = true;
    head.save = saveHead;
    reg.section(std::move(head));
    SectionIo cnvs;
    cnvs.tag = kCnvs;
    cnvs.beforeStart = true;
    cnvs.save = saveCnvs;
    reg.section(std::move(cnvs));
}

void registerObjectSections(Registry& reg) {
    for (uint32_t tag : {kVars, kObjs}) {
        SectionIo s;
        s.tag = tag;
        // CMC_Object's block is the sections' own version (objects/object_state.h)
        s.version = kObjectBlock;
        s.save = [tag](SaveCtx& c, Writer& w) { saveObjects(c, w, tag); };
        s.load = [tag](LoadCtx& c, Reader& r) { loadObjects(c, r, tag); };
        reg.section(std::move(s));
    }
}

void registerGameSection(Registry& reg) {
    SectionIo s;
    s.tag = kGame;
    s.optional = true;
    s.save = saveGame;
    s.load = loadGame;
    reg.section(std::move(s));
}

bool savable(Runtime& rt, Refusal& why) {
    if (!rt.app() || rt.passCount == 0) return why.set(Refusal::Busy, "no game is running");
    if (rt.quitPosted || rt.app()->exitRequested) return why.set(Refusal::Busy, "the game is ending");
    if (rt.held() || !platform::jobsIdle() || !platform::vfs().idle()) return why.set(Refusal::Busy, "the game is loading");
    if (objects::scriptsSuspended()) return why.set(Refusal::Busy, "a state is being loaded");
    if (objects::Behaviour::hopPending()) return why.set(Refusal::Busy, "a script is running");
    for (auto& [key, busy] : Registry::get().quiets())
        if (key.empty() || key == game().key)
            if (std::string w = busy(rt); !w.empty()) return why.set(Refusal::Busy, w);
    return true;
}

bool settle(int ms) {
#ifndef __EMSCRIPTEN__
    for (int i = 0; i < ms && !(platform::jobsIdle() && platform::vfs().idle()); i++) SDL_Delay(1);
#else
    (void)ms;
#endif
    return platform::jobsIdle() && platform::vfs().idle();
}

static std::function<bool(CursorPicture&)>& cursorCapture() {
    static std::function<bool(CursorPicture&)> f;
    return f;
}
void setCursorCapture(std::function<bool(CursorPicture&)> capture) { cursorCapture() = std::move(capture); }
static std::function<bool(std::vector<uint8_t>&, int&, int&)>& screenshotCapture() {
    static std::function<bool(std::vector<uint8_t>&, int&, int&)> f;
    return f;
}
void setScreenshotCapture(std::function<bool(std::vector<uint8_t>& rgb, int& w, int& h)> capture) { screenshotCapture() = std::move(capture); }

bool save(SaveCtx& c, Saved& out) {
    Runtime& rt = c.rt;
    if (!savable(rt, c.why)) return false;
    // what this pass took out of its container is freed first thing in the next one (Runtime::frame), before
    // anything reads it: freed here, the state has no such object and the run goes on the same
    rt.graveyard.clear();
    c.index.build(rt);
    File f;
    f.meta.game = game().key;
    f.meta.savedAt = c.savedAt >= 0 ? c.savedAt : (int64_t)std::time(nullptr);
    f.meta.scene = rt.currentScene() ? rt.currentScene()->name() : std::string();
    f.meta.gameMs = rt.clock().now();
    f.meta.passCount = rt.passCount;
    f.meta.engineVersion = std::to_string(kFormat);
    f.meta.release = runRelease();
    f.meta.hasMouse = true;
    f.meta.mouseX = rt.input().mouseX();
    f.meta.mouseY = rt.input().mouseY();
    for (auto& s : Registry::get().sections()) {
        Writer w;
        if (s.save) s.save(c, w);
        // a refusal that is no missing serializer ends it; the missing ones are all listed
        if (c.why && c.why.kind != Refusal::NotSerialized) return false;
        Section sec;
        sec.tag = s.tag;
        sec.version = s.version;
        sec.optional = s.optional;
        sec.data = std::move(w.b);
        out.sizes.push_back({tagName(s.tag), sec.data.size()});
        f.sections.push_back(std::move(sec));
    }
    // a section the others filled writes itself now
    for (size_t i = 0; i < Registry::get().sections().size(); i++)
        if (auto& s = Registry::get().sections()[i]; s.saveLast) {
            Writer w;
            s.saveLast(c, w);
            f.sections[i].data = std::move(w.b);
            out.sizes[i].second = f.sections[i].data.size();
        }
    if (c.why) return false;
    out.rawSize = packBin(f.sections).size();
    if (c.saves && !platform::vfs().saveDir().empty()) {
        f.hasSaves = true;
        for (auto& file : platform::savezip::folderFiles(platform::vfs().saveDir())) f.saves.push_back({file.path, file.data});
    }
    if (!c.pictures) {
        out.zip = packZip(f, c.deflate);
        return true;
    }
    // the picture at the save, for a list of states
    f.thumb = thumbOf(rt.screen);
    // the cursor as it is shown, for the load's dim (no part of the state)
    if (CursorPicture cp; cursorCapture() && cursorCapture()(cp))
        if (std::string webp = cursorWebp(cp.rgba, cp.w, cp.h); !webp.empty()) {
            f.cursor = std::move(webp);
            f.meta.hasCursor = true;
            f.meta.cursorX = cp.x, f.meta.cursorY = cp.y, f.meta.cursorHotX = cp.hotX, f.meta.cursorHotY = cp.hotY;
        }
    // the picture without the cursor, the load's dim drawn from it (no part of the state either)
    if (std::vector<uint8_t> rgb; screenshotCapture()) {
        int w = 0, h = 0;
        if (screenshotCapture()(rgb, w, h)) f.screenshot = screenshotWebp(rgb, w, h);
    }
    out.zip = packZip(f);
    return true;
}

bool open(const std::string& zip, const std::string& gameKey, Opened& out, Refusal& why) {
    if (!readZip(zip, gameKey, out.file, why)) return false;
    const Registry& reg = Registry::get();
    for (auto& s : out.file.sections) {
        const SectionIo* io = reg.findSection(s.tag);
        if (!io) {
            if (s.optional) continue;
            return why.set(Refusal::UnknownSection, "this state has a part this build does not know (" + tagName(s.tag) + ")");
        }
        if (s.version > io->version)
            return why.set(Refusal::Newer, "this state's " + tagName(s.tag) + " part is of version " + std::to_string(s.version) +
                                               ", newer than this build's " + std::to_string(io->version));
    }
    for (auto& io : reg.sections())
        if (!io.optional && !out.file.find(io.tag)) return why.set(Refusal::Corrupt, "the state is cut short: no " + tagName(io.tag) + " part");
    if (!readHead(*out.file.find(kHead), out, why)) return false;
    return checkCnvs(*out.file.find(kCnvs), why, out.dataChanged);
}

bool start(LoadCtx& c, const std::string& defPath, const Opened& st) {
    Runtime& rt = c.rt;
    const Registry& reg = Registry::get();
    if (st.dataChanged) c.dataChanged = true;
    // no script runs from here to the end: the scene is made from its files, its state comes from the sections
    struct Suspend {
        Suspend() { objects::suspendScripts(true); }
        ~Suspend() { objects::suspendScripts(false); }
    } suspend;
    // (the pictures the boot reads are there for the parts that draw them again: Resources::holdImgs)
    struct Hold {
        Runtime& rt;
        explicit Hold(Runtime& rt) : rt(rt) { rt.resources().holdImgs(true); }
        ~Hold() { rt.resources().holdImgs(false); }
    } hold(rt);
    if (!rt.bootAt(defPath, st.episode, st.scene, {st.appTemps, st.episodeTemps, st.sceneTemps}))
        return c.why.set(Refusal::GameChanged, "this state names the scene " + st.episode + "/" + st.scene + ", which the game no longer has");
    if (timeMark) timeMark("boot at the scene");
    c.index.build(rt);
    c.file = &st.file;
    for (auto& io : reg.sections()) {
        if (io.beforeStart) continue;
        const Section* s = st.file.find(io.tag);
        if (!s) continue;  // an optional one the state does not have
        std::vector<uint8_t> data = s->data;
        if (!reg.migrate(Registry::sectionKey(io.tag), tagName(io.tag) + " part", s->version, io.version, data, c.why)) return false;
        Reader r(data);
        io.load(c, r);
        if (timeMark) timeMark(("part " + tagName(io.tag)).c_str());
        if (c.why && c.why.kind != Refusal::NotSerialized) return false;
        if (!c.why && !r.done()) return c.why.set(Refusal::Corrupt, "the state is damaged: its " + tagName(io.tag) + " part does not read to its end");
    }
    if (c.why) return false;
    // the full picture, from the objects as they are now; the redraw counter stays the saved one. under the refresh
    // regions (strict risp / riu) the picture is game state, which the next passes only draw their regions on: it
    // waits for frames still decoding (else the scene's still parts, never invalidated, would stay unpainted)
    int32_t counter = rt.canvas().refreshCounter;
    rt.composeNow(gfx::regionsActive());
    if (timeMark) timeMark("redraw");
    rt.canvas().refreshCounter = counter;
    for (auto& f : c.afterRedraw) f();
    return true;
}

bool placeMouse(Input& in, const Meta& m) {
    if (!m.hasMouse) return false;
    in.placeMouse(m.mouseX, m.mouseY);
    if (in.warpCursor) in.warpCursor(m.mouseX, m.mouseY);
    return true;
}

}
