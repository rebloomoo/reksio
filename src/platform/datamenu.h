#pragma once
// the last two rows of the launcher's settings (the gear's pane, gamepicker.cpp): "save all data" packs every game's
// saves, the settings and the play records into one zip (savezip.h, the all data kind), "load all data" puts one
// back after a second press; a game's own saves zip loads there too, replacing that game's saves only
// (the second press's row says "replace <game>'s saves only"). no cache and no downloaded game data. on the web the
// page does the work
// (web/tilemenu.js Module.dataMenu: the hand over inside the press, a file picker), on the desktop sdl's dialogs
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

class DataMenu {
public:
    explicit DataMenu(std::vector<const Game*> games);
    ~DataMenu();
    // the settings went up (the web packs the zip now, so the press can hand it over) and down
    void opened();
    void closed();
    // once a frame while the settings are up
    void tick(uint64_t nowMs);
    // "saveAll", "loadAll"
    void press(const std::string& key);
    std::vector<ModalRow> rows();
    // the settings were replaced by a load: the window takes them (filter, scaling, colour)
    std::function<void()> onSettingsLoaded;
    // the desktop: a picked file's bytes go here when set (the drop's own pane asks, gamepicker.cpp),
    // the row's second press flow then not used
    std::function<void(const std::string& buf)> onPicked;
    bool loadPending() const { return pendingUp_; }
    // what "load all data" shows: "load", "press again to replace", or a game's own zip's onlyText
    std::string pendingText() const;
    // "replace <game>'s saves only": the confirmation of a game's own zip, here and in a dropped zip's pane
    static std::string onlyText(const std::string& game);

    // the work itself, for the checks too: every game's saves and the settings as the zip, made now
    std::string pack(std::time_t now) const;
    // what a load writes, after the checks of readData: the saves of each game and the settings; false with why
    // and the folders as they were
    bool apply(const savezip::Data& d, std::string& why);

private:
    std::string valueOf(const std::string& key, const std::string& normal) const;
    void say(const std::string& key, const std::string& text) { status_[key] = {text, now_ + 4000}; }
    void desktopTick();
    void settingsLoaded();
    std::vector<const Game*> games_;
    uint64_t now_ = 0;
    std::map<std::string, std::pair<std::string, uint64_t>> status_;
    bool pendingUp_ = false;
    // a game's own zip waiting (savezip::Data::only): its key, its saves alone replaced
    std::string pendingOnly_;
    // the desktop's
    std::string packed_;
    std::shared_ptr<FileAsk> saveAsk_, openAsk_;
    savezip::Data pending_;
    // the web's: the page's answers as last read
    int seq_ = 0, settingsSeq_ = 0;
};

}
