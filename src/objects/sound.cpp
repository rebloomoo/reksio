#include "objects/sound.h"

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/paths.h"
#include "objects/archive.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/sequence.h"
#include "script/cnv.h"
#include "script/interp.h"

namespace bloomoo::objects {

// CMC_Sound::CMC_Sound 0x10005d58: FILENAME, PRELOAD (+0x50), FLUSHAFTERPLAYED (+0x51), then
// initSound
Sound::Sound(Container* c, const script::CnvElement* e) : Object(c, e ? e->name : "", TSound) {
    if (!e) {
        // the clone / temp form: a CSound4 of its own, no file yet
        if (auto* en = eng()) {
            player_ = std::make_shared<engine::SoundPlayer>(en->clock(), en->mixer(), &en->sounds());
            listen();
        }
        return;
    }
    preload_ = e->getBool("PRELOAD");
    flush_ = e->getBool("FLUSHAFTERPLAYED");
    initSound(e->get("FILENAME"), preload_, flush_);
    initHandlers(c, e);
}

// initSound 0x10005565: in a scene (type 0x3ea) the default unit's resources (CUnit6 +0x84)
// are asked for getWAVPath 0x10003049 of the name (get 0x10004f66, use count + 1); a miss, or
// a container that is not a scene, makes CSound4(window, path, FLUSHAFTERPLAYED, PRELOAD)
// 0x10002ce3 (at 0x1008a723: the file decoded at once only with PRELOAD), added to the
// resources in a scene; then this object listens to it (addNotifier 0x100053f8). a shared
// CSound4 keeps the flags of the SOUND that made it and tells every SOUND that listens
void Sound::initSound(const std::string& name, bool preload, bool flush) {
    file_ = name;
    auto* en = eng();
    if (!en) return;
    // riu's CMC_Sound(CWindow*, CMC_Scene*, CMElement*) 0x1006b280 asks the scene's unit (getUnit, vt 0x7c) whatever
    // the container is
    bool scene = (container_ && container_->type() == TScene) || engine::game().soundObjOps;
    std::string path = engine::resolveSoundFX(name);
    if (scene) player_ = std::static_pointer_cast<engine::SoundPlayer>(unitResources(*en).get(path, 'S'));
    if (!player_) {
        player_ = std::make_shared<engine::SoundPlayer>(en->clock(), en->mixer(), &en->sounds());
        player_->fileName = path;
        // CSound4 opens the getWAVPath path (GetSoundFXFullPath 0x10004322: the wavs folder)
        auto pcm = name.empty() ? nullptr : en->resources().sound(path);
        if (preload) player_->setData(pcm);
        else player_->setFile(pcm);
        player_->setFlushAfterPlayed(flush);
        if (scene) unitResources(*en).add(path, 'S', player_);
    }
    listen();
}

// CMC_Sound::onPlayableStarted 0x1000727a / Finished 0x1000628f / Resumed 0x10004697
void Sound::listen() {
    // trace diffs (BLOOMOO_SOUNDENDS): the original's finishes are listed by this name
    if (player_->traceName.empty()) player_->traceName = name_;
    player_->addNotifier(this, notifier());
}

std::function<void(int)> Sound::notifier() {
    std::weak_ptr<int> alive = alive_;
    return [this, alive](int code) {
        if (alive.expired()) return;
        // each tests its +0x34 flag first ([3] / [4] / [5])
        if (code == 1) { if (signalFlag("ONSTARTED")) onSignal("ONSTARTED"); }
        else if (code == 3) { if (signalFlag("ONFINISHED")) onSignal("ONFINISHED"); }
        else if (code == 4) { if (signalFlag("ONRESUMED")) onSignal("ONRESUMED"); }
    };
}

// the dll leaves its notifier on a CSound4 another SOUND still uses (it would dangle); here
// it is taken off. ~CMC_Sound 0x1008a9e0 deletes the CSound4 (+0x4c) when the container is no
// scene or this is a clone (+0x24), though a clone shares the original's and a scene's is in the
// resources: they keep a freed pointer. the guard keeps it alive for them, strict mode frees it
Sound::~Sound() {
    if (!player_) return;
    player_->removeNotifier(this);
    bool scene = container_ && container_->type() == TScene;
    if ((!scene || isClone) && player_.use_count() > 1 && strictMode()) player_->markFreed();
}

void Sound::done() {
    if (auto* r = engine::game().soundObjOps) return (this->*r->done)();
    // getDefUnit()->getResourcesManager()->remove(+0x4c) when the container is a scene
    if (player_ && container_ && container_->type() == TScene)
        if (auto* en = eng()) unitResources(*en).remove(player_.get());
    Object::done();
}

engine::Engine* Sound::eng() const { return container_ ? container_->engine() : nullptr; }

std::vector<std::string> Sound::signalNames() const {
    // riu's getBehavioursList 0x10069c50 (CMC_Sequence's too): no ONRESUMED
    if (engine::game().soundObjOps) return {"ONINIT", "ONDONE", "ONSIGNAL", "ONSTARTED", "ONFINISHED"};
    return {"ONINIT", "ONDONE", "ONSIGNAL", "ONSTARTED", "ONFINISHED", "ONRESUMED"};
}

// CMC_Sound copy ctor 0x10005790: CMC_Object's copy, then +0x4c (the CSound4) and the PRELOAD /
// FLUSHAFTERPLAYED bytes +0x50 / +0x51 copied; no addNotifier, so the clone plays the same
// CSound4 and its signals reach only the SOUNDs listening to it
std::unique_ptr<Object> Sound::cloneObject() {
    auto s = std::make_unique<Sound>(container_, nullptr);
    if (s->player_) s->player_->removeNotifier(s.get());
    s->player_ = player_;
    s->file_ = file_;
    return s;
}

// CSound4::Load 0x10003634 on the (maybe shared) CSound4: the buffer released, the name set,
// load 0x10003dc3 at once (a fresh buffer: full volume until SETVOLUME again; +0x1c kept)
bool Sound::load(const std::string& file) {
    file_ = file;
    auto* en = eng();
    if (!en || !player_) return false;
    // CFile::Open's resolveFileName against the current (scene) directory: the name as given,
    // not through getWAVPath
    auto pcm = file.empty() ? nullptr : en->resources().sound(engine::resolveFile(file, container_ ? container_->fileDir() : ""));
    player_->fileName = file;
    player_->setData(pcm);
    // load's result: true only when a buffer was made
    return player_->hasBuffer();
}

void Sound::archive(XArchive& ar) {
    serializeBase(ar);
    if (ar.storing) {
        if (!player_) {
            // vt 8 of a null +0x4c
            if (strictMode()) strictCrash("CMC_Sound::serialize 0x1008ad20 (no CSound4)");
            return;
        }
        ar.putString(player_->fileName);
        ar.putBool(preload_);
        ar.putBool(flush_);
        return;
    }
    std::string name;
    uint8_t pre = preload_, fl = flush_;
    ar.getString(name);
    ar.getBool(pre);
    ar.getBool(fl);
    preload_ = pre;
    flush_ = fl;
    // initSound(CXString) reads +0x50 / +0x51; a new or listed CSound4 replaces +0x4c
    player_.reset();
    initSound(name, preload_, flush_);
}

// setVolume 0x100066db: ((v - 800) * 3200) / 800 cb, -3100 and below silent
static int volumeCb(int v) {
    int cb = ((v - 800) * 3200) / 800;
    return cb < -3099 ? -10000 : cb;
}

// setPanning 0x100035cb: ((v - 400) * 3200 / 800) / 2, from +-3100 on fully to one side (the same as one division by
// 1600 for every int). ric's run case 9 0x1009ecf2 divides once by 400 (GameProfile::soundPanDivisor); unreachable in
// ric: no ric script calls SETPAN
static int panCb(int v) {
    int cb = ((v - 400) * 3200) / engine::game().soundPanDivisor;
    return cb < -3099 ? -10000 : cb > 3099 ? 10000 : cb;
}

// CMC_Runner::getParameter 0x1000605f indexes the argument vector unchecked
static int intArg(const script::Args& a, const char* fn) {
    if (a.empty()) {
        if (strictMode()) strictCrash(fn);
        return 0;
    }
    return a[0].toInt();
}

// CMC_Sound_Runner::run 0x10002991
Value Sound::call(script::Ctx& ctx, const std::string& m, script::Args& a) {
    if (auto* r = engine::game().soundObjOps; r && r->call) return (this->*r->call)(ctx, m, a);
    if (!player_) return Object::call(ctx, m, a);
    // case 1: CSound4::play 0x10005e2a, from the start
    if (m == "PLAY") return player_->play(), Value{};
    // stop 0x10005b64: a bool argument when there is one, else TRUE
    if (m == "STOP") return player_->stop(a.empty() ? true : a[0].toBool()), Value{};
    // cases 3 / 4: CSound4::pause 0x10005f97 / resume 0x1000346d
    if (m == "PAUSE") return player_->pause(), Value{};
    if (m == "RESUME") return player_->resume(), Value{};
    // isPlaying 0x10006f8c -> CSound4::IsPlaying 0x10007793, the buffer's play status
    if (m == "ISPLAYING") return Value::ofBool(player_->isPlaying());
    // load 0x10002c52: CSound4::Load 0x10003634, bool result
    if (m == "LOAD") {
        if (a.empty() && strictMode()) strictCrash("CMC_Sound_Runner::load 0x1008af70 (missing argument)");
        const bool ok = load(a.empty() ? "" : a[0].toStr());
        // ric's 0x1009ea30 makes no CMC_Bool: the call gives nothing
        if (engine::game().soundLoadNoResult) return Value{};
        return Value::ofBool(ok);
    }
    if (m == "SETVOLUME")
        return player_->setVolume(volumeCb(intArg(a, "CMC_Sound_Runner::setVolume 0x1008aff0 (missing argument)"))),
               Value{};
    if (m == "SETPAN")
        return player_->setPan(panCb(intArg(a, "CMC_Sound_Runner::setPanning 0x1008b070 (missing argument)"))),
               Value{};
    // setFrequency 0x10001e47: the raw value to CSound4::setFrequency 0x1000232e
    if (m == "SETFREQ")
        return player_->setFrequency(intArg(a, "CMC_Sound_Runner::setFrequency 0x1008b120 (missing argument)")),
               Value{};
    return Object::call(ctx, m, a);
}

}
