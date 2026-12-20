#pragma once
// the games this engine runs (games.tsv at the top of the repository, one row each) and which one
// is running. per game code asks isGame(GameId::rikwa), or lives in foo_rikwa.cpp, which only a
// build that has that game compiles
#include <string>
#include <string_view>
#include <vector>

namespace bloomoo::platform {

enum class GameId {
#define BLOOMOO_GAME(id, title, shortTitle, data, folder, exe, websave, sounds, built) id,
#include "games_table.inc"
#undef BLOOMOO_GAME
};

struct Game {
    GameId id;
    std::string key;         // "rikn"
    std::string title;       // what the launcher shows
    std::string shortTitle;
    std::string dataDir;     // subfolder of the data folder, "" for the folder itself
    std::string folder;      // the original game's folder
    std::string exe;         // inside it: icon and cursors
    std::string webSaveDir;
    bool matchSounds;        // shares an earlier game's sound by what it sounds like (sounds "match")
    bool exactSounds;        // shares an earlier game's sound of the same format and samples (sounds "exact")
    bool built;              // part of this build
    // the decoded scripts' blob, rikn_cnv.bin
    std::string cnvPack() const { return key + "_cnv.bin"; }
};

// every row, in order. a later game may store a file as a copy of an earlier one's
const std::vector<Game>& allGames();
// the rows this build has
std::vector<const Game*> builtGames();
// by id, any case; null when there is no such row
const Game* findGame(std::string_view key);

// the game running: the first one built until the runner chose
const Game& currentGame();
void setCurrentGame(const Game& g);
inline bool isGame(GameId id) { return currentGame().id == id; }

// a game's saves moved from an old folder to the new one, once: every file of the old one is copied
// where the new one has none, read back, and only when all of them are there as they were does the
// old folder go. a file the new one already holds otherwise stays as it is there, and the old folder
// stays too (nothing lost). what happened, for the log: "" nothing to do, else a line
std::string migrateSaveFolder(const std::string& oldDir, const std::string& newDir);

// the games under a data folder, those that have their index there (native only)
std::vector<const Game*> gamesInData(const std::string& root);
// the game a raw folder holds, by its exe; null when there is none of them
const Game* gameOfFolder(const std::string& folder);

}
