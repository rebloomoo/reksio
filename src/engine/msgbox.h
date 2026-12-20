#pragma once
// the dlls' MessageBoxA as the player sees it: a modal box over the game in the look of the
// launcher's panes (platform/msgbox.h), up until a click or a key closes it. the dll's call blocks in the box's own
// message loop until then, so the call here blocks too: the hook runs its own loop (pumps the window's events, draws
// the last picture with the box, presents) and returns only when the box is closed. the engine's pass that made the
// call is not finished in the meantime and no other pass starts (the app's loop waits on the call), as the dll's
// CWindow::domodal waits on MessageBoxA. the callers print their line to stderr as before; this adds the box.
// texts are the dll's bytes (cp1250, as the scripts' and the launcher font's), the caption "" for none.
// no hook (the checks, a headless run, the tests): MessageBoxA's answer at once, nothing drawn
#include <cstdint>
#include <functional>
#include <string>

namespace bloomoo::engine {

// MB_OK 0, MB_ICONHAND 0x10; IDOK 1, what an MB_OK box gives whichever way it closes
constexpr uint32_t kMbOk = 0, kMbIconHand = 0x10;
constexpr int kIdOk = 1;

using MsgBoxHook = std::function<int(const std::string& text, const std::string& caption, uint32_t type)>;
// the app's (app_main.cpp), set while a game window is up
MsgBoxHook& msgBoxHook();

// MessageBoxA(hwnd, text, caption, type): the hook's box, its answer; without one IDOK
int messageBoxA(const std::string& text, const std::string& caption, uint32_t type);

// CWindow::QuitOnError's box text for code 2000, the dll's cp1250 bytes (rea read-bytes, the same in each dll that
// has the box): "Wyst\xb9pi\xb3 b\xb3\xb9d krytyczny, plik: " (ric 0x1010fd88, riu 0x100f3c0c, risp 0x100a2a74) + the
// text + " nie zosta\xb3 odnaleziony." (ric 0x1010fd6c, riu 0x100f3bf0, risp 0x100a2a58). the stderr lines keep their
// utf-8 copy (window_ric.cpp, window_riu.cpp, window_risp.cpp)
std::string quitOnErrorBoxText(const std::string& text);

}
