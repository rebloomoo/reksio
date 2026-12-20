#pragma once
#include "formats/font.h"
// what the window shows first when a build holds several games: the box arts of the series on a
// picture, three by two, the games this build has can be picked. it draws in the window and with
// the mixer the game then goes on with, on the desktop and on the page alike
#include "platform/games.h"
#include "platform/navgrid.h"

#include <SDL3/SDL_events.h>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace bloomoo::audio {
class Mixer;
}
namespace bloomoo::gfx {
struct Surface;
}

namespace bloomoo::platform {

class DebugOverlay;
class Pointers;
class Video;

// the series in its order; game: the row of games.tsv, "" while it is not ported
struct LauncherEntry {
    const char* art;    // launcher/<art>.webp
    const char* title;  // cp1250, as the font has its letters
    const char* game;
};
const std::vector<LauncherEntry>& launcherEntries();
extern const char* const kLauncherCopyright;
// "v" and the version the builds show (cmake's BLOOMOO_VERSION), on the launcher's copyright line before it
extern const char* const kLauncherVersion;
// the middle dot between them, the launcher font's own (cp1250 0xb7)
extern const char kLauncherDot;
// the launcher's bottom line as a whole, what drawLauncherCorners draws: the title, " \xb7 ", the copyright
std::string launcherLine();
// the desktop launcher's window title: "rebloomoo " and that (a game's window has its Bloomoo.ini TITLE)
std::string launcherTitle();

struct PickerRect {
    int x = 0, y = 0, w = 0, h = 0;
    bool has(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
};

// in picture coordinates: the arts, all of one size, the grid in the middle of the picture
struct PickerLayout {
    std::vector<PickerRect> arts;
    int labelGap = 0;  // from an art's bottom to the top of its label
};
PickerLayout pickerLayout(size_t count, int pictureW, int pictureH);
// an art drawn hovered: 10% bigger, around the same middle
PickerRect pickerHovered(const PickerRect& art);
// a webp's picture in 565, empty for bytes that are none
formats::Bitmap webpPicture(const std::string& d);
// a picture at another size, each pixel between its four nearest (bilinear)
formats::Bitmap scaledPicture(const formats::Bitmap& s, int w, int h);
// "rebloomoo v1.0.0 \xb7 \xa9 2002 - ..." on one line at the bottom left: where the title (launcherTitle, from
// versionX), the middle dot and the copyright are drawn (the letters' box), a space on each side of the dot
struct LauncherCorners {
    int copyrightX = 0, copyrightY = 0, versionX = 0, versionY = 0, dotX = 0;
};
LauncherCorners launcherCorners(const formats::FntFile& f, int pictureW, int pictureH);
// the box of a text's ink as drawn at 0, 0 (gamepicker.cpp textInk)
PickerRect launcherTextInk(const formats::FntFile& f, const std::string& t);
// both drawn, shadowed, white
void drawLauncherCorners(gfx::Surface& s, const formats::FntFile& f);
// where a label starts so that its ink is centred under an art
int pickerLabelX(const formats::FntFile& f, const std::string& t, const PickerRect& art);

// the settings over the arts: a pane in the middle with "settings" at its top left (drawn from titleX,
// titleY) and the close button, an x of two 2 px lines kCloseInk long, kCloseIn in from its 18 x 18 rect;
// a row kSettingsRowH apart from the next
constexpr int kSettingsRowH = 30, kCloseInk = 11, kCloseIn = 3;
struct SettingsLayout {
    PickerRect pane, close;
    int titleX = 0, titleY = 0;
};
SettingsLayout settingsLayout(const formats::FntFile& f, size_t rows, int pictureW, int pictureH);
// the same for a pane of another title: the close button as far down as that title's letters
SettingsLayout modalLayout(const formats::FntFile& f, const std::string& title, size_t rows, int pictureW, int pictureH);
// the same with the rows' height in pixels (a pane with a scrolled list, Modal::setList)
SettingsLayout modalLayoutPx(const formats::FntFile& f, const std::string& title, int rowsH, int pictureW, int pictureH);

// the launcher's yellow (255, 208, 96): a button's value, the best port of a disc, the desktop's "exit game" label
constexpr uint16_t kLauncherYellow = (0xff >> 3) << 11 | (0xd0 >> 2) << 5 | (0x60 >> 3);
// a pane over the launcher, the settings' look and ways: the settings and a game's own menu (a long press or a
// right click on its art) are each one. a row is a label on the left and its value on the right; a row with
// an act is a button (hovered, pressed, the keys reach it), one without only tells something
struct ModalRow {
    std::string label;
    std::function<std::string()> value;
    std::function<void()> act;
    uint16_t color = 0;  // the value's colour (565); 0: a button's yellow, a row that only tells something grey
    uint16_t labelColor = 0;  // the label's (565); 0: white
    // where it sits: on its own line after the row before it by default. a row of beside true shares the line of
    // the row before it; the rows of one line split what is left of it right of indent (px) in equal parts
    bool beside = false;
    int indent = 0;
    // the value in the middle of the row, not on its right (the buttons of a line of several)
    bool centered = false;
    // a 1 px square frame around the row, white at half (a save state's buttons)
    bool framed = false;
    // a picture at the row's left, in the indent (a save state's, gamebox.h): in the middle of what shows of the row
    // and the line under it, from its label's ink top to the bottom of the next line's rows (their frame), Modal::picAt
    std::shared_ptr<const formats::Bitmap> pic = nullptr;
    // what the row does, all lowercase: a small box under the row once the pointer (or the keys'
    // hover) has rested on it kTipMs, or at once when a press is held on it kTipMs (touch has no hover: the long
    // press shows it, and its lift then presses nothing). empty: none
    std::string tip;
    // px the row sits lower than its line, the pane as high as without it (the box's "exit to launcher": 5 px more
    // above it, 5 less under it)
    int nudge = 0;
};
// the rest before a row's tip shows, and the hold that shows it on a press (as the arts' long press, kLongPressMs)
constexpr uint64_t kTipMs = 500;
// the settings' enhanced mode row's tip (lines split at \n, MsgBoxPane::lines)
inline constexpr const char* kEnhancedTip =
    "fixes bugs of the original engine\noff: 1:1 with the original game, unwanted bugs included";
// a message pane's rows (the tas boxes): its text in white lines wrapped to the pane, then one
// "close" in the launcher's yellow as "exit game" looks, no value. with the pane's noX it is the only way out but escape
std::vector<ModalRow> messageRows(const formats::FntFile& font, const std::string& text, std::function<void()> close,
                                  const std::string& closeLabel = "close");
class Modal {
public:
    enum Outcome { None, Took, Closed, Acted };
    Modal(const formats::FntFile& font, std::string title, std::vector<ModalRow> rows, int pictureW, int pictureH);
    bool isOpen() const { return open_; }
    void open();
    void close();
    // the pointer in picture pixels: kind 0 a move, 1 a press, 2 a lift. None: the pane is not up (or never
    // saw the press); Closed by the x or a lift outside the pane
    Outcome pointer(int kind, int x, int y);
    // keys while it is up: up and down go a line of buttons at a time (round at the ends), on the button of the
    // column the keys last chose (a save state's load, download, delete); left and right go over the buttons of the
    // line. with nothing lit an arrow lights the first button. enter or space presses the one hovered, escape closes
    // (a gamepad's come here as these keys). Took for any other key: nothing behind the pane gets them
    Outcome key(SDL_Keycode k);
    // checks: the row of that label hovered and pressed as enter presses it (BLOOMOO_LAUNCHER_ROW); false: none such
    bool pressRow(const std::string& label);
    // the hover is the keys' since the last arrow (the highlight rule, navgrid.h): a mouse move that does not move the
    // pointer leaves it, a real one takes it over
    bool keyDriven() const { return owner_.keys(); }
    // the keys' state of another pane of the same rows (a rebuilt one, gamebox.cpp rebuild)
    void keepKeysOf(const Modal& o) {
        owner_ = o.owner_, keyCol_ = o.keyCol_;
        mx_ = o.mx_, my_ = o.my_;
    }
    // the picture under it darkened, the pane over it
    void draw(gfx::Surface& s) const;
    // the pointer went onto the x or a button (the launcher's hover sound)
    std::function<void()> onHover;
    // a button or the x pressed, by a lift on it or by enter or space, before its act (the launcher's click sound).
    // a lift on one not hovered yet (a tap) has its onHover first, as rikn's buttons play SFXMENUON on ONFOCUSON and
    // SFXMENUCLICK on ONCLICKED; escape and a lift outside the pane close it with none
    std::function<void()> onClick;
    // the pane went down, by any way
    std::function<void()> onClose;
    // no x at the top right: the pane's own rows close it (the tas boxes' one "close", messageRows)
    bool noX = false;
    // once a frame while it is up: the tips' clock (a pane never ticked shows none)
    void tick(uint64_t nowMs);
    // the row whose tip shows now, -1 none
    int tipRow() const;
    // the press held now has shown its row's tip: its lift presses nothing
    bool longPressed() const { return longPressed_; }
    // where the tip of row i goes and its lines (empty without one)
    PickerRect tipAt(size_t i) const;
    std::vector<std::string> tipLines(size_t i) const;
    const SettingsLayout& layout() const { return lay_; }
    PickerRect rowAt(size_t i) const;
    // the line a row sits on (the pane is as high as its lines)
    int lineOf(size_t i) const { return line_[i]; }
    const std::vector<ModalRow>& rows() const { return rows_; }
    const std::string& title() const { return title_; }
    int hover() const { return hover_; }
    bool closeHover() const { return closeHover_; }
    // a lifted finger is over nothing (a tip its long press showed stays up until the next press)
    void unhover() {
        hover_ = -1, closeHover_ = false;
        noteHover();
    }
    // the row a pane opens on (the disc pane's nearest port)
    void setHover(int i) {
        hover_ = i, closeHover_ = false;
        noteHover();
    }

    // a list that scrolls (the save box's state slots, gamebox.h): the rows from first up to end (the last row by
    // default) lie in a region viewH px high under the rows before them, moved up by the scroll; the rows from end on
    // lie under the region (the box's "exit to launcher"). what lies outside the region is not drawn and not hit.
    // the wheel, a drag (a press moved more than kDragPx: no button pressed by its lift) and the keys (the hovered
    // button scrolled into view) scroll it; a scroll plays no hover sound
    static constexpr int kDragPx = 6, kWheelPx = 30;
    void setList(size_t first, int viewH, size_t end = SIZE_MAX);
    bool hasList() const { return listFirst_ < rows_.size(); }
    // the region in picture pixels (empty without a list)
    PickerRect listRect() const;
    int scroll() const { return scroll_; }
    int maxScroll() const;
    void setScroll(int px);
    // the wheel's turn (sdl's y: up is positive, the list goes back up), the pointer at x, y
    void wheel(float dy, int x, int y);
    // whether a row is in the list, and what of it is in view
    bool inList(size_t i) const { return i >= listFirst_ && i < listEnd_; }
    bool visible(size_t i) const;
    // where a row's picture goes (empty without one): its height centred on the label's ink top to the bottom edge
    // of the next line's rows, what the eye sees of a slot; the half pixel left over goes under it
    PickerRect picAt(size_t i) const;
    bool dragging() const { return dragging_ || barDrag_; }
    // the press under way forgotten: its lift, if one comes, presses nothing
    void cancelPress() { pressed_ = listPress_ = dragging_ = barDrag_ = false; }
    // the bar drawn at the list's right (3 px of kBarHitW) and its thumb, empty when nothing scrolls. a press in the
    // strip of kBarHitW right of the rows grabs the thumb (one on the track first moves it there, its middle under
    // the pointer) and the list follows it; its lift presses nothing
    static constexpr int kBarHitW = 11;
    PickerRect barStrip() const;
    PickerRect barThumb() const;

private:
    const formats::FntFile& font_;
    std::string title_;
    std::vector<ModalRow> rows_;
    std::vector<int> line_;
    SettingsLayout lay_;
    bool open_ = false, pressed_ = false, closeHover_ = false;
    int hover_ = -1;
    size_t listFirst_ = SIZE_MAX, listEnd_ = SIZE_MAX;
    // whose the hover is (keyDriven) and the column up and down keep (-1: the hovered button's)
    HoverOwner owner_;
    int keyCol_ = -1;
    int listViewH_ = 0, scroll_ = 0;
    float wheelRest_ = 0;
    // a press in the list: where, and the scroll then; past kDragPx it drags
    bool listPress_ = false, dragging_ = false, barDrag_ = false;
    int pressY_ = 0, pressScroll_ = 0;
    // the hover the pointer at x, y has, no sound (after a scroll)
    void rehover(int x, int y);
    void drawRow(gfx::Surface& screen, size_t i) const;
    void drawTip(gfx::Surface& screen) const;
    void showHover();
    int mx_ = -1000, my_ = -1000;
    int pictureW_ = 800, pictureH_ = 600;
    // the tips: the clock (tick), since when hover_ is what it is, the press's start and whether that row's tip
    // was up then, and the tip a long press left up
    uint64_t now_ = 0, hoverSince_ = 0, pressAt_ = 0;
    int hoverFor_ = -1, pressRow_ = -1, tipHeld_ = -1;
    bool tipAtPress_ = false, longPressed_ = false;
    void noteHover() {
        if (hover_ == hoverFor_) return;
        hoverFor_ = hover_, hoverSince_ = now_;
        // the pointer went onto another row: a held tip goes
        if (hover_ >= 0 && hover_ != tipHeld_) tipHeld_ = -1;
    }
};

// a press held this long on an art opens that game's menu instead of starting it (a finger's press comes
// GestureClassifier::holdMs after it landed)
constexpr uint32_t kLongPressMs = 500;

// the mouse (a pen is one, fingers come as one through the gesture code, see Pointers) and keys,
// only on what can be picked. the arrows move the hover from art to art as the grid lies (navgrid.h navSpatial: the
// first that can be picked when none is lit), drawn as the mouse's; enter or space picks the one lit. the hover keeps
// the one rule of navgrid.h: a real move of the mouse takes it back. a pick is a press and a lift on the same art. a right click on an art, or a
// press held kLongPressMs on it, asks for its menu (Menu, menu()); the lift of that press picks nothing
class Picker {
public:
    enum Outcome { None, Chosen, Closed, Menu };
    Picker(std::vector<bool> enabled, int pictureW, int pictureH);
    // mouse coordinates in picture pixels; the time from the event's timestamp
    Outcome handle(const SDL_Event& ev);
    void pointerMove(float x, float y);
    void pointerDown(float x, float y, uint64_t nowMs = 0) {
        owner_.mouseButton((int)x, (int)y);
        pressed_ = hit(x, y);
        pressedAt_ = nowMs;
    }
    Outcome pointerUp(float x, float y) {
        owner_.mouseButton((int)x, (int)y);
        Outcome o = lift(hit(x, y));
        if (o == Chosen) pickX_ = (int)x, pickY_ = (int)y;
        return o;
    }
    // once a frame: Menu when the press has been held long enough on its art
    Outcome tick(uint64_t nowMs);
    // a press now held is not for the arts any more (a menu opened over them)
    void forgetPress() { pressed_ = -1; }
    // another contact landed while the press is held (a finger beside a pen, a palm): no long press of it, its
    // lift still picks
    void noLongPress() { pressedAt_ = UINT64_MAX; }
    int menu() const { return menu_; }
    int chosen() const { return chosen_; }
    int hover() const { return hover_; }
    // the hover is the arrows' (navgrid.h)
    bool keyDriven() const { return owner_.keys(); }
    // an arrow's move (the keys' and a gamepad's d-pad): Took when it was one
    bool arrow(SDL_Keycode k);
    // where the pointer lifted on the art picked; x < 0 when a key picked it
    int pickX() const { return pickX_; }
    int pickY() const { return pickY_; }
    // the mouse went onto an art since the last call
    bool takeHoverEntered();
    const PickerLayout& layout() const { return layout_; }

private:
    int hit(float x, float y) const;
    Outcome lift(int at);
    std::vector<bool> enabled_;
    PickerLayout layout_;
    int w_, h_;
    int pressed_ = -1, hover_ = -1, chosen_ = -1, pickX_ = -1, pickY_ = -1, menu_ = -1;
    uint64_t pressedAt_ = 0;
    bool entered_ = false;
    HoverOwner owner_;
};

// the mouse where the window has it (the last mouse event's), kept so that a new place of the picture (the
// scaling, the window's size, another density, fullscreen) puts the hand back under it: mapped again through the
// new window -> picture mapping instead of left at the old picture point. a finger is not followed: it has lifted
// (a tap on the scaling row, a turn of the phone), nothing is left on the window to stay under, and the hand
// keeps its point of the picture
class PointerPlace {
public:
    void mouse(float wx, float wy) { x_ = wx, y_ = wy, have_ = true, touch_ = false; }
    void finger(float wx, float wy) { x_ = wx, y_ = wy, have_ = true, touch_ = true; }
    // true when the picture moved since the last call and the pointer is a mouse: gx, gy then where it is now
    // in the picture. the mouse is asked where it is (a window going fullscreen moves under a mouse that stays
    // put). false after a finger: the hand stays where it is in the picture
    bool moved(const Video& video, int& gx, int& gy);
    bool isMouse() const { return have_ && !touch_; }
    bool isTouch() const { return have_ && touch_; }

private:
    float x_ = 0, y_ = 0;
    bool have_ = false, touch_ = false;
    std::string placed_;
};

struct PickerOptions {
    std::string dataRoot;
    // a disc image dropped on the window or picked by the settings' "load custom iso" (discid.h): its path, and
    // the game returned is the port it runs on (on the web the page's disc, "webdisc:<id>/<name>": web/disc.js).
    // null: no discs
    std::string* disc = nullptr;
    std::string discAtStart;  // this disc as if dropped as soon as it runs (checks)
    // a zip dropped on the launcher (dropzip.h): a state confirmed puts its file here and the game it is of is
    // returned, to start from it. null: no states from a drop
    std::string* stateZip = nullptr;
    std::string dropAtStart;  // this zip as if dropped as soon as it runs (checks)
    std::string dropAnswer;   // and its pane answered: "yes" enter, "no" escape, "" left up
    std::string shotFile;   // draws one picture into it and closes (checks)
    int hoverInShot = -1;   // the art of the series hovered in that picture
    bool settingsOpen = false;  // the settings open from the start (checks)
    int menuOpen = -1;          // the menu of this art of the series open from the start (checks)
    int pressKey = 0;       // pressed as soon as it runs (checks)
    // the checks: these keys pressed one a frame from the first (a pick by them is as a player's), and the launcher
    // closed with nothing picked after this many frames (-1 never); "launcher: first frame" said then
    std::vector<SDL_Keycode> keys;
    int closeAfterFrames = -1;
    std::function<void()> nextFrame;  // the page's turn, between two pictures
    // the checks: each frame once it is drawn, the settings pane and the picture as shown
    std::function<void(const Modal& settings, const gfx::Surface& screen)> onFrame;
    Pointers* pointers = nullptr;     // the touch code the game then goes on with
    DebugOverlay* overlay = nullptr;
    int* pickX = nullptr;             // where the art was picked, the game's hand starts there
    int* pickY = nullptr;
    formats::Bitmap* pickHand = nullptr;  // and the hand as it was there, x and y its own offset
    int* pickHandX = nullptr;
    int* pickHandY = nullptr;
    bool* pickHandDrawn = nullptr;  // there was a mouse or a finger to draw it for
    int startX = -1, startY = -1;   // the hand starts here, coming back from a game
    // the tas tools: a game's menu has "new tas from start" and "play tas recording...", a .tas dropped
    // on the launcher plays; told here (mode "start" or "play", the movie's path, the game) and that game is returned.
    // null: none of it
    // (enhanced: a playback asked for with shift held, played in enhanced mode)
    std::function<void(const std::string& mode, const std::string& path, const std::string& game, bool enhanced)> onTas;
};
// the launcher's font, hand (0 the white one, 1 the active one, with their offsets) and hover sound, for a pane of
// the launcher's look over a game (gamebox.h); false without the launcher's files or font
struct LauncherLook {
    std::optional<formats::FntFile> font;
    formats::Bitmap hand[2];
    int handX[2] = {0, 0}, handY[2] = {0, 0};
    std::string hoverSound;  // hover.ogg as stored
    std::string clickSound;  // click.ogg as stored
};
bool loadLauncherLook(const std::string& dataRoot, LauncherLook& out);

// asks in the window the game will use; null when it was closed
const Game* pickGame(Video& video, audio::Mixer& mixer, const std::vector<const Game*>& games, const PickerOptions& opt);
#ifdef __EMSCRIPTEN__
// the game a tap on the page's copy of the launcher picked (web/index.html launcherBack), taken; or null
const Game* pickedOnPage(const std::vector<const Game*>& games);
#endif

}
