#pragma once
// the save zips, the desktop's half of web/saves.js: the same plain zip (no zip64, no encryption, stored or
// deflated entries, the same headers byte for byte), the same checks on a zip being loaded, so a zip from either
// loads on the other. two kinds:
//  - a game's saves (the save box, a game's menu "download save"): its save folder's files at the top, and
//    .bloomoo-game holding the game's key. named <game>-save-YYYY-MM-DD_HH-MM-SS.zip
//  - all data (the settings' "save all data"), reksio-save-YYYY-MM-DD_HH-MM-SS.zip:
//      .bloomoo-game       "all" (an older page refuses it as a save of another game)
//      bloomoo-data.json   {"format":"bloomoo-data","version":1,"games":["rikn",...]}: every game of the build
//                          that made it, those with no saves too (a load clears theirs)
//      settings.ini        the launcher's settings, every key (settings.cpp), key=value lines
//      stats.ini           the play records, played.<game>= and lastPlayed.<game>=
//      saves/<game>/...    each game's save folder as its own zip has it
//    no cache, no downloaded game data
#include <cstdint>
#include <ctime>
#include <map>
#include <string>
#include <vector>

namespace bloomoo::platform::savezip {

struct Entry {
    std::string name;
    std::string data;
    std::time_t date = 0;  // the file's time (local, as dos keeps it); 0: 1980-01-01
    bool dir = false;
};
struct File {
    std::string path;
    std::string data;
    std::time_t date = 0;
};

extern const char* const kMark;      // ".bloomoo-game"
// a game's zip's play record: ".bloomoo-play", key=value lines "played=<seconds>" and
// "lastPlayed=<unix seconds>" (settings.h Settings::Play). beside the mark, not in it: an older reader compares the
// whole mark with the game's key. an older build loads such a zip as before, the file then lies unused in the save
// folder (packGame leaves it out again)
extern const char* const kPlay;
// a game's state slots in its zip and in all data: ".bloomoo-states/<name>.zip" beside the saves
// (all data: saves/<game>/.bloomoo-states/..., a disc's under its folder), each slot's zip as it is (opaque), named
// by its game and saved time, <game>-state-<stamp>.zip (stateslots.h freeName). the folder's own entry is always there, so a game with no slots has its slots
// emptied by a load and a zip of before (no such entry) leaves them. inside the game's folder, not beside it: an older
// reader of all data refuses anything outside saves/<game>/; it loads such a zip as before, the states then lie
// unused in the save folder (the packers leave them out again)
extern const char* const kStates;
extern const char* const kManifest;  // "bloomoo-data.json"
constexpr int kDataVersion = 1;
constexpr size_t kMaxEntries = 4096;
constexpr size_t kMaxFile = 32u << 20;
constexpr size_t kMaxTotal = 128u << 20;
// a game's own "load save" (its menu, the save box) takes that game's part of an all data zip too;
// false: it refuses one, as "load all data" refuses a game's zip. web/saves.js GAME_LOAD_TAKES_ALL_DATA the same
constexpr bool kGameLoadTakesAllData = true;

uint32_t crc32(const std::string& b);
// deflated where that is smaller, stored otherwise (and for an empty file); deflate=false: all stored
std::string writeZip(const std::vector<Entry>& entries, bool deflate = true);
// every entry checked against its crc; false with why (the web's words: "not a usable zip file (...)")
bool readZip(const std::string& buf, std::vector<Entry>& out, std::string& why);

// a path inside a save folder, "" for one that would leave it
std::string safePath(const std::string& name);
// what macos and windows add when they zip a folder
bool junk(const std::string& path);
// the game a zip's own name says ("rikwa-save-..." -> "rikwa"), "" for none
std::string zipGame(const std::string& fileName);
// "<game>-save-YYYY-MM-DD_HH-MM-SS.zip", local time
std::string zipName(std::time_t t, const std::string& game);
// "reksio-save-YYYY-MM-DD_HH-MM-SS.zip"
std::string dataName(std::time_t t);
// a state of the save box (state.json + memory.bin, the image of one page) or a save state (state.json + state.bin,
// engine/state), never a save
bool isStateZip(const std::vector<Entry>& e);
// a zip of all data: its manifest is there
bool isDataZip(const std::vector<Entry>& e);
// a game's own saves zip known by its content alone: its mark (.bloomoo-game), or an old rikn zip of before the
// mark (isOldRiknZip); no state, no all data, its files a save folder's (saveFiles takes them)
bool isGameZip(const std::vector<Entry>& e);
// a zip of rikn's save folder from before the mark (the web's first save box), known by rikn's own files
bool isOldRiknZip(const std::vector<Entry>& e);
// the game its mark says, "rikn" for an old rikn zip, "" for none
std::string markedGame(const std::vector<Entry>& e);
// whether a game's zip is for this game: its mark, else its name, else rikn (older zips, all rikn's, have none)
bool zipIsFor(const std::vector<Entry>& e, const std::string& fileName, const std::string& game);
// zip entries -> the files of a save folder (a zip of the unpacked download, one <game>-save-... folder around
// it, too); false with why
bool saveFiles(const std::vector<Entry>& e, std::vector<File>& out, std::string& why);

// a game's play record in its zip
struct GamePlay {
    bool has = false;  // the zip has one (an older zip none: the play time stays as it is)
    int64_t seconds = 0, last = 0;
};
// its file's text, and back (has false for none or one that does not read)
std::string playText(const GamePlay& p);
GamePlay playOf(const std::vector<Entry>& e);
// a game's state slots in a zip: has, the zip has its folder entry (the slots replaced on a load, by none too)
struct GameStates {
    bool has = false;
    std::vector<File> files;  // "<name>.zip" each, the slot's bytes
};
// the slots under prefix ("" a game's zip, "saves/<game>/" all data)
GameStates statesOf(const std::vector<Entry>& e, const std::string& prefix);
// a folder's file that is no save: the play record, the states (an older build's load put them there)
bool notASave(const std::string& path);
// a game's saves as its zip, with its play record when play.has and its slots when states
std::string packGame(const std::vector<File>& files, const std::string& game, std::time_t now, const GamePlay& play = {},
                     const GameStates* states = nullptr);
// a picked file as this game's saves: a game's zip of this game, or this game's part of an all data zip; false
// with why ("that is a save of another game.", ...) and nothing in out
// play: the zip's play record of the game (a game's own zip only; has false otherwise)
bool readGame(const std::string& buf, const std::string& fileName, const std::string& game, std::vector<File>& out, std::string& why,
              GamePlay* play = nullptr, GameStates* states = nullptr);

struct Data {
    // the games the zip replaces, each with its files (empty: its saves go)
    std::map<std::string, std::vector<File>> games;
    // a disc's own save folders (tilemenu.h discSaveTags): "<game>-disc-<tag>" -> its files, of the known games only
    std::map<std::string, std::vector<File>> discs;
    // the settings and play records, only from an all data zip (a game's zip leaves them)
    bool hasSettings = false;
    // a game's own zip read as all data: its key, and only that game's saves are replaced; "" for
    // an all data zip
    std::string only;
    // that zip is an old rikn one with no mark: shown as "RiKN saves"
    bool oldRikn = false;
    // a game's own zip's play record (only's), the play time of that game replaced when it has one
    GamePlay play;
    // the state slots the zip carries: a game's key or a disc's folder ("<game>-disc-<tag>") -> its slots. a key
    // there: its slots replaced (by none too); one not there: left as they are (a zip of before)
    std::map<std::string, std::vector<File>> states;
    std::string settings, stats;
};
// every game's saves and the settings as the all data zip; games: key -> its files, in build order. discs: each disc's
// own save folder, "<game>-disc-<tag>" -> its files, listed in the manifest's "discs" and kept under
// saves/<that>/ beside the games'; a zip with none is as before
std::string packData(const std::vector<std::pair<std::string, std::vector<File>>>& games, const std::string& settings,
                     const std::string& stats, std::time_t now,
                     const std::vector<std::pair<std::string, std::vector<File>>>& discs = {},
                     const std::map<std::string, std::vector<File>>& states = {});
// "<game>-disc-<tag>": the game's key and the tag; false for any other name
bool discFolder(const std::string& name, std::string& game, std::string& tag);
// a picked file as all data, checked whole first: layout, manifest, every entry; false with why and nothing in
// out. an all data zip, known by its manifest (an older bloomoo-data- one too), or a game's own zip:
// then out.only is its game and out.games has that game alone, no settings, no discs. a state or
// anything else is refused ("not an all-data save"). known: the games of this build (a game it does not have is
// passed over in an all data zip, refused as a game's own zip)
bool readData(const std::string& buf, const std::string& fileName, const std::vector<std::string>& known, Data& out, std::string& why);
// a row's short text for a why
std::string shortWhy(const std::string& why);

// the manifest's small json: an object of strings, numbers, true, false, null and arrays of them
struct Json {
    enum Kind { Null, Bool, Num, Str, Arr, Obj } kind = Null;
    double num = 0;
    std::string str;
    std::vector<Json> arr;
    std::map<std::string, Json> obj;
};
// the whole text as one value; false for anything else
bool parseJson(const std::string& text, Json& out);

// a settings text cut in two: the settings and the play records
void splitSettings(const std::string& text, std::string& settings, std::string& stats);

// the files of a folder (desktop), sorted by path; none when it is not there
std::vector<File> folderFiles(const std::string& dir);
// a folder's files replaced by these; the old ones come back when the new ones cannot be written. false with why
bool replaceFolder(const std::string& dir, const std::vector<File>& files, std::string& why);
// a whole file written (a .tmp beside it, then renamed)
bool writeFile(const std::string& path, const std::string& data);
bool readFile(const std::string& path, std::string& data, size_t max);

}
