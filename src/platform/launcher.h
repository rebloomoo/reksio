#pragma once
// what nemo.exe's WinMain (FUN_00407380) and window procedure (FUN_00406fa0) decide for the
// window, kept apart from the sdl loop so it can be tested
#include <string>
#include <vector>

namespace bloomoo::platform {

// CCommandLine6::findToken 0x100181c0: a token equal to "-name" or "/name", case sensitive
bool hasToken(const std::vector<std::string>& tokens, const std::string& name);

// CCommandLine6::parse 0x10018600 and the ctor defaults (0x100194c1), the parts the window uses
struct LaunchOptions {
    bool fullscreen = false;  // "-fullscreen", rewrite only (windowed is the default)
    bool window = false;   // "window" +0x13 isWindowMode: CreateSurface instead of SetDisplayMode
    // "pf" (isPageFlippingEnabled) in fullscreen: the CSurface gets a back buffer (riu 0x10096390, riwc 0x100dfe50)
    // and CWindow::Redraw flips and never clears the refresh regions (gfx::Canvas::flipChain)
    bool pageFlip = false;
    bool noFrame = false;  // "noframe" +0x3c: WS_POPUP instead of WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX
    int w = 800, h = 600;  // +0x8 / +0xc getResolution
    // "-delay n" +0x38: toNumber(getNextToken("delay")) (parse N 0x10018ad2); with "window" and
    // n > 0 the exe makes the second window CreateSurface gives a CSecondaryDisplay
    int delay = 0;
};
LaunchOptions launchOptions(const std::vector<std::string>& tokens);

// Bloomoo.ini [MAIN] TITLE, "AidemMedia" when empty (0x407d0b): the window name in
// CreateWindowExA (FUN_00408270) and the message box caption
std::string windowTitle();

// the class has CS_DBLCLKS (style 0xb, 0x408308): windows turns the second press of a pair
// into WM_LBUTTONDBLCLK and the next one starts a new pair. sdl counts the presses of a run
// in `clicks`, so the even ones are the double clicks. only the left button: 0x206
// (WM_RBUTTONDBLCLK) and 0x209 go to DefWindowProc
bool isLButtonDblClk(int button, int clicks);

// the message loop 0x408192: `if (!window[0xc4]) Sleep(100)` after every dispatched message
constexpr int kInactiveSleepMs = 100;
// the desktop loop's sleep after a frame: 8 ms with the game options box up (the game held behind it, the box at
// the screen's pace, never the background's 100 ms on top), BLOOMOO_FRAMEMS's frame of the checks, else the 100 ms
// behind another window (inactive: not headless and not the active app)
constexpr int loopSleepMs(bool boxUp, int frameMs, bool inactive) {
    return (boxUp ? 8 : 0) + (frameMs > 0 ? frameMs : !boxUp && inactive ? kInactiveSleepMs : 0);
}
// the game's sound while it is not the active window (WM_ACTIVATEAPP off): the original's secondary buffers have no
// DSBCAPS_GLOBALFOCUS, so directsound silences them (Mixer::setMuted). strict mode keeps that; enhanced mode
// keeps the sound of a game that goes on in the background (background pause off), quiet when the game
// stops there (background pause on) or a box holds it (the game options box, the page's save box)
constexpr bool quietUnfocused(bool strict, bool pauseUnfocused, bool boxHolds) { return strict || pauseUnfocused || boxHolds; }
// game time between two passes of a shown game (the original runs them as fast as it can;
// 4 ms keeps an animation's frames within 2 ms of it on average)
constexpr int kPassMs = 4;

}
