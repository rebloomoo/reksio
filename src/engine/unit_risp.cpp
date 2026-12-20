// risp's CUnit6::resolveObjects 0x1005def0 and the unit makers it calls (unit_risp.h). read with rea ghidra on the p6
// server (decompile and listing): resolveObjects, CButton(CWindow*, CMElement*, CUnit6*) 0x10010f70, CSwitchButton(
// CWindow*, CMElement*, CUnit6*) 0x10056690, putOnCanvas 0x1005cb40, putOnPlayList 0x1005cbd0, CSound4(CWindow*,
// CMElement*) 0x10051d40. the classes the dll makes are the port's merged objects (Image for CImage, Animo for
// CAnimo6, Button for CButton, the text / font makers of risp-text and risp-text2, SwitchButtonRicRiuRisp for
// CSwitchButton); a SOUND is a SoundPlayer (the CSound4 itself, no CMC_Sound), a SEQUENCE the tree
// CMultimediaSequenceCreator::load gives (no CMC_Sequence)
#include "engine/unit_risp.h"

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_core_risp.h"
#include "engine/game_text_risp.h"
#include "engine/input.h"
#include "engine/paths.h"
#include "engine/resources.h"
#include "engine/sound.h"
#include "gfx/canvas.h"
#include "objects/animo.h"
#include "objects/button.h"
#include "objects/container.h"
#include "objects/font5.h"
#include "objects/image.h"
#include "objects/misc.h"
#include "objects/object.h"
#include "objects/playlist_risp.h"
#include "objects/sequence.h"
#include "objects/switchbutton_ric_riu_risp.h"
#include "objects/text5_risp.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "script/xstring.h"

#include <memory>

namespace bloomoo::engine {

namespace {

// one object the unit made, and how its lists and its playlist see it
struct Made final : objects::PlaylistItemRisp {
    std::string kind;
    std::unique_ptr<objects::Object> obj;  // Image, Animo, Button
    // SOUND: the CSound4 of 0x10051d40, in no CSoundManager and no resources; +0xc4 its "loop"
    std::unique_ptr<SoundPlayer> snd;
    bool sndLoop = false;
    // SEQUENCE: what CMultimediaSequenceCreator::load 0x10044ec0 gave, and its root's observers (CPlayable +0x84) in
    // order: the unit's +0x1c side from resolveObjects, then what addNotifier adds
    objects::SeqTree seq;
    std::vector<std::pair<const void*, std::function<void(int)>>> seqNotifiers;
    std::unique_ptr<objects::Font5> font;
    std::unique_ptr<objects::SimpleFont> simpleFont;  // SIMPLEFONT and FONTSCOLLECTION
    std::unique_ptr<objects::Text5> text;
    std::unique_ptr<objects::MultilineText5> mtext;
    std::unique_ptr<objects::SwitchButtonRicRiuRisp> sw;
    std::unique_ptr<KeyListener> keys;  // a _BUTTON with a KEY: the CKeyListener at +0x18
    Engine* eng = nullptr;

    ~Made() override {
        // the unit's done / remove: off the refresh screen (operator>>), the key listener removed, then the delete
        if (eng) {
            if (gfx::Drawable* d = drawable()) eng->canvas().remove(d);
            if (keys) eng->input().removeKeyListener(keys.get());
        }
    }

    gfx::Drawable* drawable() const { return dynamic_cast<gfx::Drawable*>(obj.get()); }
    objects::Animo* animo() const { return dynamic_cast<objects::Animo*>(obj.get()); }
    SoundPlayer* sound() const { return snd.get(); }

    // CPlayable::addNotifier 0x10047b20 on the root: find (vt 0x44) -1: add (vt 0x28)
    void seqAddNotifier(const void* key, std::function<void(int)> fn) {
        for (auto& n : seqNotifiers)
            if (n.first == key) return;
        seqNotifiers.push_back({key, std::move(fn)});
    }
    // CPlayable::notify 0x10047c10: each observer by index, the count read again after each call
    void seqNotify(int code) {
        for (size_t i = 0; i < seqNotifiers.size(); i++) {
            auto fn = seqNotifiers[i].second;
            if (fn) fn(code);
        }
    }
    // CSound4::load(CXString) 0x10051ad0 of a file CFile cannot open reads the window (+0xb0) for its bigfile; the
    // element ctor never wrote +0xb0
    void soundLoadCheck() const {
        if (!snd->hasData() && objects::strictMode())
            objects::strictCrash("CSound4::load 0x10051ad0 (+0xb0, which CSound4(CWindow*, CMElement*) 0x10051d40 leaves unset)");
    }

    // CGraphicsObject vt 0x3c Visible
    void visible(bool on) override {
        if (gfx::Drawable* d = drawable()) d->setVisible(on);
        else if (text) text->visible = on;
        else if (mtext) mtext->visible = on;
    }
    // CPlayable::play(CXString) 0x10047a60: the argument kept (+0x90, +0x5c), +0x2c = 1, then play() (vt 0x2c)
    void play(const std::string& param) override {
        if (auto* a = animo()) a->playCurrent();
        else if (auto* s = sound()) {
            // CSound4::play 0x10052100 is Play 0x10051fb0 (vt 0xa0): no buffer: load first
            if (!s->hasBuffer()) soundLoadCheck();
            s->play();
        } else if (seq.root) {
            seq.root->playEvent(param);
        }
    }
    // vt 0x2c play(), what onInitialUpdate 0x1005d510 calls on each of +0xc0: no event, no parameter
    void playPlain() {
        if (seq.root) seq.root->play();
        else play(std::string());
    }
    // vt 0x30 stop(bool), vt 0x34 pause, vt 0x38 resume
    void stop(bool notify) override {
        if (auto* a = animo()) a->stop(notify);
        else if (auto* s = sound()) s->stop(notify);
        else if (seq.root) seq.root->stop(notify);
    }
    void pause() override {
        if (auto* a = animo()) a->pause();
        else if (auto* s = sound()) s->pause();
        else if (seq.root) seq.root->pause();
    }
    void resume() override {
        if (auto* a = animo()) a->resume();
        else if (auto* s = sound()) {
            if (!s->hasBuffer()) soundLoadCheck();
            s->resume();
        } else if (seq.root) {
            seq.root->resume();
        }
    }
    // vt 0x88 show / vt 0x8c hide: a sequence's are CPlayable's, setVisibility true / false
    void show() override {
        if (auto* a = animo()) a->show();
        else if (seq.root) seq.root->setVisibility(true);
        else visible(true);
    }
    void hide() override {
        if (auto* a = animo()) a->hide();
        else if (seq.root) seq.root->setVisibility(false);
        else visible(false);
    }
    // CPlayable::addNotifier 0x10047b20: the finished code (3) goes to the observer's onPlayableFinished
    void addNotifier(objects::PlaylistRisp* o) override {
        if (auto* a = animo()) {
            a->removeObserver(o);
            a->addObserver(o, [this, o](int code) {
                if (code == 3) o->onPlayableFinished(this);
            });
        } else if (auto* s = sound()) {
            // a unit CSound4 is in no CSoundManager: OnWAVFinished 0x100520e0 never comes, so no code 3
            s->addNotifier(o, [this, o](int code) {
                if (code == 3) o->onPlayableFinished(this);
            });
        } else if (seq.root) {
            seqAddNotifier(o, [this, o](int code) {
                if (code == 3) o->onPlayableFinished(this);
            });
        }
    }
    void removeNotifier(objects::PlaylistRisp* o) override {
        if (auto* a = animo()) a->removeObserver(o);
        else if (auto* s = sound()) s->removeNotifier(o);
        else
            for (auto it = seqNotifiers.begin(); it != seqNotifiers.end(); ++it)
                if (it->first == o) {
                    seqNotifiers.erase(it);
                    break;
                }
    }
    bool isAnimo() const override { return animo() != nullptr; }
    void animoPlay(const std::string& event, int arg) override {
        if (auto* a = animo()) a->play(event, arg);
    }
    void animoPlay() override {
        if (auto* a = animo()) a->play(0, 0);
    }
};

Made* madeOf(objects::PlaylistItemRisp* p) { return dynamic_cast<Made*>(p); }

// the unit's getObject 0x1005d8d0 / getPlayable 0x1005da80 as the makers below see them
Made* getObject(UnitRisp& u, const std::string& name) {
    UnitRisp::Entry* e = unitFindRisp(u.objects, name);
    return e ? madeOf(e->item) : nullptr;
}
Made* getPlayable(UnitRisp& u, const std::string& name) {
    UnitRisp::Entry* e = unitFindRisp(u.playables, name);
    return e ? madeOf(e->item) : nullptr;
}

// a CGraphicsObject* the dll takes from getObject; a found object of another class is called through its vtable
gfx::Drawable* asGraphics(Made* m, const char* where) {
    if (!m) return nullptr;
    gfx::Drawable* d = m->drawable();
    if (!d && objects::strictMode()) objects::strictCrash(where);
    return d;
}

// the CPlayable getPlayable gives, less 0x140: the CAnimo6 it is part of; then its play() (vt 0x2c, CAnimo::play
// 0x1000a940: Play of the current event +0x254 with 0). a playable of another class is no CAnimo6
gfx::Drawable* playableGraphics(Made* m, const char* where) {
    if (!m) return nullptr;
    objects::Animo* a = m->animo();
    if (!a) {
        if (objects::strictMode()) objects::strictCrash(where);
        return nullptr;
    }
    a->playCurrent();
    return a;
}

// a CSound4* the dll takes from getObject: the unit lists sounds as playables, so an object of the name is no sound
SoundPlayer* asSound(Made* m, const char* where) {
    if (!m) return nullptr;
    SoundPlayer* s = m->sound();
    if (!s && objects::strictMode()) objects::strictCrash(where);
    return s;
}

std::string prop(const script::CnvElement& e, const char* name) { return e.get(script::upper(name)); }
bool propBool(const script::CnvElement& e, const char* name) { return e.getBool(script::upper(name)); }

// CUnit6::putOnCanvas 0x1005cb40 (one body for (CAnimo6*, CMElement*) and (CXObject*, CMElement*)): alwaysOnTop true
// is the priority 1000, else "priority"; toCanvas true: CRefreshScreen::put(+0xa0, the object, that priority)
void putOnCanvas(Engine& e, gfx::Drawable* d, const script::CnvElement& el) {
    const int priority = propBool(el, "alwaysOnTop") ? 1000 : el.getInt(script::upper("priority"));
    if (propBool(el, "toCanvas")) e.canvas().put(d, priority);
}

// putOnPlayList 0x1005cbd0: "play" true puts the playable on +0xc0 (vt 0x28); onInitialUpdate plays each (vt 0x2c)
void putOnPlayList(UnitRisp& u, Made* m, const script::CnvElement& el) {
    if (!propBool(el, "play")) return;
    u.toPlay.push_back([m] {
        if (m) m->playPlain();
    });
}

// the _BUTTON's CKeyListener (+0x18, vtable 0x1007132c): onKeyDown 0x10013030 is slot 4, the others empty
struct ButtonKeys final : KeyListener {
    objects::Button* b;
    explicit ButtonKeys(objects::Button* b) : b(b) {}
    void onKeyDown(int code) override { b->onHotKey((char)code); }
};

// CButton(CWindow*, CMElement*, CUnit6*) 0x10010f70
std::unique_ptr<Made> makeButton(Engine& eng, objects::Container* window, const script::CnvElement& el, UnitRisp& u) {
    auto m = std::make_unique<Made>();
    auto b = std::make_unique<objects::Button>(window, objects::Button::Bare{});
    objects::Button* bp = b.get();
    // CControl("CButton", window), the CXRect +0x30, the members 0 (+0x99 1), +0xa0 the window's canvas, +0x44 0x47,
    // the hotspot (0x58 bytes, 0x10011d80) at +0xd4
    bp->hasCButton = true;
    eng.input().addHotSpot(bp);
    bp->deleteGfx = true;
    const std::string goStd = prop(el, "gostandard"), goMove = prop(el, "goonmove"), goClick = prop(el, "goonclick");
    const std::string sfxMove = prop(el, "sfxonmove"), sfxClick = prop(el, "sfxonclick");
    const bool enabled = propBool(el, "enabled"), dragging = propBool(el, "dragging"), onRect = propBool(el, "onRect");
    // each graphic: the unit's object, else its playable's CAnimo6 (played); +0xa4 / +0xac / +0xb4 say which
    auto pick = [&](const std::string& name, bool& plays) -> gfx::Drawable* {
        if (Made* o = getObject(u, name)) {
            plays = false;
            return asGraphics(o, "CButton 0x10010f70 (an object of the unit's that is no graphics object)");
        }
        gfx::Drawable* g = playableGraphics(getPlayable(u, name), "CButton 0x10010f70 (a playable that is no CAnimo6)");
        plays = g != nullptr;
        return g;
    };
    gfx::Drawable* gStd = pick(goStd, bp->stdPlays);
    gfx::Drawable* gMove = pick(goMove, bp->movePlays);
    gfx::Drawable* gClick = pick(goClick, bp->clickPlays);
    const gfx::Rect r = objects::propertyRect(&el, "RECT");
    const bool rectEmpty = r.x1 <= r.x0 || r.y1 <= r.y0;
    if (!rectEmpty) bp->setActiveRect(r);
    // Set(standard, this) 0x100119d0
    bp->setStd(gStd, true, false, bp);
    // the port's button plays a scene SOUND by name; a unit object is never one (asSound), so no name
    auto soundName = [&](const std::string& name) {
        asSound(getObject(u, name), "CButton 0x10010f70 (an object of the unit's that is no CSound4)");
        return std::string();
    };
    bp->setOnMove(gMove, soundName(sfxMove));
    bp->setOnClick(gClick, soundName(sfxClick));
    // the onMove graphic's GetRect (vt 0x78) into the CButton's own rect (+0x30)
    if (bp->gfxOnMove) bp->btnRect = bp->gfxOnMove->getRect();
    // "key" Upper'd into +0x4c; +0x48 its length above 0: registerKeyListener(+0x18) on the window
    bp->hotKey = script::upper(prop(el, "key"));
    if (!bp->hotKey.empty()) {
        m->keys = std::make_unique<ButtonKeys>(bp);
        eng.input().addKeyListener(m->keys.get());
    }
    // onRect: the rect, or the standard graphic's GetRect (no null test) when it is empty, as the active rect
    if (onRect) {
        gfx::Rect ar = r;
        if (rectEmpty) {
            if (!bp->gfxStd) {
                if (objects::strictMode()) objects::strictCrash("CButton 0x10010f70 (onRect with no standard graphic)");
            } else {
                ar = bp->gfxStd->getRect();
            }
        }
        bp->setActiveRect(ar);
    }
    // "return": its first entry Upper'd: QUIT or EXIT 1, BACK 2, ENTER 0x100 | (the second's toNumber - 1) when there
    // is one, else 0x100; +0x8c 1 for each
    std::vector<std::string> ret = el.getList(script::upper("return"));
    if (!ret.empty()) {
        const std::string first = script::upper(ret[0]);
        if (first == "QUIT" || first == "EXIT") {
            bp->hotKeyEnds = true;
            bp->hotKeyRetCode = 1;
        } else if (first == "BACK") {
            bp->hotKeyEnds = true;
            bp->hotKeyRetCode = 2;
        } else if (first == "ENTER") {
            bp->hotKeyEnds = true;
            bp->hotKeyRetCode = ret.size() > 1 ? ((script::toNumber(ret[1]) - 1) | 0x100) : 0x100;
        }
    }
    bp->enable(enabled);
    bp->draggable = dragging;
    // CControl::addNotifier(the unit's +0x18): the port's unit takes no control notice; the hotspot's unit (+0x4c),
    // whose setRetCode 0x1005ed10 writes the CUnit6's +0xa4 (onKeyDown 0x10013030, onAction 0x10012d50)
    bp->unitBound = true;
    bp->unit = &eng.input().unit();
    bp->unitRetCode = &u.retCode;
    bp->setName(el.name);
    m->obj = std::move(b);
    return m;
}

// CSwitchButton(CWindow*, CMElement*, CUnit6*) 0x10056690
std::unique_ptr<Made> makeSwitchButton(Engine& eng, const script::CnvElement& el, UnitRisp& u) {
    auto m = std::make_unique<Made>();
    // CControl("CButton", window), the CXRect +0x34, +0x30 the window's canvas, +0x4c 0x43, +0x50 0x66, the delete
    // flags and +0x59 1, the hotspot 0x100573a0 at +0x84, SetID(0)
    m->sw = std::make_unique<objects::SwitchButtonRicRiuRisp>(&eng.input(), &eng.canvas(), 0, 0);
    objects::SwitchButtonRicRiuRisp& s = *m->sw;
    s.setID(0);
    if (el.hasProperty(script::upper("priority"))) s.priority = el.getInt(script::upper("priority"));
    const std::string goA = prop(el, "goona"), goB = prop(el, "goonb"), sfxA = prop(el, "sfxona");
    const std::string goMoveA = prop(el, "goonmovea"), goMoveB = prop(el, "goonmoveb"), sfxB = prop(el, "sfxonb");
    // "goonmove" and "onRect" are read and not used
    const bool enabled = propBool(el, "enabled"), dragging = propBool(el, "dragging");
    auto pick = [&](const std::string& name) -> gfx::Drawable* {
        if (Made* o = getObject(u, name))
            return asGraphics(o, "CSwitchButton 0x10056690 (an object of the unit's that is no graphics object)");
        return playableGraphics(getPlayable(u, name), "CSwitchButton 0x10056690 (a playable that is no CAnimo6)");
    };
    gfx::Drawable* a = pick(goA);
    gfx::Drawable* b = pick(goB);
    s.onMoveA = asGraphics(getObject(u, goMoveA), "CSwitchButton 0x10056690 (goonmovea is no graphics object)");
    s.onMoveB = asGraphics(getObject(u, goMoveB), "CSwitchButton 0x10056690 (goonmoveb is no graphics object)");
    const gfx::Rect r = objects::propertyRect(&el, "RECT");
    if (!(r.x1 <= r.x0 || r.y1 <= r.y0)) s.setActiveRect(r);
    // SetOnMove(+0x70) and its Visible(false), then SetOnMove(+0x6c) and its Visible(false): onMove is +0x6c's
    s.setOnMove(s.onMoveB, nullptr);
    if (s.onMoveB) s.onMoveB->setVisible(false);
    s.setOnMove(s.onMoveA, nullptr);
    if (s.onMoveA) s.onMoveA->setVisible(false);
    auto snd = [&](const std::string& name) -> SoundPlayer* {
        return asSound(getObject(u, name), "CSwitchButton 0x10056690 (an object of the unit's that is no CSound4)");
    };
    s.setOnClickA(a, snd(sfxA));
    s.setOnClickB(b, snd(sfxB));
    // goona's graphic, when there is one, is the accent too
    if (a) s.accent(a);
    s.enable(enabled);
    s.draggable = dragging;
    // CControl::addNotifier(the unit's +0x18): no notice in the port; setUnit 0x10056f50 (the hotspot's +0x4c)
    s.setUnit(&eng.input().unit());
    return m;
}

}

std::string unitEntryKindRisp(const objects::PlaylistItemRisp* item) {
    auto* m = dynamic_cast<const Made*>(item);
    return m ? m->kind : std::string();
}

objects::Object* unitEntryObjectRisp(const objects::PlaylistItemRisp* item) {
    auto* m = dynamic_cast<const Made*>(item);
    return m ? m->obj.get() : nullptr;
}

objects::SwitchButtonRicRiuRisp* unitEntrySwitchButtonRisp(const objects::PlaylistItemRisp* item) {
    auto* m = dynamic_cast<const Made*>(item);
    return m ? m->sw.get() : nullptr;
}

SoundPlayer* unitEntrySoundRisp(const objects::PlaylistItemRisp* item, bool* loop) {
    auto* m = dynamic_cast<const Made*>(item);
    if (m && loop) *loop = m->sndLoop;
    return m ? m->snd.get() : nullptr;
}

objects::SeqNode* unitEntrySequenceRisp(const objects::PlaylistItemRisp* item) {
    auto* m = dynamic_cast<const Made*>(item);
    return m ? m->seq.root : nullptr;
}

std::vector<const void*> unitEntrySequenceNotifiersRisp(const objects::PlaylistItemRisp* item) {
    std::vector<const void*> keys;
    if (auto* m = dynamic_cast<const Made*>(item))
        for (auto& n : m->seqNotifiers) keys.push_back(n.first);
    return keys;
}

std::vector<const script::CnvElement*> unitResolveObjectsRisp(Engine& eng, objects::Container* window, UnitRisp& u,
                                                              const std::vector<const script::CnvElement*>& elements) {
    std::vector<const script::CnvElement*> left = elements;
    auto takeOut = [&](const script::CnvElement* el) {
        for (auto it = left.begin(); it != left.end(); ++it)
            if (*it == el) {
                left.erase(it);
                return;
            }
    };
    // addObject 0x1005da00 (its name test is of the unit's own name) / the playables' add (vt 0x28) or insertAt(0)
    auto listObject = [&](std::unique_ptr<Made> m, const std::string& name) {
        Made* p = m.get();
        std::shared_ptr<Made> own(std::move(m));
        unitAddObjectRisp(u, UnitRisp::Entry{name, [own] {}, p});
    };
    auto listPlayable = [&](std::unique_ptr<Made> m, const std::string& name, bool atFront) {
        Made* p = m.get();
        std::shared_ptr<Made> own(std::move(m));
        UnitRisp::Entry e{name, [own] {}, p};
        if (atFront) u.playables.insert(u.playables.begin(), std::move(e));
        else u.playables.push_back(std::move(e));
    };
    for (const script::CnvElement* el : elements) {
        if (!el || !el->has("TYPE")) continue;
        const std::string type = el->get("TYPE");
        auto m = std::make_unique<Made>();
        m->eng = &eng;
        m->kind = type;
        if (type == "_IMAGE") {
            // CImage(CWindow*, CMElement*) 0x10023770, putOnCanvas, addObject
            m->obj = objects::Image::fromElement(window, *el);
            putOnCanvas(eng, m->drawable(), *el);
            takeOut(el);
            listObject(std::move(m), el->name);
        } else if (type == "_ANIMO") {
            // CAnimo6(CWindow*, CMElement*) 0x1000af10, the CPlayable's name, putOnCanvas, putOnPlayList, the playables
            m->obj = objects::Animo::fromElement(window, *el);
            m->obj->setName(el->name);
            putOnCanvas(eng, m->drawable(), *el);
            putOnPlayList(u, m.get(), *el);
            takeOut(el);
            listPlayable(std::move(m), el->name, false);
        } else if (type == "SOUND") {
            // CSound4(CWindow*, CMElement*) 0x10051d40: CPlayable(window), +0xb4 0, CreatePrimarySoundBuffer; the name
            // (+4) GetSoundFXFullPath 0x10062f10 of "filename"; "preload" true and a name longer than 0: load
            // 0x10051ad0; "loop" into +0xc4 (Play, Play(bool), load and OnWAVFinished do not read it);
            // "flushAfterPlayed" into +0xe0. no CSoundManager::add (the ctor 0x10051c50 has it): CSoundManager::play
            // 0x10052360 finds no node, domodal never calls OnWAVFinished: no finished notice, no flush. no
            // resources, no observer, no behaviours. then CPlayable::setName (the entry has it), putOnPlayList, the
            // playables
            const std::string file = prop(*el, "filename");
            m->snd = std::make_unique<SoundPlayer>(eng.clock(), eng.mixer(), nullptr);
            m->snd->fileName = resolveSoundFX(file);
            auto pcm = file.empty() ? nullptr : eng.resources().sound(m->snd->fileName);
            if (propBool(*el, "preload") && (!file.empty() || !folders().wavs.empty())) {
                m->snd->setData(pcm);
                m->soundLoadCheck();
            } else {
                m->snd->setFile(pcm);
            }
            m->sndLoop = propBool(*el, "loop");
            m->snd->setFlushAfterPlayed(propBool(*el, "flushAfterPlayed"));
            putOnPlayList(u, m.get(), *el);
            takeOut(el);
            listPlayable(std::move(m), el->name, false);
        } else if (type == "FONT") {
            // CFont5(CWindow*, CMElement*) 0x1001c4b0; "default" true: CApplication::setDefaultFont; addObject
            m->font = std::make_unique<objects::Font5>(window, el);
            takeOut(el);
            if (propBool(*el, "default")) eng.setDefaultFont(m->font.get());
            listObject(std::move(m), el->name);
        } else if (type == "_BUTTON") {
            auto b = makeButton(eng, window, *el, u);
            b->eng = &eng;
            b->kind = type;
            takeOut(el);
            listObject(std::move(b), el->name);
        } else if (type == "SWITCHBUTTON") {
            auto s = makeSwitchButton(eng, *el, u);
            s->eng = &eng;
            s->kind = type;
            takeOut(el);
            listObject(std::move(s), el->name);
        } else if (type == "TEXT" || type == "MTEXT") {
            // CText5 / CMultilineText5(CWindow*, CMElement*, CUnit6*) 0x10057c10 / 0x10058340: the font is the
            // unit's object of that name (vt 0x50)
            auto unitFont = [&u](const std::string& name) -> objects::Font5* {
                Made* f = getObject(u, name);
                return f ? f->font.get() : nullptr;
            };
            if (type == "TEXT") m->text = objects::makeText5Risp(window, *el, unitFont);
            else m->mtext = objects::makeMultilineText5Risp(window, *el, unitFont);
            takeOut(el);
            listObject(std::move(m), el->name);
        } else if (type == "SEQUENCE") {
            // CMultimediaSequenceCreator::load(window, name + ".seq", +0xc8) 0x10044ec0; null: nothing listed, the
            // element stays. else CPlayable::addNotifier(the unit's +0x1c side), CPlayable::setName(the element's
            // name), putOnPlayList, the element taken out, insertAt(0)
            const std::string file = el->name + ".seq";
            auto data = platform::vfs().read(resolveFile(file, window ? window->fileDir() : std::string()));
            m->seq = objects::loadSequence(eng, window, data ? *data : std::string(), file);
            if (!m->seq.root) continue;
            Made* mp = m.get();
            m->seq.root->sequence = [mp](objects::SeqNode*, int code) { mp->seqNotify(code); };
            m->seqAddNotifier(&u, [&u](int code) { unitOnPlayableRisp(u, code); });
            m->seq.root->name = el->name;
            putOnPlayList(u, m.get(), *el);
            takeOut(el);
            listPlayable(std::move(m), el->name, true);
        } else if (type == "SIMPLEFONT") {
            // CSimpleFont6(CWindow*, CMElement*) 0x1004f330, setName, addObject
            m->simpleFont = objects::SimpleFont::fromElement(window, el);
            // setName (CXObject +0x10): the port's font keeps no name; the unit's entry has it
            takeOut(el);
            listObject(std::move(m), el->name);
        } else if (type == "FONTSCOLLECTION") {
            // CFontCollection(CWindow*, CUnit6*, CMElement*) 0x1001cbd0, setName, addObject
            auto unitObject = [&u](const std::string& name) -> objects::SimpleFont* {
                Made* f = getObject(u, name);
                return f ? f->simpleFont.get() : nullptr;
            };
            m->simpleFont = objects::makeFontCollectionUnitRisp(*el, unitObject);
            // setName (CXObject +0x10): the port's font keeps no name; the unit's entry has it
            takeOut(el);
            listObject(std::move(m), el->name);
        }
    }
    return left;
}

}
