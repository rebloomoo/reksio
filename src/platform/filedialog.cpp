#include "platform/filedialog.h"

#include "platform/hostpath.h"
#include "platform/pointerback.h"

#include <SDL3/SDL.h>
#include <atomic>
#include <cstdlib>

namespace bloomoo::platform {

std::optional<std::string> FileAsk::take() {
    std::optional<std::string> r;
    {
        std::lock_guard<std::mutex> l(m_);
        if (!done_ || taken_) return std::nullopt;
        taken_ = true;
        r = path_;
    }
    dialogClosed();
    return r;
}

void FileAsk::answer(std::string path) {
    std::lock_guard<std::mutex> l(m_);
    if (done_) return;
    done_ = true;
    path_ = std::move(path);
}

static SDL_Window* dialogWindow = nullptr;
static std::function<std::string(bool, const std::string&)>& hook() {
    static std::function<std::string(bool, const std::string&)> h;
    return h;
}

void setDialogWindow(SDL_Window* w) {
    dialogWindow = w;
    setPointerWindow(w);
}

void setDialogPointerQuery(std::function<bool(float& x, float& y)> q) { setPointerQuery(std::move(q)); }

// the dialog had the pointer and the input: the window raised and its cursor and pointer as before it, one move at the
// pointer (pointerback.h)
void dialogClosed() { pointerBack({}); }
void setDialogHook(std::function<std::string(bool, const std::string&)> h) { hook() = std::move(h); }

[[maybe_unused]] static const SDL_DialogFileFilter kZip[] = {{"zip archive", "zip"}};
// a game's own disc image, or a zip of a game's folder (opened as an image, isofs.h)
// a tas movie (tas.h)
[[maybe_unused]] static const SDL_DialogFileFilter kTas[] = {{"tas movie", "tas"}};
[[maybe_unused]] static const SDL_DialogFileFilter kIso[] = {{"disc image", "iso;zip"}};

// sdl's answer: a list of paths, an empty one for a cancel, null for an error (a cancel too)
// the system's dialogs up now (shown, not answered yet)
static std::atomic<int> openDialogs{0};
bool dialogOpen() { return openDialogs.load() > 0; }

[[maybe_unused]] static void answered(void* user, const char* const* list, int) {
    openDialogs--;
    auto* ask = static_cast<std::shared_ptr<FileAsk>*>(user);
    (*ask)->answer(fromSdlPath(list ? list[0] : nullptr));
    delete ask;
}

static bool stubbed(bool save, const std::string& name, const std::shared_ptr<FileAsk>& ask) {
    if (hook()) {
        ask->answer(hook()(save, name));
        return true;
    }
    if (const char* e = std::getenv(save ? "BLOOMOO_DIALOG_SAVE" : name == "iso" ? "BLOOMOO_DIALOG_ISO" : name == "tas" ? "BLOOMOO_DIALOG_TAS" : "BLOOMOO_DIALOG_OPEN")) {
        ask->answer(std::string(e) == "-" ? "" : e);
        return true;
    }
    return false;
}

std::shared_ptr<FileAsk> askSaveZip(const std::string& defaultName) {
    auto ask = std::make_shared<FileAsk>();
    if (stubbed(true, defaultName, ask)) return ask;
#ifdef __EMSCRIPTEN__
    ask->answer("");
#else
    std::string at = defaultName;
    if (const char* d = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS)) at = std::string(d) + defaultName;
    openDialogs++;
    SDL_ShowSaveFileDialog(answered, new std::shared_ptr<FileAsk>(ask), dialogWindow, kZip, 1, at.c_str());
#endif
    return ask;
}

std::shared_ptr<FileAsk> askOpenZip() {
    auto ask = std::make_shared<FileAsk>();
    if (stubbed(false, "", ask)) return ask;
#ifdef __EMSCRIPTEN__
    ask->answer("");
#else
    const char* d = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS);
    openDialogs++;
    SDL_ShowOpenFileDialog(answered, new std::shared_ptr<FileAsk>(ask), dialogWindow, kZip, 1, d, false);
#endif
    return ask;
}

std::shared_ptr<FileAsk> askOpenIso() {
    auto ask = std::make_shared<FileAsk>();
    if (stubbed(false, "iso", ask)) return ask;
#ifdef __EMSCRIPTEN__
    ask->answer("");
#else
    const char* d = SDL_GetUserFolder(SDL_FOLDER_DOWNLOADS);
    openDialogs++;
    SDL_ShowOpenFileDialog(answered, new std::shared_ptr<FileAsk>(ask), dialogWindow, kIso, 1, d, false);
#endif
    return ask;
}

std::shared_ptr<FileAsk> askOpenTas(const std::string& dir) {
    auto ask = std::make_shared<FileAsk>();
#ifndef __EMSCRIPTEN__
    // kept: the dialog may read it after this returns. a folder ends in its separator: sdl's dialogs take a location
    // without one as a file's (macos: its folder opened, the last name in the name field), so the launcher's row
    // opened Application Support, not rebloomoo, and the game box's rebloomoo, not tas-<game>
    static std::string at;
    at = dir;
#ifdef _WIN32
    if (!at.empty() && at.back() != '\\' && at.back() != '/') at += '\\';
#else
    if (!at.empty() && at.back() != '/') at += '/';
#endif
    const char* d = at.empty() ? SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS) : at.c_str();
    std::fprintf(stderr, "file dialog: tas opens in %s\n", d ? d : "(the system's choice)");
#endif
    if (stubbed(false, "tas", ask)) return ask;
#ifdef __EMSCRIPTEN__
    (void)dir;
    ask->answer("");
#else
    openDialogs++;
    SDL_ShowOpenFileDialog(answered, new std::shared_ptr<FileAsk>(ask), dialogWindow, kTas, 1, d, false);
#endif
    return ask;
}

}
