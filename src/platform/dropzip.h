#pragma once
// a zip dropped on the window: in the launcher and over a running game, on the desktop and on the
// page (web/disc.js hands the launcher's to the engine; over a game the page's save box has its own, web/saves.js
// dropped). what it is goes by its content alone, never by its name:
//   a game's saves zip   its mark (.bloomoo-game) and a save folder's files (savezip.h isGameZip); an old rikn
//                        zip of before the mark by rikn's own files (savezip.h isOldRiknZip): "RiKN saves"
//   all data             its manifest (savezip.h readData)
//   a save state         state.json + state.bin (engine/state/container.h)
//   an old image state   state.json + memory.bin: refused in the state's own words
//   a game's data        none of the marks above, and a game's files (isGameData): the custom disc's way in the
//                        launcher (its pane, the engine picked), refused over a running game
//   anything else        "not a bloomoo save or state zip"
// nothing happens before a confirmation in the pane of the place (the launcher's Modal, the game box over a game):
// it says what the zip is, of which game and release, when it was saved and what it replaces, with "load" and
// "cancel". what cannot load here (another game, another release, an older build) shows the same refusal the
// save box's load does, and no "load"
#include "platform/gamepicker.h"
#include "platform/savezip.h"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace bloomoo::platform::dropzip {

enum class Kind { NotOurs, GameSaves, AllData, State, OldImage, GameData };

struct Found {
    Kind kind = Kind::NotOurs;
    std::string game;                  // a game's saves and a state: its game
    std::vector<savezip::File> files;  // a game's saves
    savezip::GamePlay play;            // and its play record (has false for none)
    savezip::GameStates states;        // and its state slots (has false: a zip of before)
    bool oldRikn = false;              // an old rikn zip with no mark
    savezip::Data data;                // all data (a game's zip read as all data is GameSaves)
    std::string zip;                   // a state: the whole file
    // a state's state.json
    std::string scene, release;
    int64_t savedAt = 0;
    std::string why;  // NotOurs, OldImage, or a zip of ours that does not read (its own words)
};

// whether these bytes are a zip at all (its local header or an empty zip's end record at the start): a dropped file
// that is not goes the way it went before (a disc image)
bool looksLikeZip(const std::string& head);
// known: the games of this build
Found classify(const std::string& buf, const std::vector<std::string>& known);
// a game's data by its files' names alone (a zip's, savezip.h's marks first: a saves zip, a state, all data are
// never one): a game's dane/application.def, an engine dll (bloomoodll.dll, piklib*.dll, dpiklib.dll) or an ann file
// (discid.h's signals). web/disc.js isGameData the same
bool isGameData(const std::vector<std::string>& names);
// a dropped file that is a zip of a game's data, its central directory read in place (no size limit, nothing
// unpacked); false for anything else, which goes the way it went before
bool isGameDataFile(const std::string& path);

// where it was dropped
struct Where {
    bool inGame = false;
    std::string game;     // the running game's key (inGame)
    std::string release;  // the running game's release (engine/state runRelease), "packed" in the launcher
    std::vector<std::string> built;  // the games this build runs
    // how the zip came (a button's picked file shows the drop's own pane): a drop; a game's "load
    // save" (its menu, the game box: that game's saves only, a game's part of all data, as savezip readGame takes);
    // "load all data" (all data or a game's zip, as savezip readData takes)
    enum Mode { Drop, GameLoad, DataLoad } mode = Drop;
    std::string forGame;  // GameLoad: the game whose saves the button loads
};

enum class Act { None, LoadState, StartState, ReplaceGame, LoadAll, OpenDisc };

struct Ask {
    Act act = Act::None;  // None: a refusal or a note, only a close
    std::string game;     // ReplaceGame, LoadState, StartState: that game
    std::string title;    // the pane's title
    // what the zip is, a line each: label and value
    std::vector<std::pair<std::string, std::string>> lines;
    std::string yes;  // the button that does it ("load", "import"); "" for none
    std::string note; // a refusal or a note, "" when it can load
};
Ask decide(const Found& f, const Where& w);
// what a button's picked file is for its decision: a game's "load save" of all data is that game's part of it, a
// game's saves zip with its slots (savezip readGame); anything else as it is
Found forButton(Found f, const Where& w);

// the pane after a replace: titled kReplacedTitle, its one row what went in ("loaded 4 files, 3
// states"; no states said for a zip with none), no close row (the x, enter, escape or a click close it), closed by
// itself after kReplacedMs
extern const char* const kReplacedTitle;
constexpr uint64_t kReplacedMs = 2500;
std::vector<ModalRow> replacedRows(std::function<std::string()> text);
// "loaded 4 files" or "loaded 4 files, 3 states" (states < 0: none in the zip)
// a data zip's games in the launcher's order (risp, riu, ric, riwc, rikn, rikwa), unknown keys last by name
int gameRank(const std::string& key);
std::vector<std::string> inGameOrder(const std::map<std::string, std::vector<savezip::File>>& games);
std::string loadedText(size_t files, long states);
// a zip's saves and states as a pane's line says them: "4 saves, 3 states", "4 saves" (states < 0: none in the zip)
std::string countText(size_t saves, long states);

// the pane's rows: what the zip is (rows that only tell), the refusal in light red over as many rows as it takes,
// then the yes button (a.yes) and "cancel". yesRow: the yes button's row (-1 for none), the one hovered as it opens
std::vector<ModalRow> askRows(const Ask& a, std::function<void()> yes, std::function<void()> cancel, int* yesRow = nullptr);
// a refusal cut at the spaces into lines of at most width letters
std::vector<std::string> wrap(const std::string& text, size_t width);

// a state's date as the save box shows it (YYYY-MM-DD HH:MM, local), "" for none
std::string dateOf(int64_t savedAt);
// "packed game" or the disc's label (tilemenu.h discLabel) of a state's release, "any" for a state of before
std::string releaseText(const std::string& release);

}
