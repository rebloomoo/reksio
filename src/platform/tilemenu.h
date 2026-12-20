#pragma once
// a game's menu in the launcher (a long press or a right click on its art, gamepicker.cpp): the settings' pane
// (Modal) with these rows only, in this order: playtime and last played (playtime.h, kept in the settings),
// then the download and load of the saves: on the web the save box's (web/saves.js, through web/tilemenu.js), on the
// desktop the same zip through sdl's save and open dialogs (savezip.h, filedialog.h); on the web only, last, the
// clearing of this game's downloaded data after a second press, never the saves
#include "platform/filedialog.h"
#include "platform/gamepicker.h"
#include "platform/games.h"
#include "platform/savezip.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace bloomoo::platform {

// "0s", "59s", "1m 00s", "59m 59s", "1h 00m 00s", "100h 05m 00s"
std::string playedText(int64_t seconds);
// local time, 24 h, "2026-11-12 14:03"; "-" for 0 (never played)
std::string dateText(int64_t unixSeconds);
// megabytes with one decimal: "0.0 MB", "1.5 MB", "1024.0 MB"
std::string mbText(int64_t bytes);
// the clear row's value by the page's size of this game's data: "clear 1.5 MB". counting: no size is known yet and
// the cache is being counted (web/tilemenu.js publishes its running total): "calculating..." until that shows above
// 0.0, then the count as it grows. "clear 0.0 MB" for an empty cache and where there is none
std::string clearText(int64_t cacheGame, bool counting);

// the desktop's save folder of a game: <pref path>/rebloomoo/save-<key>/
std::string desktopSaveDir(const Game& g);
// the packed game's own folder, whatever disc runs (the all data zip's saves/<game>/)
std::string packedSaveDir(const Game& g);
// the desktop's state slot folders of the packed game (states-<key>/) and of a disc (states-<key>-disc-<tag>/), beside
// the save folders, whatever runs (the all data zip's states)
std::string packedStateDir(const Game& g);
std::string discStateDirOf(const Game& g, const std::string& tag);
// where a game's save states are kept on the desktop: <app data>/rebloomoo/states-<game>/, <slot>.zip each. beside the
// save folder, not in it: the game's own saves and "save all data" do not carry them
std::string desktopStateDir(const Game& g);
std::string desktopStateFile(const Game& g, const std::string& slot);
// that folder's own name, states-<game> or states-<game>-disc-<tag> (nothing made)
std::string stateFolderName(const Game& g);
// a game run from a disc image (discid.h saveTag): that game's save and state folders are save-<key>-disc-<tag>/
// and states-<key>-disc-<tag>/ beside the packed game's; "" the packed game's own again
void setDiscSaveTag(const std::string& key, const std::string& tag);
// the tag set last ("" none: the packed game's folders)
const std::string& discSaveTag();
// a game's disc save folders there are: their tags, sorted. the desktop: the save-<key>-disc-<tag>
// folders beside the packed game's; the web: the stores the page knows (web/tilemenu.js Module.discStores)
std::vector<std::string> discSaveTags(const Game& g);
// that disc's folder (the desktop) or store (the web)
std::string discSaveDirOf(const Game& g, const std::string& tag);
// a row's name for it: "disc 2007-03-12 3d4a" (the engine dll's link day, the data print's first letters)
std::string discLabel(const std::string& tag);
// the web's: the game's idbfs store, games.tsv's websave ("/save-rikn") with "-disc-<tag>" for a disc of its own, as
// the desktop's folder; and the name its save states' indexeddb goes by, bloomoo-states-<that> (web/saves.js)
std::string webSaveDirOf(const Game& g);
std::string webStateStore(const Game& g);
// the checks: the save folders under this one instead (<root>/save-<key>/, the discs', states-<key>/, the settings
// file, settings.cpp); "" the pref path again. a run with --save DIR has DIR's parent (BLOOMOO_SAVE_ROOT another
// one), so a check never writes the pref path (app_main.cpp runGame)
void setDesktopSaveRoot(const std::string& root);
const std::string& desktopSaveRoot();
// that game's own save folder is this one (--save DIR), not <root>/save-<key>/: its desktopSaveDir, and its
// packedSaveDir while no disc of it runs. "" none
void setDesktopSaveDirOf(const std::string& key, const std::string& dir);

// a row that acts only on a second press within this long (the first one says to press again)
constexpr uint64_t kConfirmMs = 5000;
// a row's answer (done, an error) shows this long in place of its value
constexpr uint64_t kStatusMs = 4000;

class TileMenu {
public:
    explicit TileMenu(const Game& g);
    ~TileMenu();
    const Game& game() const { return game_; }
    // the rows for the Modal; they point into this
    std::vector<ModalRow> rows();
    // once a frame while the menu is up: the page's answers (web), the confirmations running out
    void tick(uint64_t nowMs);
    // the pane went down
    void closed();
    // the page's state as the engine last read it (web), for the checks
    struct Page {
        int files = -1;  // -1 still reading
        int64_t bytes = 0, newest = 0;
        int64_t cacheGame = -1, cacheAll = -1;  // -1 counting, -2 no cache in this browser
        bool importPending = false, busy = false;
        bool counting = false;  // no size yet: the cache is being counted for the first time
        int statusSeq = 0;
        std::map<std::string, int> discFiles;  // each disc store's files (its tag), -1 still reading
    };
    const Page& page() const { return page_; }
    // a row's key ("export", "import", "clearGame") pressed (what the row's act does)
    void press(const std::string& key);
    // the desktop's load of saves went in: the files as they were written (the game options box over a running
    // game ends it, as the page's does, and writes them again after it, gamebox.h)
    // play: the zip's play record of the game (savezip.h GamePlay); with no onReplaced (the launcher) it goes into the
    // settings at once, over a running game after it (gamebox.h playAfter)
    // states: the zip's state slots of the game (has false: a zip of before, the slots stay), the same way
    std::function<void(const std::vector<savezip::File>&, const savezip::GamePlay& play, const savezip::GameStates& states)> onReplaced;
    // the desktop: the save folder this works on, desktopSaveDir by default (a running game's own, --save too)
    void setSaveDir(const std::string& dir) { saveDir_ = dir; }
    const std::string& saveDir() const { return saveDir_; }
    // the desktop: a picked file's bytes go here when set (the drop's own pane asks, gamepicker.cpp,
    // gamebox.h), the row's second press flow then not used
    std::function<void(const std::string& buf)> onPicked;
    // the desktop: a zip picked for "load save", as the open dialog's answer (the checks give it without a dialog)
    void openPicked(const std::string& path);

private:
    std::string valueOf(const std::string& key, const std::string& normal) const;
    bool armed(const std::string& key) const;
    const Game& game_;
    Page page_;
    uint64_t now_ = 0;
    std::string armedKey_;
    uint64_t armedAt_ = 0;
    // the desktop's: the zip waiting for the save dialog's path, the dialogs up, the picked saves waiting for
    // the second press
    std::string packed_;
    std::shared_ptr<FileAsk> saveAsk_, openAsk_;
    std::vector<savezip::File> pending_;
    savezip::GamePlay pendingPlay_;
    savezip::GameStates pendingStates_;
    std::string saveDir_;
    void desktopTick();
    // the web: the page's lines (web/tilemenu.js state)
    void readPage();
    std::string working_;  // the row whose status was said while the page was busy
    int settingsSeq_ = 0;  // the page's writes of the settings as last read (the web)
    // the game's discs with saves of their own (discSaveTags), each a row of its own: its files
    std::vector<std::string> discTags_;
    std::map<std::string, int> discCount_;  // the desktop's count, at the menu's open
    void desktopReplace();
    void say(const std::string& key, const std::string& text) { status_[key] = {text, now_ + kStatusMs}; }
    std::map<std::string, std::pair<std::string, uint64_t>> status_;  // row -> text, until
};

}
