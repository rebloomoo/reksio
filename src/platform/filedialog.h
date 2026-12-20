#pragma once
// the desktop's save and open dialogs for the save zips (sdl's, a .zip filter), asked from the launcher's panes.
// sdl may answer on another thread: the answer waits here until the pane's tick takes it. for the checks a hook
// (or BLOOMOO_DIALOG_SAVE / BLOOMOO_DIALOG_OPEN, a path, "-" for a cancel) answers at once with no dialog shown
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

struct SDL_Window;

namespace bloomoo::platform {

class FileAsk {
public:
    // the path picked, "" for a cancel; nothing while the dialog is still up. once
    std::optional<std::string> take();
    void answer(std::string path);

private:
    std::mutex m_;
    bool done_ = false, taken_ = false;
    std::string path_;
};

// the window the dialogs belong to (the launcher's, the game's: app_main.cpp sets it once its window is up), the one
// pointerback.h raises too. with one, macos shows the panel as a sheet of it (over a fullscreen game too, the game
// going on behind); with none, an app-modal panel that a fullscreen game hid: the game held, no cursor
// (in riu)
void setDialogWindow(SDL_Window* w);
// a system dialog is up (its answer not come yet): the game shows the system's pointer meanwhile
bool dialogOpen();
// save: a .zip named defaultName, in the user's documents folder; open: a .zip
std::shared_ptr<FileAsk> askSaveZip(const std::string& defaultName);
std::shared_ptr<FileAsk> askOpenZip();
// open: a disc image (.iso) of a game, for the launcher's "load custom iso" (discid.h); the hook gets name "iso",
// BLOOMOO_DIALOG_ISO answers it as BLOOMOO_DIALOG_OPEN does a zip
std::shared_ptr<FileAsk> askOpenIso();
// a tas movie to play (BLOOMOO_DIALOG_TAS stands for the dialog in the checks)
// opened in dir (a game's tas folder, stateslots::tasDir); empty: the documents folder
std::shared_ptr<FileAsk> askOpenTas(const std::string& dir = "");
// the checks: (save, default name) -> the path ("" a cancel); an empty function shows the real dialogs again
void setDialogHook(std::function<std::string(bool save, const std::string& name)> hook);
// a dialog's answer taken (FileAsk::take, accepted or cancelled): the system's dialog had the pointer and the window
// heard none of its moves (the hover and the cursor stayed where they were until the mouse moved) and
// the system may leave another window key (the os cursor over the game): pointerBack (pointerback.h), the window
// raised, its cursor applied again, one move at the pointer in sdl's queue for whatever has the input
void dialogClosed();
// the checks: where the pointer is in the window's coordinates (false: not known); empty: the system's (setPointerQuery)
void setDialogPointerQuery(std::function<bool(float& x, float& y)> q);

}
