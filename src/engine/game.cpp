#include "engine/game.h"

#include "platform/hostpath.h"
#include "platform/isofs.h"

#include <filesystem>
#include <strings.h>

namespace bloomoo::engine {

// build.sh --only leaves the other game's files out
// each row through a function: ric's is built at run time (ricRow), so a static of another file that asks game()
// while the statics are made gets it built, whatever the order
using RowOf = const GameProfile& (*)();
static const RowOf kGames[] = {
#ifdef BLOOMOO_HAS_rikn
    [] () -> const GameProfile& { return gameRikn; },
#endif
#ifdef BLOOMOO_HAS_rikwa
    [] () -> const GameProfile& { return gameRikwa; },
#endif
#ifdef BLOOMOO_HAS_riwc
    [] () -> const GameProfile& { return gameRiwc; },
#endif
#ifdef BLOOMOO_HAS_ric
    ricRow,
#endif
#ifdef BLOOMOO_HAS_riu
    riuRow,
#endif
#ifdef BLOOMOO_HAS_risp
    rispRow,
#endif
};

static const GameProfile* current = nullptr;

const GameProfile& game() {
    if (!current) current = &kGames[0]();
    return *current;
}

const GameProfile* swapGame(const GameProfile* g) {
    const GameProfile* was = &game();
    current = g;
    return was;
}

bool setGame(const std::string& key) {
    for (RowOf row : kGames)
        if (const GameProfile* g = &row(); strcasecmp(g->key, key.c_str()) == 0) {
            current = g;
            return true;
        }
    return false;
}

std::string gameOfData(const std::string& dataDir) {
    // the files' names in any case (platform/hostpath.h): a linux disk keeps the one the copy came with
    static const struct { const char* file; const char* game; } kMarks[] = {
        {"Rex5.exe", "rikwa"}, {"rex5.ini", "rikwa"}, {"Czarodzieje.exe", "ric"}, {"ReksioUfo.exe", "riu"}, {"ReksioPiraci.exe", "risp"},
    };
    for (auto& m : kMarks)
        if (!platform::nameNoCase(dataDir, m.file).empty()) return m.game;
    // a disc image of the game folder (platform/isofs.h): the same names at its top, any case
    std::error_code ec;
    if (std::filesystem::is_regular_file(platform::hostFsPath(dataDir), ec)) {
        std::string why;
        platform::iso::Image img;
        if (auto src = platform::iso::openFile(dataDir, why); src && img.open(std::move(src), why))
            for (auto& m : kMarks)
                if (img.find(m.file)) return m.game;
    }
    return "";
}

// CImage::Load(CXString, bool) 0x100c1bb0 (RiKN): CXString::endsWith(".IMG") 0x1000665e, a
// byte compare, so the case counts.
// built for every game, so a build of one game links it
bool imageNameIsImgRikn(const std::string& name) {
    return name.size() >= 4 && name.compare(name.size() - 4, 4, ".IMG") == 0;
}

// CLanguageOSVer() riwc 0x10037570 / ric 0x10031f80: the codes in this order, "0422" (rikn / rikwa 8) is not among
// them; getSubFolder riwc 0x100377f0 / ric 0x10032200, the jump table for the ids 1..7, anything else ""
const LanguageCode kLanguagesRiwcRic[] = {{"0405", 2}, {"0402", 3}, {"0418", 4}, {"0419", 5},
                                      {"040E", 6}, {"041B", 7}, {"0415", 1}};
const char* const kLanguageFoldersRiwcRic[] = {"", "POL", "CZE", "BUL", "ROM", "RUS", "HUN", "SLO"};

}
