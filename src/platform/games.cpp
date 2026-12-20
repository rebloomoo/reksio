#include "platform/games.h"

#include "platform/hostpath.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace bloomoo::platform {

const std::vector<Game>& allGames() {
    static const std::vector<Game> rows = {
#define BLOOMOO_GAME(id, title, shortTitle, data, folder, exe, websave, sounds, built) \
    {GameId::id, #id, title, shortTitle, data, folder, exe, websave, std::string_view(sounds) == "match", \
     std::string_view(sounds) == "exact", built != 0},
#include "games_table.inc"
#undef BLOOMOO_GAME
    };
    return rows;
}

std::vector<const Game*> builtGames() {
    std::vector<const Game*> out;
    for (auto& g : allGames())
        if (g.built) out.push_back(&g);
    return out;
}

const Game* findGame(std::string_view key) {
    std::string k(key);
    for (char& c : k) c = (char)std::tolower((unsigned char)c);
    for (auto& g : allGames())
        if (g.key == k) return &g;
    return nullptr;
}

static const Game* gCurrent = nullptr;

const Game& currentGame() {
    if (gCurrent) return *gCurrent;
    auto built = builtGames();
    return built.empty() ? allGames().front() : *built.front();
}

void setCurrentGame(const Game& g) { gCurrent = &g; }

std::string migrateSaveFolder(const std::string& oldDir, const std::string& newDir) {
    std::error_code ec;
    const fs::path from = hostFsPath(oldDir), into = hostFsPath(newDir);
    if (!fs::is_directory(from, ec) || oldDir == newDir) return "";
    auto slurp = [](const fs::path& p) {
        std::ifstream f(p, std::ios::binary);
        std::ostringstream ss;
        ss << f.rdbuf();
        return ss.str();
    };
    size_t copied = 0, kept = 0, failed = 0;
    for (auto it = fs::recursive_directory_iterator(from, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (!it->is_regular_file()) continue;
        fs::path rel = fs::relative(it->path(), from), to = into / rel;
        std::string data = slurp(it->path());
        std::error_code e;
        if (fs::exists(to, e)) {
            if (slurp(to) != data) kept++;
            continue;
        }
        fs::create_directories(to.parent_path(), e);
        {
            std::ofstream f(to, std::ios::binary);
            f << data;
        }
        if (slurp(to) == data) copied++;
        else failed++;
    }
    std::string line = "saves: " + oldDir + " -> " + newDir + ": " + std::to_string(copied) + " copied";
    if (kept || failed || ec) return line + ", " + std::to_string(kept) + " differ, " + std::to_string(failed) + " failed: the old folder stays";
    fs::remove_all(from, ec);
    return line + (ec ? ", the old folder could not be removed" : ", the old folder removed");
}

std::vector<const Game*> gamesInData(const std::string& root) {
    std::vector<const Game*> out;
    std::error_code ec;
    for (const Game* g : builtGames())
        if (fs::is_regular_file(hostFsPath(root) / g->dataDir / "index.txt", ec)) out.push_back(g);
    return out;
}

const Game* gameOfFolder(const std::string& folder) {
    std::error_code ec;
    // the exe's name in any case: a linux disk keeps the one the copy came with
    for (const Game* g : builtGames())
        if (std::string exe = nameNoCase(folder, g->exe); !exe.empty() && fs::is_regular_file(hostFsPath(folder) / exe, ec)) return g;
    return nullptr;
}

}
