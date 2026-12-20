#pragma once
// SEQUENCE: CMC_Sequence over a .seq tree (CMultimediaSequenceCreator / CTreeSequenceElements) of
// SEQUENCE nodes (CSequencedPlayable), SPEAKING leaves (CSpeakingAnimation: an animo talking over
// a wav) and SIMPLE leaves (an animo event, or a CSound4)
#include "engine/anim.h"
#include "engine/sound.h"
#include "engine/state/io.h"
#include "gfx/surface.h"
#include "objects/object.h"

#include <functional>
#include <map>
#include <memory>

namespace bloomoo::engine {
class Engine;
}

namespace bloomoo::objects {

class Animo;
class Container;

// CResourcesManager 0x10006500 of the default unit (CUnit6 +0x84, getResourcesManager
// 0x10003abc; CMC_Scene::getDefUnit 0x10001be0 is the global at 0x1024b1e0): file animations and
// CSound4s shared by name between every SEQUENCE (CMC_Sequence::init 0x10089580) and every SOUND
// of a scene (initSound 0x10005565), flushed by CUnit6::done 0x10028000. the entries are weak
// here: the objects holding a resource keep it alive
class UnitResources {
public:
    // kinds: 'A' a CAnimo, 'S' a CSound4, 'I' a CImage (CMC_Image::load N 0x100631c0)
    // get 0x10004f66: the entry whose name matches ignoring case, its use count + 1
    std::shared_ptr<void> get(const std::string& name, char kind);
    // get with the result unused (CMC_Image::clone N 0x10062b30): the use count + 1 of the entry
    // of that name, whatever its kind
    void touch(const std::string& name);
    // add 0x10003d5a: under the resource's file name, use count 1
    void add(const std::string& name, char kind, std::shared_ptr<void> res);
    // riu's insertAt(CFileResolver*, int) 0x1008ca70: as add (a non empty file name only), the CXPair put at the index
    // (CXVector::insertAt, vt 0x34). unreachable in riu: the export table only
    void insertAt(const std::string& name, char kind, std::shared_ptr<void> res, int at);
    // remove 0x10005d2b: use count - 1, at 0 the entry goes and true (the caller then deletes it)
    bool remove(const void* res);
    // the entries of an object that is gone (no dll counterpart: its holders let go first)
    void forget(const void* res);
    // contains 0x100031f2
    bool contains(const void* res) const;
    // flush 0x100038f5: every entry dropped; the dll deletes them, so a file animation leaves
    // the screen (a holder that outlives the scene keeps it, off the screen)
    void flush(engine::Engine& eng);
    int uses(const void* res) const;
    size_t size() const { return list_.size(); }

private:
    template <class T>
    friend struct engine::state::StateIo;
    struct Entry {
        std::string name;
        char kind;
        std::weak_ptr<void> res;
        const void* ptr;
        int uses;
    };
    std::vector<Entry> list_;
    void prune();
};
UnitResources& unitResources(engine::Engine& eng);
// CUnit6::done 0x10028000: flush 0x100038f5 of +0x84, the file animations it made leave the screen
void flushUnitResources(engine::Engine& eng);

// what a tree took from the unit's resources (held so they live as long as the tree)
struct SeqResources {
    std::vector<std::shared_ptr<void>> held;
    // a SIMPLE .WAV entry is the cached CSound4 itself: the same playable for the same file
    std::map<std::string, class SeqWav*> wavs;
    ~SeqResources();
};

class SeqNode {
public:
    virtual ~SeqNode() = default;
    std::string name;
    std::string parameter;  // CPlayable+0x3c
    std::string lastEvent;  // +0x5c
    std::vector<std::pair<std::string, std::string>> events;  // SEQEVENT:NAME = VALUE (addEvent 0x10007905)
    int volumeCb = 0, panCb = 0, freq = 0;  // +0x6c / +0x70 / +0x74
    int mode = 1;                            // +0x50 (setMode): 1 sequence, 2 random, 3 parameter
    bool waitMode = true;                    // +0x38 (WAIT)
    bool visibleFlag = true;                 // +0x58
    bool playingFlag = false;                // +0x1c bit 0
    bool paused = false;                     // +0x1c bit 1
    SeqNode* parent = nullptr;               // +0x78, set by addChild
    // +0x80: the parent group once it started this node (setNotifier 0x10004cbe)
    std::function<void(SeqNode*, int)> observer;
    // the group whose function observer is (written with it; only a save state reads it)
    class SeqGroup* observerOf = nullptr;
    // +0x7c: the CMC_Sequence, given to every node by CTreeSequenceElements::create 0x10005204
    std::function<void(SeqNode*, int)> sequence;
    // trace diffs (BLOOMOO_SOUNDENDS): the sequence raises ONFINISHED lines, so a pass without
    // this node's says something. unset without a CMC_Sequence
    std::function<bool()> finishSignalled;

    virtual int type() const = 0;  // CPlayable+0x18: 7 sequence, 5 speaking, 6 animo event, 1 sound
    virtual void play() = 0;
    virtual void stop(bool notify) = 0;
    virtual void pause() {}
    virtual void resume() {}
    virtual bool isPlaying() const { return playingFlag; }
    bool isPaused() const { return paused; }
    // CPlayable::isVisible 0x1000125d / setVisibility 0x10004615: +0x58
    virtual bool isVisible() { return visibleFlag; }
    virtual void setVisibility(bool v) { visibleFlag = v; }
    // CPlayable::setVolume 0x10005911 / setPanning 0x10004f61 / setFrequency 0x10001fff store,
    // CSound4 overrides them
    virtual void setVolume(int cb) { volumeCb = cb; }
    virtual void setPanning(int cb) { panCb = cb; }
    virtual void setFrequency(int hz) { freq = hz; }
    // CPlayable::addChild 0x10003bc5: nothing, CSequencedPlayable overrides
    virtual void addChild(SeqNode*) {}
    // CPlayable::getPlaying 0x100069ab: itself while playing
    virtual SeqNode* getPlaying() { return isPlaying() ? this : nullptr; }
    // CPlayable::play(CXString) 0x10002ced: stop(false), remember the event, status = playing
    // (paused cleared), the event mapped to a parameter, play
    void playEvent(const std::string& ev);
    // CPlayable::getParameter(CXString) 0x10005998: case blind
    std::string lookupEvent(const std::string& ev) const;
    // CPlayable::setParameter(CXString, CXString) 0x100051b4: exact key, else nothing
    void setEventParameter(const std::string& ev, const std::string& par);
    // CPlayable::notify 0x100050a6: the parent first, then the sequence
    void notify(int code) {
        if (observer) observer(this, code);
        if (sequence) sequence(this, code);
    }
    virtual SeqNode* find(const std::string& n) { return name == n ? this : nullptr; }

    // the CPlayable slots no engine code calls (N and W the same masked; unreachable in RiKN/RiKwA:
    // previous / next, setPosition, move and seek have no caller but each other, the vtables and the
    // export table). vt 0x70 seek: CPlayable's is _purecall (0x1015b140), each type its own.
    // vt 0x88 setPosition (CPlayable::setPosition N 0x10002c16) and vt 0x80 move (CPlayable::move
    // N 0x10002298) are empty for a CSimpleAnimation and a CSound4
    virtual void seek(int i);
    virtual void setPosition(int, int) {}
    virtual void move(int, int) {}
    // vt 0xa8 alwaysOnTop: CPlayable::alwaysOnTop N 0x10003170 empty (a CSimpleAnimation, a CSound4)
    virtual void alwaysOnTop() {}
    // CPlayable::previous N 0x10012a80 / W 0x10012c20: seek(-3); next N 0x10012aa0 / W 0x10012c40:
    // seek(-4)
    void previous() { seek(-3); }
    void nextPlayable() { seek(-4); }

    // CPlayable's accessors no engine code calls (N and W the same code; unreachable in
    // RiKN/RiKwA: no reference but the export table): getMode N 0x10012900 / setMode N
    // 0x10012910 (+0x50), getWaitMode N 0x10012930 / setWaitMode N 0x10012920 (the byte +0x38),
    // getParentsNo N 0x100128d0, addParent N 0x100128e0, subParent N 0x100128f0 (+0x54, no bound),
    // setGenericNotifier N 0x10012850 (+0x7c), clearNotifiers N 0x100ddba0 (+0x80's removeAll,
    // CXArray vt 0x54)
    int getMode() const { return mode; }
    void setMode(int m) { mode = m; }
    bool getWaitMode() const { return waitMode; }
    void setWaitMode(bool w) { waitMode = w; }
    int getParentsNo() const { return parentsNo; }
    void addParent() { parentsNo++; }
    void subParent() { parentsNo--; }
    void setGenericNotifier(std::function<void(SeqNode*, int)> n) { sequence = std::move(n); }
    void clearNotifiers() { observer = nullptr; }
    int parentsNo = 0;  // +0x54
    virtual void each(const std::function<void(SeqNode*)>& fn) { fn(this); }

protected:
    // dies with the node: sound callbacks that outlive it check it
    std::shared_ptr<int> alive_ = std::make_shared<int>(0);
};

class SeqGroup : public SeqNode, public engine::Playable {
public:
    explicit SeqGroup(engine::AnimationManager* am);
    ~SeqGroup() override;
    std::vector<SeqNode*> children;  // +0x88, owned by the tree
    int current = -1;  // +0x8c
    int counter = 0;   // +0x20

    int type() const override { return 7; }
    void play() override;           // 0x10006c44
    void stop(bool notify) override;  // 0x1000660e
    void pause() override;          // 0x10006aeb
    void resume() override;         // 0x10003440
    void setVisibility(bool v) override;  // 0x10006681
    void addChild(SeqNode* c) override;   // 0x1000411a
    SeqNode* getPlaying() override;  // 0x10004926
    // getLastPlayedEvent(CXString) 0x10007b08
    std::string lastPlayedEvent(const std::string& n);
    // CSequencedPlayable::get(CXString) N 0x100dfcf0 / W 0x100dfd70 (the same code): the playable
    // the event's parameter names as a path. unreachable in RiKN/RiKwA: no reference but the
    // export table (Difference 8E)
    SeqNode* get(const std::string& n);
    // CSequencedPlayable::getAllAnimations N 0x100df9a0 / W 0x100dfa20: the animations of the
    // tree, each once (a null among them too)
    std::vector<Animo*> getAllAnimations();
    // CSequencedPlayable::getAllOfType(type) N 0x100dfb60 / W 0x100dfbe0: a new CXArray(0x65, 0.75);
    // each child: a group (vt 0x6c 7) adds what its own getAllOfType gives that is not in yet (its
    // array deleted), any other of that type is added once. a group is never itself in the list.
    // unreachable in RiKN/RiKwA: no caller but itself
    std::vector<SeqNode*> getAllOfType(int type);
    // CSequencedPlayable::seek(i) N 0x100e0720 / W 0x100e07a0 (lst, the jump table 0x100e0814):
    // the child at +0x8c stopped (vt 0x48 with 1, no bound: -1 reads before the array); -4 the next
    // one or -1 past the last, -3 one back, -2 the last, -1 the first, any other i itself; then a
    // child other than -1: setNotifier (vt 0x2c, this +0x84), play (vt 0x44), setVolume (+0x6c),
    // setPanning (+0x70), setFrequency (+0x74) when above 0 (the parameter is not handed on)
    void seek(int i) override;
    // CSequencedPlayable::setPosition(x, y) N 0x100df790 / W 0x100df810: each child's vt 0x88
    void setPosition(int x, int y) override;
    // CSequencedPlayable::move(dx, dy) N 0x100e0a00 / W 0x100e0a80: getAllAnimations, each one's
    // CPlayable vt 0x80 (CAnimo::move N 0x1000399a: the graphics object's Move, vt 0x6c), the list
    // deleted. a null among them is called through null
    void move(int dx, int dy) override;
    // CSequencedPlayable::alwaysOnTop N 0x100df880 / W 0x100df900: each child's vt 0xa8
    void alwaysOnTop() override;
    // CSequencedPlayable::getPosition N 0x100e0020 / W 0x100e00a0 and getBoundingBox N 0x100dff00
    // / W 0x100dff80. unreachable in RiKN/RiKwA: no reference but the export table
    std::pair<int, int> getPosition(int which);
    gfx::Rect getBoundingBox(int which);
    void next();                    // 0x100052ae
    void childFinished(SeqNode* c); // onPlayableFinished 0x100059c0
    SeqNode* find(const std::string& n) override;
    void each(const std::function<void(SeqNode*)>& fn) override;

    // Playable: the animation manager polls running groups
    bool isPlaying() const override { return playingFlag; }
    // vtable 0x7c of CSequencedPlayable (N 0x10193e80 / W 0x10193eb0) is the stub of CPlayable::getFPS
    // (N 0x10004df4 -> 0x10012ac0, W 0x10004ec6 -> 0x10012c60): 10 in both games, so the manager steps
    // next every 100 ms
    int playableFps() const override { return 10; }
    void step() override { next(); }
    // CSequencedPlayable::pause 0x10006aeb / resume 0x10003440 (vtable 0x4c / 0x50), isPaused
    // (0x68, +0x1c bit 1) for CAnimationManager::pause / resume
    void pausePlayable() override { pause(); }
    void resumePlayable() override { resume(); }
    bool isPausedPlayable() const override { return isPaused(); }

    // riu (PIKLIB71, objects/sequence_riu_risp.cpp, through GameProfile::seqOps)
    void playRiu();          // 0x1008d080
    void stopRiu(bool n);    // 0x1008d3e0
    void pauseRiu();         // 0x1008d430
    void resumeRiu();        // 0x1008d460
    void seekRiu(int i);     // 0x1008d490
    void nextRiu();          // 0x1008d540

private:
    template <class T>
    friend struct engine::state::StateIo;
    void start(SeqNode* c);
    // the child's observer is this group
    void observe(SeqNode* c);
    // riu's start of a child: setNotifier(child, this), setParameter, play (vt 0x2c), accure 0x1008df80
    void startRiu(SeqNode* c);
    engine::AnimationManager* am_;
};

class SeqSpeaking : public SeqNode {
public:
    SeqSpeaking(engine::Engine& eng, Container* scene, std::shared_ptr<SeqResources> res);
    ~SeqSpeaking() override;
    void listOn(Animo* a);
    void unlistFrom(Animo* a);
    std::vector<Animo*> stillObserved_;
    std::string animoName, prefix, wav;
    bool starting = false, ending = false;  // +0x9b / +0x9c
    // +0x98: 0 from the ctor, read by no CSpeakingAnimation function (the memberwise copy N 0x1002d640
    // only copies it)
    bool onlyEvents = false;
    // setOnlyEvents N 0x1002d580 / W 0x1002d8d0, setStarting N 0x1002d5a0 / W 0x1002d8f0, setEnding
    // N 0x1002d5b0 / W 0x1002d900: the byte. unreachable in RiKN/RiKwA: each body's only reference
    // is its stub, whose only one is the export table (the tree's setStarting / setEnding N 0x100e3090 /
    // 0x100e3130 write +0x9b / +0x9c themselves)
    void setOnlyEvents(bool b) { onlyEvents = b; }
    void setStarting(bool b) { starting = b; }
    void setEnding(bool b) { ending = b; }

    int type() const override { return 5; }
    void play() override;           // 0x10007068
    void stop(bool notify) override;  // 0x100040fc
    void pause() override;          // 0x100078a1
    void resume() override;         // 0x1000417e
    bool isPlaying() const override;  // 0x10002eaf
    bool isVisible() override;      // 0x1000191f
    void setVisibility(bool v) override;  // 0x100048ef

    // setAnimation 0x100012df: the scene's ANIMO of that name, else the file (shared, on the
    // screen at 1000 unless it is PIXEL.ANN)
    void setAnimation(const std::string& n);
    // apply(CXString) 0x10002842: the scene's SOUND of that name, else the wav file
    void apply(const std::string& w);
    // apply(CPlayable*) 0x10002bad: a CSound4 of the tree
    void apply(engine::SoundPlayer* p);
    Animo* animation() const { return animo_; }
    engine::SoundPlayer* sound() const { return sound_; }
    // CSpeakingAnimation::seek N 0x1000238d: empty
    void seek(int) override {}
    // CSpeakingAnimation::setPosition N 0x10004192 (vt 0x88): +0x90's Invalidate, setPosition (vt
    // 0x58, CAnimo::setPosition: SetGlobalPosition), Invalidate; +0x90 not tested
    void setPosition(int x, int y) override;
    // CSpeakingAnimation::move N 0x100e12f0 / W 0x100e1370 (vt 0x80): +0x90 set, its CPlayable vt 0x80
    // (CAnimo::move: Move)
    void move(int dx, int dy) override;
    // CSpeakingAnimation::alwaysOnTop N 0x100e1340 / W 0x100e13c0 (vt 0xa8): +0x90 set, the window's
    // (+0x34) refresh screen (+0x70) SetFlags(+0x90, 1)
    void alwaysOnTop() override;

    // riu (PIKLIB71, objects/sequence_riu_risp.cpp, through GameProfile::seqOps)
    void playRiu();                              // 0x10092a40
    void stopRiu(bool n);                        // 0x10092c20
    void setAnimationRiu(const std::string& n);  // 0x10092500
    void applyRiu(const std::string& w);         // 0x100928c0
    void applyRiu(engine::SoundPlayer* p);       // 0x10092890
    // risp (PIKLib61, objects/sequence_risp.cpp, through seqOpsRisp)
    void setAnimationRisp(const std::string& n);  // 0x10052840

private:
    template <class T>
    friend struct engine::state::StateIo;
    // what the node gives the animation and the sound it listens to (riu's: sequence_riu_risp.cpp)
    std::function<void(int)> animoObserver();
    std::function<void(int)> animoObserverRiu(Animo* a);
    std::function<void(int)> soundNotifierRiu(engine::SoundPlayer* p);
    void playOnOfRiu();          // 0x10092070
    void finishRiu();            // 0x10092e10
    void onFinishedRiu(int from, int code);  // onPlayableFinished 0x10092cd0: from 0 the animation, 1 the sound
    void playOnOf();      // 0x1000740a
    int pickTalk(int n);  // playOnOf's draw of a talk event among n
    void setAnimationFile(const std::string& n);
    void finish();        // 0x10004561
    void onAnimo(int code);  // onPlayableFinished 0x10001ed3 for the animation
    void onSound(int code);
    void hookSound();
    std::function<void(int)> soundNotifier();
    std::string withPrefix(const char* tail) const;
    engine::Engine& eng_;
    Container* scene_;
    std::shared_ptr<SeqResources> res_;
    Animo* animo_ = nullptr;             // +0x90
    Animo* sceneAnimo_ = nullptr;        // +0xa0, the CMC_Animo it was added to (addSeq)
    std::vector<Animo*> listedOn_;  // every scene ANIMO holding this node in its list
    engine::SoundPlayer* sound_ = nullptr;  // +0x8c
    bool sceneSound_ = false;            // +0xa4, the scene SOUND's CSound4
    bool soundStarted_ = false;  // +0x99
    bool finishing_ = false;     // +0x9a
};

// createSimple 0x10001ab4, an ANIMO or an .ANN: the playable at 0x1000218a / 0x100027f7 (vtable
// 0x1019cdcc, type 6) playing one event of that animation
class SeqAnimoEvent : public SeqNode {
public:
    SeqAnimoEvent(Animo* a, int event, Animo* owner = nullptr) : animo(a), owner(owner), event(event) {}
    ~SeqAnimoEvent() override;
    Animo* animo;  // +0x8c
    Animo* owner;  // +0x90, the scene's CMC_Animo (addSeq / removeSeq)
    int event;     // +0x88
    // CSimpleAnimation's animation getter N 0x100cd5c0 / W 0x100cd640: +0x8c. unreachable in
    // RiKN/RiKwA: its caller CSequencedPlayable::getAllAnimations inlines the read here
    Animo* getAnimation() const { return animo; }
    // CSimpleAnimation::seek (vt 0x70, 0x10002a31 -> 0x100cd470): empty
    void seek(int) override {}
    int type() const override { return 6; }
    void play() override;             // 0x10004d22
    void stop(bool notify) override;  // 0x1000199c
    void pause() override;            // 0x10001591
    void resume() override;           // 0x1000405c
    bool isPlaying() const override;  // 0x10002897
    void setVisibility(bool v) override;  // 0x100062da
    // riu's CSimpleAnimation::play (vtable 0x100b7670 slot 0x2c, the label 0x1008e3d0)
    void playRiu();
private:
    template <class T>
    friend struct engine::state::StateIo;
    std::function<void(int)> animoObserver();
    void onAnimo(int code);  // onPlayableFinished 0x1000685c
};

// createSimple 0x10001ab4, a .WAV: the CSound4 itself is the playable (type 1)
class SeqWav : public SeqNode {
public:
    explicit SeqWav(engine::SoundPlayer* p);
    ~SeqWav() override;
    engine::SoundPlayer* player;
    int type() const override { return 1; }
    void play() override { player->play(); }                // CSound4::play 0x10005e2a
    void stop(bool n) override { player->stop(n); }         // 0x10006064
    void pause() override { player->pause(); }              // 0x10005f97
    void resume() override { player->resume(); }            // 0x1000346d
    bool isPlaying() const override { return player->isPlaying(); }  // 0x100073c4
    void setVolume(int cb) override;                        // 0x10004755
    void setPanning(int cb) override;                       // 0x100059f2
    void setFrequency(int hz) override;                     // 0x1000232e
    // CSound4::seek N 0x10005e39: +0x88's vt 0x34 (the buffer's SetCurrentPosition) when there is
    // one; the port's player keeps no buffer to set: a strict stop
    void seek(int i) override;
    // what the node gives its CSound4
    std::function<void(int)> notifier();
};

// rand() of the running game's crt (engine/crt.h): the sequences pick random children and talk events
// with it
int crtRand();
// srand(seed), and the calling thread's state (1 before its first srand, as the crt's _initptd leaves
// it); tests start runs from the same one
void seedCrtRand(uint32_t seed);
uint32_t crtSeed();
// rand() calls so far (BLOOMOO_SOUNDENDS reads a trace's "rnd" lines against it)
uint64_t crtDraws();
// a save state puts the count back (engine/state)
void setCrtDraws(uint64_t n);
// a game that starts again in the process (platform/restart.h): the draw count and the engines' unit lists as a new
// process has them
void resetSequenceStatics();

// what CMultimediaSequenceCreator::load 0x100031ca leaves: every playable it made (owned
// here), the one named like the file
struct SeqTree {
    std::shared_ptr<SeqResources> res;
    std::vector<std::unique_ptr<SeqNode>> pool;
    SeqNode* root = nullptr;
};

// CFileNameResolver 0x100079f5: the part after the last '\' up to its first '.'
std::string seqPureFileName(const std::string& file);

// CMultimediaSequenceCreator::load 0x100031ca: the .seq text (as fopen "r" reads it) of the
// file named `file`; observer is every node's +0x7c (the CMC_Sequence)
SeqTree loadSequence(engine::Engine& eng, Container* scene, const std::string& text, const std::string& file,
                     std::function<void(SeqNode*, int)> observer = {});

// CMultimediaSequenceCreator, the object (the engine uses only its static load). N and W the same
// code (the ctor masked). unreachable in RiKN/RiKwA: every function has no reference but the
// export table
struct MultimediaSequenceCreator {
    // CMultimediaSequenceCreator(window, name, resources, flag) N 0x100dd400 / W 0x100dd480: the
    // CXObject members 0, the byte +0x14 the flag, +0x10 = load(window, a copy of the name,
    // resources) (the file resolved and read as Sequence::loadTree does; none: no tree)
    MultimediaSequenceCreator(engine::Engine& eng, Container* scene, const std::string& name, bool flag);
    // get N 0x10027540: +0x10
    SeqNode* get() const { return tree.root; }
    // the static save(playable, name) N 0x100dd3e0: the name freed, false
    static bool save(SeqNode*, const std::string&) { return false; }
    SeqTree tree;       // +0x10
    bool flag = false;  // +0x14
};

// riu's CTreeSequence / CMultimediaTreeSequence (PIKLIB71 only, objects/sequence_riu_risp.cpp). unreachable in riu: no
// engine code makes one (CTreeSequence(CWindow*) 0x1009cf40 is called by CMultimediaTreeSequence(CWindow*) 0x10083af8
// alone, that one and both copies have only the export table; the vtables 0x100b6fb8 / 0x100b7070 are written by
// these ctors, copies and dtors only)
class SeqTreeRiu : public SeqGroup {
public:
    // CTreeSequence(CWindow*) 0x1009cf40: CSequencedPlayable(window), +0x78 and +0x7c 0
    explicit SeqTreeRiu(engine::AnimationManager* am) : SeqGroup(am) {}
    // CTreeSequence(CTreeSequence&) 0x10083670: memberwise, CPlayable's members then CSequencedPlayable's (+0x70 the
    // children, +0x74 current) and +0x78 / +0x7c; not added to the animation manager
    SeqTreeRiu(const SeqTreeRiu& o);
    // operator= 0x100837a0 (CMultimediaTreeSequence's too, one body): the same members, the vtables kept
    SeqTreeRiu& operator=(const SeqTreeRiu& o);
    // ~CTreeSequence 0x1009cf70: ~CSequencedPlayable (deleting dtor 0x10083860: the scalar path, no new[] in the dll)
    ~SeqTreeRiu() override = default;
    // addX(_context*, void*) / addX(int, void*) 0x1009cf90 (folded with CBigFile::FindNext): 0
    static void* addX(void*, void*) { return nullptr; }
    uint32_t word78 = 0, word7c = 0;  // +0x78 / +0x7c

protected:
    void copyMembers(const SeqTreeRiu& o);
};

class SeqMultimediaTreeRiu : public SeqTreeRiu {
public:
    // CMultimediaTreeSequence(CWindow*) 0x10083af0: CTreeSequence(window); the copy 0x100838c0 is CTreeSequence's
    // copy with the own vtables
    SeqMultimediaTreeRiu(engine::Engine& eng, Container* scene, engine::AnimationManager* am)
        : SeqTreeRiu(am), eng_(&eng), scene_(scene) {}
    SeqMultimediaTreeRiu(const SeqMultimediaTreeRiu& o) = default;
    SeqMultimediaTreeRiu& operator=(const SeqMultimediaTreeRiu& o) {
        copyMembers(o);
        return *this;
    }
    // ~CMultimediaTreeSequence 0x10083b10: ~CTreeSequence (deleting dtor 0x100839f0, the scalar path)
    ~SeqMultimediaTreeRiu() override = default;
    // add(ctx, playable, event) 0x10083b30 (both overloads): new(8) {playable, event}, addX's 0 returned; the record
    // is never freed and the playable not taken
    void* add(void* ctx, SeqNode* p, int ev);
    // addAnimation(ctx, name, event) 0x10083b60 / 0x10083ca0: new(8), new CAnimo(window, name) (CAnimo(CWindow*,
    // CXString) 0x10004640: CAnimationManager::add, Load), the record {its CPlayable part, event}; addX gives 0, so
    // the animation is deleted at once (vt 0 with 1) and the record left
    void* addAnimation(void* ctx, const std::string& name, int ev);
    // addWAV(ctx, name) 0x10083de0 / 0x10083e60: new(8) and nothing written into it (no CSound4 is made); addX gives
    // 0, so the record's first word, whatever the heap left there, is called through as an object's vt 0 when it
    // is not 0. the name copy freed
    void* addWAV(void* ctx, const std::string& name);
    struct Record {
        SeqNode* playable;
        int event;
    };
    std::vector<Record> leaked;  // the records the dll never frees

private:
    engine::Engine* eng_;
    Container* scene_;
};

// CMultimediaSequenceCreator::create(window, elements, name) 0x10083420 (riu): the element of that name
// (CMElements::get 0x1007e740), its playable (CMElementCreator::createPlayable 0x1007e220); then for each of the
// element's children (getChildren 0x1007d690) by name (0x1005e680): create again with the same elements, a made one
// gets parents + 1 (+0x4c) and goes to the root's addChild (vt 0x18). unreachable in riu: its only references are
// its own recursion 0x100834f1 and the export table. the element lookups are the caller's
struct SeqCreateRiuOps {
    std::function<const void*(const std::string&)> get;     // CMElements::get
    std::function<SeqNode*(const void*)> createPlayable;    // CMElementCreator::createPlayable
    std::function<std::vector<std::string>(const void*)> childNames;  // getChildren + each child's getName
};
SeqNode* seqCreateRiu(const SeqCreateRiuOps& ops, const std::string& name);

// CTreeSequenceElements::setToSay N 0x100e2970 / W 0x100e29f0: its two by-value CXStrings freed,
// nothing else (no reference but the export table: unreachable in RiKN/RiKwA)
inline void treeSequenceSetToSay(const std::string&, const std::string&) {}

// a parameter character to a child index: '1'.. 0.., 'A'.. 9.., then lower case (movsx)
int seqParamIndex(signed char c);
// CSound4(window, path, true, false) of a tree (".WAV" added to a name with no extension)
std::shared_ptr<engine::SoundPlayer> seqNewSound(engine::Engine& eng, const std::string& path);
// CMC_Sequence_Runner::setPanning: the argument to the panning the root gets (GameProfile::seqPanDivisor)
int seqPanCb(int v);
// setVolume's curve (CMC_Sequence_Runner::setVolume, the same in every dll)
int seqVolumeCb(int v);

class Sequence;

// PIKLIB71's sequence model (riu): the functions of
// objects/sequence_riu_risp.cpp the shared code hands a call to when GameProfile::seqOps is set
struct SeqOpsRiu {
    void (SeqGroup::*groupPlay)();
    void (SeqGroup::*groupStop)(bool);
    void (SeqGroup::*groupPause)();
    void (SeqGroup::*groupResume)();
    void (SeqGroup::*groupSeek)(int);
    void (SeqGroup::*groupNext)();
    void (SeqSpeaking::*speakPlay)();
    void (SeqSpeaking::*speakStop)(bool);
    void (SeqSpeaking::*speakSetAnimation)(const std::string&);
    void (SeqSpeaking::*speakApplyName)(const std::string&);
    void (SeqSpeaking::*speakApplyPlayer)(engine::SoundPlayer*);
    void (SeqAnimoEvent::*simplePlay)();
    void (Sequence::*seqInit)();
    Value (Sequence::*seqCall)(script::Ctx&, const std::string&, script::Args&);
};

class Sequence : public Object {
public:
    Sequence(Container* c, const script::CnvElement* e);
    ~Sequence() override;
    void init() override;
    std::vector<std::string> signalNames() const override;
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;
    SeqNode* root();
    const SeqTree& tree() const { return tree_; }
    // CMC_Sequence::doneFirst 0x10007167 (rikwa 0x10007234): before every other object's done
    // riu's has none (CMC_Object's slots): false there
    bool doneFirst() const override;
    void doneOnUnload() override;
    // CMC_Sequence::serialize N 0x100895f0 / W 0x10089a80 (vt 0x98, the same listing):
    // CMC_Object::serialize, then << / >> FILENAME (+0x54); the tree is not loaded again.
    // unreachable in RiKN/RiKwA: vt 0x98 runs only from CMC_Scene::serialize under STOREBINARY (no
    // ^STOREBINARY( in either game)
    void archive(XArchive& ar) override;

    // riu (PIKLIB71, objects/sequence_riu_risp.cpp, through GameProfile::seqOps)
    void initRiu();  // 0x1006a1b0
    Value callRiu(script::Ctx& ctx, const std::string& method, script::Args& args);  // run 0x1006a600
    void onPlayableRiu(SeqNode* n, int code);  // onPlayableStarted 0x10069f50 / Finished 0x1006a080
    // risp (PIKLib61, objects/sequence_risp.cpp, through GameProfile::seqOps = seqOpsRisp)
    void initRisp();
    void loadRisp();  // the ctor's part of 0x1003ba90: the tree loaded once  // the load of CMC_Sequence(CWindow*, CMC_Scene*, CMElement*) 0x1003ba90
    Value callRisp(script::Ctx& ctx, const std::string& method, script::Args& args);  // run 0x1003bf90
    void onPlayableRisp(SeqNode* n, int code);  // onPlayableStarted 0x1003bd50 / Finished 0x1003bdf0

private:
    template <class T>
    friend struct engine::state::StateIo;
    void onPlayable(SeqNode* n, int code);
    // CMultimediaSequenceCreator::load 0x100031ca into +0x50
    void loadTree();
    std::string file_;
    SeqTree tree_;
    bool loaded_ = false;  // +0x50 set
    // a tree init loaded over: the dll does not free it, it plays on with this as its observer
    std::vector<SeqTree> leaked_;
};

// CMC_Sequence_Runner::play's read of an ARRAY item (rikn 0x10089660, rikwa 0x10089af0, riwc 0x100a56a0, ric through
// riwc's, riu 0x1006a310, risp 0x1003bf90): the dword of the variable's value slot as it is, no conversion
int seqArrayItemRaw(const script::Value& item);

}
