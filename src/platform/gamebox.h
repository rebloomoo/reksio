#pragma once
// the game options box of the desktop (the mac app): what the page's save box (web/saves.js) is on the web, opened over a
// running game by escape (esckey.h). the launcher's pane (Modal, gamepicker.h) in the launcher's look, with the page's
// rows in the page's order: download save and load save (the game's menu in the launcher has the same, tilemenu.h:
// sdl's save and open dialogs, the same zip), then save state (no "load state" here: the page keeps
// its), then the box's message, then the save
// state slots, the newest first (the page's slot list): each its picture (the thumb at 64 x 48, left), its line
// (scene and date) and under it load, download and delete.
// the states are the engine's semantic state (engine/state/savestate.h), the page's own file: a slot is that zip in
// states-<game>/ (a disc's states-<game>-disc-<tag>/) beside the save folder (stateslots.h), so a slot's download
// loads on the page and a zip of the page's loads here. "save state" asks the game for its state at the end of a pass
// (wantSave, app_main.cpp), a slot's "load" loads that one: at once, as the page's
// (only a dropped file asks first, "load this state?"); the game checks it as it does a dropped one and starts again
// from it, or the box's message says why ("not loaded: ..."); "download" asks sdl's save dialog where; "delete"
// deletes at once, as the page's one tap. the slots lie in a list that scrolls (Modal::setList), three and a half
// slots high: the half one cut at the bottom says there is more (the page's shows two and a half).
// while it is up the game holds as it does behind the page's box (the window as if in the background), the mouse and
// the keys are the box's. a load of saves ends the game and starts it again in the same window, as the page's starts
// it again in the same page: what the game writes on its way out goes under them, so they are written
// again after it (replaced(), app_main.cpp runMain).
// a zip dropped on the window over the game (dropzip.h) opens a pane of its own in the box's place: what it is and
// "load" / "cancel", or the refusal. its saves and all data go in as "load save" does (the game starts again), a state
// is handed to the game (takeState) to start again from, as a slot's load is
#include "audio/mixer.h"
#include "audio/pcm.h"
#include "formats/font.h"
#include "gfx/surface.h"
#include "platform/dropzip.h"
#include "platform/gamepicker.h"
#include "platform/games.h"
#include "platform/savezip.h"
#include "platform/settings.h"
#include "platform/stateslots.h"
#include "platform/tilemenu.h"

#include <SDL3/SDL.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace bloomoo::platform {

class GameBox {
public:
    // the launcher's look from dataRoot (loadLauncherLook); not ready() without it
    GameBox(const Game& g, const std::string& dataRoot, int pictureW, int pictureH);
    // made with this look instead (the checks)
    GameBox(const Game& g, LauncherLook look, int pictureW, int pictureH);
    bool ready() const { return modal_ != nullptr; }
    bool isOpen() const { return (modal_ && modal_->isOpen()) || (drop_ && drop_->isOpen()); }
    // the pointer at x, y (picture pixels) as it opens. statesOnly: the five finger tap's, the states alone as in the
    // page's box a touch opened
    void open(uint64_t nowMs, int x, int y, bool statesOnly = false);
    bool statesOnly() const { return statesOnly_; }
    void close();
    // once a frame while it is up
    void tick(uint64_t nowMs);
    // a key's press while it is up: escape closes it (Modal::key)
    void key(SDL_Keycode k);
    // the pointer in picture pixels: kind 0 a move, 1 a press, 2 a lift
    void pointer(int kind, int x, int y);
    // the press under way goes without a lift (a finger the system cancelled): nothing pressed, no drag
    void cancelPointer();
    // whether the box takes a finger of a touch device of this type as its pointer: a screen's (and one sdl does not
    // know, the checks' pushed ones), never a trackpad's (its fingers come beside the mouse events it makes)
    static bool takesFinger(SDL_TouchDeviceType t) { return t != SDL_TOUCH_DEVICE_INDIRECT_ABSOLUTE && t != SDL_TOUCH_DEVICE_INDIRECT_RELATIVE; }
    // the mouse wheel or the trackpad (sdl's y, flipped already): the slots' list scrolls
    void wheel(float dy);
    // the picture under it with the box and the launcher's hand where the pointer is over it
    const gfx::Surface& compose(const gfx::Surface& under);
    // the save folder of the running game (--save too)
    void setSaveDir(const std::string& dir);
    // a zip loaded as "load save" does, a second press given when there are saves to replace (the checks: no dialog)
    void loadFile(const std::string& path);
    // saves were loaded: the game is to end, and these go in again after it
    bool endGame() const { return endGame_; }
    // that end, once (the loop takes it the frame it comes)
    bool takeEndGame() {
        const bool e = endGame_ && !endTaken_;
        endTaken_ = endTaken_ || e;
        return e;
    }
    const std::vector<savezip::File>& replaced() const { return replaced_; }
    // "exit to launcher", the box's last row under the slots: in the look of the launcher's "exit
    // game" (its label yellow, no value), only when there is a launcher to go back to (on: the desktop's launcher was
    // shown, strictstop.h strictStopToLauncher). its press ends the game as closing the window does and the launcher
    // starts again (app_main.cpp, strictstop.h startLauncherAgain)
    void setLauncherBack(bool on);
    bool launcherBack() const { return launcherBack_; }
    // the tas tools (tas.h): the box's rows "start tas recording" and "play tas recording" after "load
    // save" (setTasRows, the desktop's game; never the five finger tap's states-only box). a row's press is given once by
    // takeTas, "here" or "play" (the loop closes the box)
    void setTasRows(bool on) {
        tasRows_ = on;
        rebuild();
    }
    std::string takeTas() {
        std::string t;
        t.swap(tas_);
        return t;
    }
    // that press, once (the loop takes it the frame it comes)
    bool takeToLauncher() {
        const bool t = toLauncher_;
        toLauncher_ = false;
        return t;
    }
    // a load of all data's settings and play records, as it wrote them: written again once the game has ended, over
    // what it wrote on its way out (its play clock adds the time since its last write, playtime.cpp ~PlayClock)
    const std::optional<Settings>& settingsAfter() const { return settingsAfter_; }
    // the loaded zip's play record of this game (savezip.h GamePlay), written after the game's own way out (its play
    // clock's last write) as the saves are; has false for a zip with none
    const savezip::GamePlay& playAfter() const { return playAfter_; }
    // and its state slots (has false: a zip of before, the slots stay), written after the game into stateDir()
    const savezip::GameStates& statesAfter() const { return statesAfter_; }
    // the pointer went onto the x or a button, or the arrows moved onto a button (the launcher's hover sound)
    std::function<void()> onHover;
    // a button or the x pressed (Modal::onClick, after the onHover a tap on one not hovered yet has)
    std::function<void()> onClick;
    // the launcher's hover sound (hover.ogg at the volume the launcher plays it, gamepicker.cpp hoverPlay) on each
    // onHover of the box and of its panes, its click sound (click.ogg, clickPlay) the same on each onClick. not on
    // the game's mixer: that one is muted while the box holds the game (app_main.cpp setMuted with the focus), and
    // its voices are the game's (the states, the sound hashes), so a mixer of its own beside it. ownSound: opened by the box the first time it opens (the game's window); setSound:
    // this one instead (the checks), null none. closeSound before SDL_Quit
    void ownSound() { wantSound_ = true; }
    void setSound(audio::Mixer* m) { sound_ = m; }
    void closeSound();
    // the hover and the click sounds started, for the checks
    int soundsPlayed() const { return soundsPlayed_; }
    int clicksPlayed() const { return clicksPlayed_; }
    const Modal* modal() const { return modal_.get(); }
    // the checks (--box-keys row:LABEL): the row of that label pressed as a click presses it
    bool pressRow(const std::string& label) { return modal_ && modal_->pressRow(label); }

    // a zip dropped over the game: its pane, open (the box's own closes)
    void dropped(const std::string& buf, const dropzip::Where& w, uint64_t nowMs, int x, int y);
    // the same for what is known already (a zip of a game's data, read in place: dropzip.h isGameDataFile)
    void dropped(const dropzip::Found& f, const dropzip::Where& w, int x, int y);
    // the pane of a dropped zip while it is up, else null
    const Modal* dropPane() const { return drop_ && drop_->isOpen() ? drop_.get() : nullptr; }
    // a state confirmed: its file, taken (the game checks it and starts again from it, or says why not: refuse)
    bool takeState(std::string& zip);
    // a pane that only says why (a state the running game cannot load)
    void refuse(const std::string& title, const std::string& why);
    // a message of its own (the tas boxes): the text, one yellow "close", no x (messageRows)
    void message(const std::string& title, const std::string& text);
    // the game did not take the state takeState handed over: a slot's load says why in the box's message (the page's
    // "Not loaded: ..."), a dropped one in a pane of its own (refuse)
    void loadRefused(const std::string& why);

    // the folder its save states are kept in (stateslots.h dirBeside), read at once
    void setStateDir(const std::string& dir);
    const std::string& stateDir() const { return stateDir_; }
    const std::vector<stateslots::Slot>& slots() const { return slots_; }
    // "save state" pressed and not answered yet: the game saves at the end of a pass and hands the zip in (saved),
    // or why not (notSaved; busy: asked again after the next pass, given up after kSaveWaitMs with that why)
    bool wantSave() const { return saveWanted_; }
    void saved(const std::string& zip);
    void notSaved(const std::string& why, bool busy);
    // the message under the buttons (the page's .msg), "" for none
    const std::string& message() const { return msg_; }
    bool messageIsError() const { return msgErr_; }
    // a row's key pressed, as its act does (the checks): "saveState", "load<n>", "download<n>",
    // "delete<n>" (n: the slot's place in the list, 0 the newest), "toLauncher"
    void press(const std::string& key);
    // where a game's box was left (its list's scroll), kept in the process over the game's end and start again (a
    // load of a state or of saves): the next box of that game opens there. no button kept lit: the pointer decides
    struct Kept {
        int scroll = 0;
    };
    static const Kept& kept(const std::string& game);
    // the checks: every game's forgotten
    static void forgetKept();

    // the page's wait for the engine's answer (web/saves.js semAsk)
    static constexpr uint64_t kSaveWaitMs = 10000;
    // how long "state saved (12 kB)" stands in place of "save" (2.5 s)
    static constexpr uint64_t kSavedMs = 2500;
    // the save state row's value now: "save", "saving...", or the saved size for kSavedMs; and that text for a size,
    // fitted into the row
    std::string saveValue() const;
    std::string fitSaved(size_t bytes) const;
    // a slot's height in the list (its line and its buttons' line), and the list's: three and a half slots,
    // less when a long message leaves the picture no room
    static constexpr int kSlotH = 2 * kSettingsRowH, kSlotsShownPx = 7 * kSettingsRowH, kMessageLines = 12;

private:
    void make(int pictureW, int pictureH);
    // a pane's onHover and onClick: the sound, then the hook
    void hovered();
    void clicked();
    void wakeSound();
    std::shared_ptr<const audio::Pcm> hoverPcm_, clickPcm_;
    std::unique_ptr<audio::Mixer> ownMixer_;
    audio::Mixer* sound_ = nullptr;
    bool wantSound_ = false;
    int soundsPlayed_ = 0, clicksPlayed_ = 0;
    // the box's rows anew (the slots, the message changed); while it is up it stays up, the same row hovered.
    // asked from inside a row's act: done after it (dirty_)
    void rebuild();
    void remember();
    std::vector<ModalRow> boxRows();
    void say(const std::string& text, bool err = false);
    // a row's act (press without the rebuild: a row's act runs inside the pane)
    void act(const std::string& key);
    size_t listFirst_ = 0;  // the first slot's row
    bool tasRows_ = false;
    std::string tas_;
    void loadSlot(size_t i);
    void downloadSlot(size_t i);
    void deleteSlot(size_t i);
    void readSlots();
    dropzip::Where here() const;
    bool dirty_ = false;
    bool statesOnly_ = false;
    bool launcherBack_ = false, toLauncher_ = false;
    std::string savedText_;
    uint64_t savedUntil_ = 0;
    bool stateFromBox_ = false;
    size_t loadingSlot_ = 0;  // the slot whose load it is (its button says "loading...")  // the state handed over is a slot's (loadRefused)
    std::string stateDir_;
    std::vector<stateslots::Slot> slots_;
    std::vector<std::shared_ptr<const formats::Bitmap>> pics_;
    bool saveWanted_ = false;
    uint64_t saveAskedAt_ = 0, now_ = 0;
    std::string msg_;
    bool msgErr_ = false;
    std::shared_ptr<FileAsk> downloadAsk_;
    std::string downloadZip_;
    const Game& game_;
    LauncherLook look_;
    std::unique_ptr<TileMenu> menu_;
    std::unique_ptr<Modal> modal_;
    std::unique_ptr<Modal> drop_;
    std::string stateZip_;
    // back: its cancel opens the box again (a slot's load), else it closes all
    void showAsk(const dropzip::Ask& a, std::function<void()> yes, bool back = false);
    // the pane after a replace (dropzip.h kReplacedTitle): its going ends the game (endGame)
    void showReplaced(const std::string& text);
    bool replacedOpen_ = false, endTaken_ = false;
    uint64_t replacedAt_ = 0;
    Modal* up() const { return drop_ && drop_->isOpen() ? drop_.get() : modal_ && modal_->isOpen() ? modal_.get() : nullptr; }
    gfx::Surface out_;
    int mx_ = -1000, my_ = -1000;
    int pictureW_ = 800, pictureH_ = 600;
    bool endGame_ = false;
    std::vector<savezip::File> replaced_;
    std::optional<Settings> settingsAfter_;
    savezip::GamePlay playAfter_;
    savezip::GameStates statesAfter_;
};

}
