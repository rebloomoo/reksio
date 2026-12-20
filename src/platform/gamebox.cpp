#include "platform/gamebox.h"
#include "platform/pointerback.h"

#include "engine/state/container.h"
#include "platform/datamenu.h"
#include "platform/tas.h"

#include <algorithm>
#include <map>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <utility>

namespace bloomoo::platform {

GameBox::GameBox(const Game& g, const std::string& dataRoot, int pictureW, int pictureH) : game_(g) {
    if (loadLauncherLook(dataRoot, look_)) make(pictureW, pictureH);
}

GameBox::GameBox(const Game& g, LauncherLook look, int pictureW, int pictureH) : game_(g), look_(std::move(look)) {
    if (look_.font) make(pictureW, pictureH);
}

void GameBox::make(int pictureW, int pictureH) {
    pictureW_ = pictureW, pictureH_ = pictureH;
    // decoded once, as the launcher's (gamepicker.cpp pickGame)
    if (!look_.hoverSound.empty()) hoverPcm_ = audio::decodeSound(look_.hoverSound);
    if (!look_.clickSound.empty()) clickPcm_ = audio::decodeSound(look_.clickSound);
    menu_ = std::make_unique<TileMenu>(game_);
    // its "load save": the picked file in the drop's own pane, this game's saves only
    menu_->onPicked = [this](const std::string& buf) {
        dropzip::Where w;
        w.mode = dropzip::Where::GameLoad;
        w.forGame = game_.key;
        w.inGame = true;
        w.game = game_.key;
        w.release = engine::state::runRelease();
        for (const Game* b : builtGames()) w.built.push_back(b->key);
        dropped(dropzip::forButton(dropzip::classify(buf, w.built), w), w, mx_, my_);
    };
    menu_->onReplaced = [this](const std::vector<savezip::File>& files, const savezip::GamePlay& play, const savezip::GameStates& states) {
        replaced_ = files;
        playAfter_ = play;
        statesAfter_ = states;
        endGame_ = true;
    };
    rebuild();
}

// light red, as the close button's x (gamepicker.cpp Modal::draw); the page's slot line grey (#aaa)
static constexpr uint16_t kRed = (uint16_t)((0xff >> 3) << 11 | (0x80 >> 2) << 5 | 0x80 >> 3);
static constexpr uint16_t kGrey = (uint16_t)((0xaa >> 3) << 11 | (0xaa >> 2) << 5 | 0xaa >> 3);
// the slot's line and buttons right of its picture (the page's 64 px img and 8 px gap)
static constexpr int kSlotIndent = stateslots::kPicW + 8;

std::vector<ModalRow> GameBox::boxRows() {
    // the page's rows in its order: its two save buttons (the launcher menu's, without its playtime rows), the two
    // states, the message, the slots
    std::vector<ModalRow> rows;
    if (!statesOnly_)
        for (auto& r : menu_->rows())
            if (r.label == "download save" || r.label == "load save") rows.push_back(std::move(r));
    if (!statesOnly_ && tasRows_) {
        rows.push_back({"start tas recording", [] { return std::string("start"); }, [this] { act("tas:here"); }});
        // named and shown as the launcher's (its esc menu's and a game's menu's: "...", a tip)
        // (shift held as it is pressed: the movie plays in enhanced mode)
        rows.push_back({"play tas recording...", [] { return std::string("open"); }, [this] { act(tas::shiftHeld() ? "tas:play+shift" : "tas:play"); }});
        rows.back().tip = "play a tas movie of this game: the dialog opens in its tas folder (shift: in enhanced mode)";
    }
    // what a save and a load are doing shows in place of the row's value, in its colour: "saving...",
    // then "state saved (12 kB)" for kSavedMs; a slot's "loading..." until the game starts again. a refusal is the
    // message's. no "load state" row on the desktop: a slot loads by its own button
    rows.push_back({"save state", [this] { return saveValue(); }, [this] { act("saveState"); }});
    // the message, cut into lines as a refusal is (dropzip.h wrap)
    // (at most kMessageLines: a line of the list stays in the 600 px picture)
    std::vector<std::string> said = dropzip::wrap(msg_, 66);
    if (said.size() > (size_t)kMessageLines) said.resize((size_t)kMessageLines), said.back() += " ...";
    for (auto& l : said) rows.push_back({"", [l] { return l; }, nullptr, (uint16_t)(msgErr_ ? kRed : 0)});
    // every slot, in the list that scrolls under the rows above (rebuild: Modal::setList)
    listFirst_ = rows.size();
    for (size_t i = 0; i < slots_.size(); i++) {
        const stateslots::Slot& sl = slots_[i];
        ModalRow what{stateslots::line(sl.scene, sl.savedAt), [] { return std::string(); }, nullptr, 0, kGrey};
        what.indent = kSlotIndent;
        what.pic = pics_[i];
        rows.push_back(std::move(what));
        const std::string k = std::to_string(i);
        ModalRow load{"", [this, i] { return std::string(stateFromBox_ && loadingSlot_ == i ? "loading..." : "load"); }, [this, k] { act("load" + k); }};
        load.indent = kSlotIndent;
        load.centered = load.framed = true;
        rows.push_back(std::move(load));
        ModalRow dl{"", [] { return std::string("download"); }, [this, k] { act("download" + k); }};
        dl.beside = dl.centered = dl.framed = true;
        rows.push_back(std::move(dl));
        ModalRow del{"", [] { return std::string("delete"); }, [this, k] { act("delete" + k); }, kRed};
        del.beside = del.centered = del.framed = true;
        rows.push_back(std::move(del));
    }
    // the very bottom, under the list: back to the launcher, as the launcher's "exit game" looks (gamepicker.cpp)
    if (launcherBack_) {
        rows.push_back({"exit to launcher", nullptr, [this] { act("toLauncher"); }, 0, kLauncherYellow});
        rows.back().nudge = 5;
    }
    return rows;
}

// where each game's box was left, in the process: a load ends the game and starts it again with a box
// of its own, which opens with the list where the one before left it
static std::map<std::string, GameBox::Kept>& keptBoxes() {
    static std::map<std::string, GameBox::Kept> k;
    return k;
}

void GameBox::remember() {
    if (!modal_) return;
    Kept& k = keptBoxes()[game_.key];
    // (a box with no list yet, the slots not read: nothing of it to keep)
    if (modal_->hasList()) k.scroll = modal_->scroll();
}

const GameBox::Kept& GameBox::kept(const std::string& game) { return keptBoxes()[game]; }
void GameBox::forgetKept() { keptBoxes().clear(); }

void GameBox::rebuild() {
    dirty_ = false;
    if (!look_.font || !menu_) return;
    const bool wasOpen = modal_ && modal_->isOpen();
    const int hover = modal_ ? modal_->hover() : -1;
    // the old pane goes without its onClose: the menu stays as it is. the first one of this box takes the list where
    // the game's box before left it (clamped to this list by setScroll)
    remember();
    const int scroll = modal_ && modal_->hasList() ? modal_->scroll() : keptBoxes()[game_.key].scroll;
    const std::unique_ptr<Modal> old = std::move(modal_);
    modal_ = std::make_unique<Modal>(*look_.font, "saves", boxRows(), pictureW_, pictureH_);
    // the slots' list: three and a half slots high (the last one cut in its middle says there is more), as many as there
    // are when they are fewer, less when a long message leaves the 600 px picture no room for it
    if (!slots_.empty()) {
        // (the exit row under the list takes a line of the room)
        const size_t listEnd = listFirst_ + 4 * slots_.size();
        const int under = listEnd < modal_->rows().size() ? kSettingsRowH : 0;
        const int fixed = modal_->lineOf(listFirst_) * kSettingsRowH, room = pictureH_ - 64 - fixed - under;
        const int all = (int)slots_.size() * kSlotH;
        modal_->setList(listFirst_, std::max(kSettingsRowH, std::min({all, kSlotsShownPx, room})), listEnd);
        modal_->setScroll(scroll);
    }
    modal_->onHover = [this] { hovered(); };
    modal_->onClick = [this] { clicked(); };
    modal_->onClose = [this] {
        if (menu_) menu_->closed();
        // a dialog still up answers into nothing (as the menu's)
        downloadAsk_.reset();
        downloadZip_.clear();
    };
    if (wasOpen) {
        modal_->open();
        // whose the hover was (the keys' stays theirs: navgrid.h)
        if (old) modal_->keepKeysOf(*old);
        if (hover >= 0 && hover < (int)modal_->rows().size() && modal_->rows()[(size_t)hover].act) modal_->setHover(hover);
        else modal_->pointer(0, mx_, my_);
    }
}

void GameBox::hovered() {
    // the launcher's: at its volume and pan, when the mixer plays (gamepicker.cpp hoverPlay)
    if (sound_ && sound_->active() && hoverPcm_ && sound_->play(hoverPcm_, 0, 0, false)) soundsPlayed_++;
    if (onHover) onHover();
}

void GameBox::wakeSound() {
    // the box's own mixer, beside the game's (ownSound), once
    if (!wantSound_ || ownMixer_) return;
    ownMixer_ = std::make_unique<audio::Mixer>();
    if (ownMixer_->open()) sound_ = ownMixer_.get();
    else std::fprintf(stderr, "game box: no audio device for its sounds\n");
}

void GameBox::clicked() {
    if (sound_ && sound_->active() && clickPcm_ && sound_->play(clickPcm_, 0, 0, false)) clicksPlayed_++;
    if (onClick) onClick();
}

void GameBox::closeSound() {
    if (sound_ == ownMixer_.get()) sound_ = nullptr;
    ownMixer_.reset();
    wantSound_ = false;
}

void GameBox::say(const std::string& text, bool err) {
    msg_ = text, msgErr_ = err;
    dirty_ = true;
}

void GameBox::setStateDir(const std::string& dir) {
    stateDir_ = dir;
    readSlots();
    rebuild();
}

void GameBox::readSlots() {
    slots_ = stateDir_.empty() ? std::vector<stateslots::Slot>() : stateslots::list(stateDir_);
    pics_.clear();
    for (auto& sl : slots_) pics_.push_back(std::make_shared<const formats::Bitmap>(stateslots::picture(sl.thumb)));
}

dropzip::Where GameBox::here() const {
    dropzip::Where w;
    w.inGame = true;
    w.game = game_.key;
    w.release = engine::state::runRelease();
    for (const Game* b : builtGames()) w.built.push_back(b->key);
    return w;
}

void GameBox::press(const std::string& key) {
    act(key);
    if (dirty_) rebuild();
}

void GameBox::act(const std::string& key) {
    auto slotOf = [&](const char* head, size_t& i) {
        const size_t h = std::char_traits<char>::length(head);
        if (key.compare(0, h, head) != 0 || key.size() == h || !std::isdigit((unsigned char)key[h])) return false;
        i = (size_t)std::stoul(key.substr(h));
        return i < slots_.size();
    };
    size_t i = 0;
    if (key == "saveState") {
        // web/saves.js semSaveTap
        if (saveWanted_) return;
        saveWanted_ = true;
        saveAskedAt_ = now_;
        savedUntil_ = 0;
        // the message of before goes, as the page's say does
        say("");
    } else if (slotOf("load", i)) loadSlot(i);
    else if (slotOf("download", i)) downloadSlot(i);
    else if (slotOf("delete", i)) deleteSlot(i);
    else if (key.rfind("tas:", 0) == 0) {
        tas_ = key.substr(4);
        std::fprintf(stderr, "game box: tas %s\n", tas_.c_str());
    } else if (key == "toLauncher" && launcherBack_) {
        std::fprintf(stderr, "game box: exit to launcher\n");
        toLauncher_ = true;
    }
}

void GameBox::setLauncherBack(bool on) {
    if (launcherBack_ == on) return;
    launcherBack_ = on;
    rebuild();
}

void GameBox::saved(const std::string& zip) {
    if (!saveWanted_) return;
    saveWanted_ = false;
    stateslots::Slot sl;
    std::string why;
    if (!stateslots::put(stateDir_, zip, sl, why)) {
        say("no state saved: " + stateslots::whyText(why), true);
        return rebuild();
    }
    readSlots();
    // the new slot, the newest, at the list's top in view
    if (modal_) modal_->setScroll(0);
    savedText_ = fitSaved(sl.size);
    savedUntil_ = now_ + kSavedMs;
    std::fprintf(stderr, "state box: %s\n", savedText_.c_str());
    rebuild();
}

std::string GameBox::saveValue() const {
    if (saveWanted_) return "saving...";
    return now_ < savedUntil_ ? savedText_ : "save";
}

std::string GameBox::fitSaved(size_t bytes) const {
    // right of the row's label, a gap of the label's width between (the value's place in the 640 px pane): the
    // whole words, then without "state", then "saved" alone when even that is wider (it never is: "state saved
    // (1023 kB)" is less than half of it)
    const std::string size = stateslots::sizeText(bytes);
    if (!look_.font) return "state saved (" + size + ")";
    const PickerRect label = launcherTextInk(*look_.font, "save state");
    const int room = (640 - 24) - 16 - 2 * (label.x + label.w);
    for (std::string t : {"state saved (" + size + ")", "saved (" + size + ")"})
        if (launcherTextInk(*look_.font, t).w <= room) return t;
    return "saved";
}

void GameBox::notSaved(const std::string& why, bool busy) {
    if (!saveWanted_) return;
    // the page asks again until its wait runs out, and then says the last reason
    if (busy && now_ - saveAskedAt_ < kSaveWaitMs) return;
    saveWanted_ = false;
    say("no state saved: " + stateslots::whyText(why), true);
    rebuild();
}

void GameBox::loadSlot(size_t i) {
    std::string zip;
    if (!stateslots::zipOf(slots_[i], zip)) {
        readSlots();
        return say("not loaded: that state is gone", true);
    }
    // at once, as the page's slot load (web/saves.js semLoadSlot): the game checks it (another game, another release,
    // an older build; changed game data loads) and starts again from it, or the box says why (loadRefused)
    std::fprintf(stderr, "state box: load slot %s\n", slots_[i].name.c_str());
    say("");
    stateZip_ = std::move(zip);
    stateFromBox_ = true;
    loadingSlot_ = i;
}

void GameBox::loadRefused(const std::string& why) {
    if (!stateFromBox_) return refuse("load this state?", why);
    stateFromBox_ = false;
    say("not loaded: " + stateslots::whyText(why), true);
    std::fprintf(stderr, "state box: %s\n", msg_.c_str());
    rebuild();
}

void GameBox::downloadSlot(size_t i) {
    if (downloadAsk_) return;
    if (!stateslots::zipOf(slots_[i], downloadZip_)) {
        readSlots();
        return say("that state is gone", true);
    }
    const int64_t at = slots_[i].savedAt > 0 ? slots_[i].savedAt : (int64_t)std::time(nullptr);
    downloadAsk_ = askSaveZip(stateslots::zipName((std::time_t)at, game_.key));
}

void GameBox::deleteSlot(size_t i) {
    // at the first press, as the page's one tap
    if (!stateslots::remove(slots_[i])) say("the state was not deleted", true);
    readSlots();
    dirty_ = true;
}

void GameBox::open(uint64_t nowMs, int x, int y, bool statesOnly) {
    if (!modal_ || isOpen()) return;
    wakeSound();
    statesOnly_ = statesOnly;
    mx_ = x, my_ = y;
    now_ = nowMs;
    menu_->tick(nowMs);
    // the slots as the folder has them now, the message gone (the page's open)
    msg_.clear();
    readSlots();
    rebuild();
    modal_->open();
    // where the pointer is now decides the hover at once, as a move would: a button lit only with the pointer on it
    // (after a load the box's button before was lit again with the pointer elsewhere until a move)
    modal_->pointer(0, mx_, my_);
}

void GameBox::setSaveDir(const std::string& dir) {
    if (menu_) menu_->setSaveDir(dir);
}

void GameBox::loadFile(const std::string& path) {
    if (!menu_) return;
    menu_->openPicked(path);
    if (menu_->page().importPending) menu_->press("import");
    // its pane (the drop's own) answered yes, and the replaced pane taken at once: the checks' run goes on to the end
    if (drop_ && drop_->isOpen() && !replacedOpen_) drop_->key(SDLK_RETURN);
    if (replacedOpen_ && drop_) drop_->close();
}

void GameBox::close() {
    if (drop_) drop_->close();
    remember();
    if (modal_) modal_->close();
}

void GameBox::tick(uint64_t nowMs) {
    now_ = nowMs;
    if (replacedOpen_ && nowMs - replacedAt_ >= dropzip::kReplacedMs && drop_) drop_->close();
    if (modal_ && modal_->isOpen()) menu_->tick(nowMs);
    if (downloadAsk_)
        if (auto path = downloadAsk_->take()) {
            downloadAsk_.reset();
            if (!path->empty()) {
                std::string p = *path, l = p;
                for (auto& c : l) c = (char)std::tolower((unsigned char)c);
                if (l.size() < 4 || l.compare(l.size() - 4, 4, ".zip") != 0) p += ".zip";
                if (savezip::writeFile(p, downloadZip_)) say("state downloaded");
                else say("could not write it", true);
            }
            downloadZip_.clear();
        }
    if (dirty_) rebuild();
}

void GameBox::key(SDL_Keycode k) {
    // the replaced pane: any key closes it
    if (replacedOpen_ && drop_) return drop_->close();
    if (Modal* m = up()) m->key(k);
    if (dirty_) rebuild();
}

void GameBox::pointer(int kind, int x, int y) {
    mx_ = x, my_ = y;
    // the replaced pane: a click anywhere closes it
    if (replacedOpen_ && drop_ && kind == 2) return drop_->close();
    if (Modal* m = up()) m->pointer(kind, x, y);
    if (dirty_) rebuild();
}

void GameBox::cancelPointer() {
    if (Modal* m = up()) m->cancelPress();
}

void GameBox::wheel(float dy) {
    if (Modal* m = up()) m->wheel(dy, mx_, my_);
}

void GameBox::showAsk(const dropzip::Ask& a, std::function<void()> yes, bool back) {
    if (!look_.font) return;
    wakeSound();
    if (modal_ && modal_->isOpen()) {
        // the box's own goes without its onClose (its menu stays as it is)
        auto keep = std::move(modal_->onClose);
        modal_->onClose = nullptr;
        modal_->close();
        modal_->onClose = std::move(keep);
    }
    int yesRow = -1;
    auto rows = dropzip::askRows(a, std::move(yes), [this, back] {
        if (drop_) drop_->close();
        if (back && modal_) {
            modal_->open();
            modal_->pointer(0, mx_, my_);
        }
    }, &yesRow);
    drop_ = std::make_unique<Modal>(*look_.font, a.title, std::move(rows), pictureW_, pictureH_);
    drop_->onHover = [this] { hovered(); };
    drop_->onClick = [this] { clicked(); };
    drop_->open();
    // enter loads at once, escape cancels; the pointer where it is decides once it moves
    drop_->setHover(yesRow >= 0 ? yesRow : (int)drop_->rows().size() - 1);
}

void GameBox::showReplaced(const std::string& text) {
    if (!look_.font) {
        endGame_ = true;
        return;
    }
    // shown before the restart (the game held under it), then the game ends and starts again: at kReplacedMs, or at
    // the x, a key or a click
    replacedOpen_ = true;
    replacedAt_ = now_;
    drop_ = std::make_unique<Modal>(*look_.font, dropzip::kReplacedTitle, dropzip::replacedRows([text] { return text; }), pictureW_, pictureH_);
    drop_->onHover = [this] { hovered(); };
    drop_->onClose = [this] {
        if (!replacedOpen_) return;
        replacedOpen_ = false, endGame_ = true;
#ifndef __EMSCRIPTEN__
        // gone by itself, by the x, a key or a click: the window's cursor and the real pointer as in play, for the
        // game that starts again
        // (pointerback.h)
        pointerBack({false, true});
#endif
    };
    drop_->open();
    std::fprintf(stderr, "load save: %s\n", text.c_str());
}

void GameBox::refuse(const std::string& title, const std::string& why) {
    dropzip::Ask a;
    a.title = title;
    a.note = why;
    showAsk(a, nullptr);
}

void GameBox::message(const std::string& title, const std::string& text) {
    if (!look_.font) return;
    wakeSound();
    if (modal_ && modal_->isOpen()) {
        auto keep = std::move(modal_->onClose);
        modal_->onClose = nullptr;
        modal_->close();
        modal_->onClose = std::move(keep);
    }
    auto rows = messageRows(*look_.font, text, [this] {
        if (drop_) drop_->close();
    });
    drop_ = std::make_unique<Modal>(*look_.font, title, std::move(rows), pictureW_, pictureH_);
    drop_->noX = true;
    drop_->onHover = [this] { hovered(); };
    drop_->onClick = [this] { clicked(); };
    drop_->open();
    drop_->setHover((int)drop_->rows().size() - 1);
}

void GameBox::dropped(const std::string& buf, const dropzip::Where& w, uint64_t nowMs, int x, int y) {
    (void)nowMs;
    if (!modal_) return;
    dropped(dropzip::classify(buf, w.built), w, x, y);
}

void GameBox::dropped(const dropzip::Found& f, const dropzip::Where& w, int x, int y) {
    if (!modal_) return;
    mx_ = x, my_ = y;
    dropzip::Ask a = dropzip::decide(f, w);
    std::fprintf(stderr, "drop: %s%s\n", a.title.c_str(), a.note.empty() ? "" : (": " + a.note).c_str());
    auto said = [this](const std::string& title, const std::string& why) { refuse(title, why); };
    switch (a.act) {
    case dropzip::Act::LoadState:
        showAsk(a, [this, zip = f.zip] {
            stateZip_ = zip;
            stateFromBox_ = false;
        });
        break;
    case dropzip::Act::ReplaceGame:
        showAsk(a, [this, said, files = f.files, play = f.play, states = f.states] {
            std::string why;
            if (!savezip::replaceFolder(menu_->saveDir(), files, why)) return said("saves", savezip::shortWhy(why));
            replaced_ = files;
            playAfter_ = play;
            statesAfter_ = states;
            showReplaced(dropzip::loadedText(files.size(), states.has ? (long)states.files.size() : -1));
        });
        break;
    case dropzip::Act::LoadAll:
        showAsk(a, [this, said, data = f.data] {
            std::string why;
            DataMenu dm(builtGames());
            if (!dm.apply(data, why)) return said("all data", savezip::shortWhy(why));
            if (data.hasSettings) settingsAfter_ = settings();
            // the running game's folder as the zip left it, written again after the game's own way out
            replaced_ = savezip::folderFiles(menu_->saveDir());
            size_t n = 0;
            long st = -1;
            for (auto& [k, l] : data.games) n += l.size();
            for (auto& [k, l] : data.discs) n += l.size();
            for (auto& [k, l] : data.states) st = (st < 0 ? 0 : st) + (long)l.size();
            showReplaced(dropzip::loadedText(n, st));
        });
        break;
    default:
        showAsk(a, nullptr);
        break;
    }
}

bool GameBox::takeState(std::string& zip) {
    if (stateZip_.empty()) return false;
    if (dirty_) rebuild();
    zip = std::move(stateZip_);
    stateZip_.clear();
    return true;
}

const gfx::Surface& GameBox::compose(const gfx::Surface& under) {
    const int mx = mx_, my = my_;
    out_ = under;
    Modal* m = up();
    if (!m) return out_;
    m->draw(out_);
    // the launcher's hand: the active one over the x and the buttons
    int which = m->hover() >= 0 || m->closeHover() ? 1 : 0;
    const formats::Bitmap& h = look_.hand[which];
    if (!h.px.empty() && mx > -1000) gfx::blit(out_, h, mx + look_.handX[which], my + look_.handY[which], 255);
    return out_;
}

}
