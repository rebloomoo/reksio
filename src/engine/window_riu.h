#pragma once
// riu's CWindow (RiU-piklib71/PIKLIB71.dll, 0xf0 bytes, the old model: the window owns the message loop, the units'
// container and the listeners) as far as the port has no shared code for it: its fields, the functions only riu has
// and the ones whose riu body differs from ric's. read with rea ghidra (u7). every OS call goes through WindowRiuOs (refused by default: strictCrash under BLOOMOO_STRICT=1, the
// guard takes the call's failure; a message box goes to stderr in both modes and the call goes on, as the dll's does).
// the folder side of the window (ChDir 0x100a4bb0, GetCurrentDirectoryA 0x100a4c90 / 0x100a4e30, FindFirst
// 0x100a4ea0, FindNext 0x100a4f60) is riu-text's FolderRiuWindow (engine/folder_riu_risp.h)
#include "gfx/surface.h"

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace bloomoo::engine {

// the OS calls of riu's CWindow
struct WindowRiuOs {
    virtual ~WindowRiuOs() = default;
    // MessageBoxA(hwnd, text, caption, type): IDOK
    virtual int messageBox(uintptr_t hwnd, const std::string& text, const std::string& caption, uint32_t type);
    // LoadIconA / LoadCursorA / GetStockObject(4) and RegisterClassA of InitApplication; the cursor handle into
    // *cursor; 0 when it failed
    virtual uint16_t registerClass(uintptr_t instance, const std::string& className, uint32_t icon, uint32_t cursorId,
                                   uintptr_t menuName, uintptr_t* cursor);
    virtual uint32_t getLastError();
    virtual int getSystemMetrics(int index);
    // CreateWindowExA(0, className, title, style, 0, 0, w, h, NULL, menu, instance, NULL): 0 when it failed
    virtual uintptr_t createWindow(const std::string& className, const std::string& title, uint32_t style, int w,
                                   int h, uintptr_t menu, uintptr_t instance);
    virtual void setMenu(uintptr_t hwnd, uintptr_t menu);
    virtual void showWindow(uintptr_t hwnd, int cmd);
    virtual void updateWindow(uintptr_t hwnd);
    virtual void setFocus(uintptr_t hwnd);
    virtual void postQuitMessage(int code);
    // CreateDialogParamA(instance, 0x6b, hwnd, the dialog procedure 0x100a5210, 0): the dialog's window
    virtual uintptr_t createDialog(uintptr_t instance, int id, uintptr_t parent);
};
WindowRiuOs& refusedWindowRiuOs();

// a CBigFile at the window's +0x6c (CWindow::OpenResources 0x100a2ec0 makes one): riu's start-up never does (the
// exe hands an empty name: CApplication::preinitializeApplication 0x1000c210 tests +0x34 > 0), so only a test gives one
struct WindowRiuBigFile {
    virtual ~WindowRiuBigFile() = default;
    virtual bool fileExists(const std::string& name) = 0;  // CBigFile::FileExists
    virtual bool dirExists(const std::string& name) = 0;   // CBigFile::DirExists
    virtual const void* file() const = 0;                  // +0xc, the CFile the big file reads
    virtual int seek(int offset, int origin) = 0;          // CBigFile::Seek
    virtual int tell() = 0;                                // CBigFile::Tell
};

// a CFile as FSeek / FTell hand it on (CFile::Seek / Tell)
struct WindowRiuFile {
    virtual ~WindowRiuFile() = default;
    virtual int seek(int offset, int origin) = 0;
    virtual int tell() = 0;
};

// a CXObject a CMessage names: its vt 0x1c (the receiver's answer) and vt 0x18 (the sender's notification)
struct WindowRiuMessageTarget {
    virtual ~WindowRiuMessageTarget() = default;
    virtual int onMessage(struct WindowRiuMessage& m) = 0;  // vt 0x1c
    virtual void onAnswer(struct WindowRiuMessage& m) = 0;  // vt 0x18
};

// riu's CMessage (0x28 bytes, vtable 0x100b6f6c): the ctor 0x1007fca0 = ric's 0x100bb750 but for the CXObject byte
// +4 it does not clear (objects/message_ric_riu.h, the same fields); sender +0x10, receiver +0x14, code +0x18, the two
// parameters +0x1c / +0x20, notify +0x24, result +0x28 (setResult 0x1007fcf0, getResult 0x1009cad0 (ICF))
struct WindowRiuMessage {
    WindowRiuMessageTarget* sender = nullptr;
    WindowRiuMessageTarget* receiver = nullptr;
    int code = 0, p1 = 0, p2 = 0;
    bool notify = false;
    int result = 0;
};

// CLog5 (4 bytes: a CFile*): FUN_1002b560 makes the CFile("Log.log", 0xe) (0x100f3c2c), FUN_1002b610 writes
// fprintf("%s") + fflush, FUN_1002b5f0 deletes the CFile. the port writes no file: the lines stay here
struct WindowRiuLog {
    std::string name;
    std::vector<std::string> lines;
};

struct WindowRiu {
    int32_t error = 0;                 // +8
    uintptr_t hwnd = 0;                // +0xc
    uintptr_t instance = 0;            // +0x10
    int32_t showCmd = 0;               // +0x14
    std::string className;             // +0x18
    std::string title;                 // +0x24 ("Reksio i Ufo" from the exe)
    void* application = nullptr;       // +0x30
    void* directDrawSurface = nullptr; // +0x34
    int32_t sizeW = 0, sizeH = 0;      // +0x38 / +0x3c, the exe's 800 x 600
    bool ticked = false;               // +0x40 (CWindow::Tick)
    bool quitting = false;             // +0x41 (quit 0x100a5b90)
    bool flag42 = false;               // +0x42, the command line's +0x30
    bool mouseOn = true;               // +0x43 (enableMouse)
    void* collisionInspector = nullptr;  // +0x48
    void* commandLine = nullptr;       // +0x4c
    bool cursorLocked = false;         // +0x50 (LockCursor / UnLockCursor)
    uintptr_t mainCursor = 0;          // +0x54 (InitApplication's LoadCursorA)
    uintptr_t activeCursor = 0;        // +0x58
    uintptr_t waitCursor = 0;          // +0x5c
    uintptr_t menu = 0;                // +0x60
    void* surface = nullptr;           // +0x64
    void* refresh = nullptr;           // +0x68, the CRefreshScreen
    WindowRiuBigFile* bigFile = nullptr;  // +0x6c
    gfx::Rect client;                  // +0x70 (+0x74 .. +0x80)
    gfx::Rect global;                  // +0x84 (+0x88 .. +0x94)
    gfx::Rect clipIn;                  // +0x98 (+0x9c .. +0xa8)
    gfx::Rect clipOut;                 // +0xac (+0xb0 .. +0xbc)
    bool flagC0 = true;                // +0xc0
    bool windowMode = false;           // +0xc2, the command line's isWindowMode
    void* music = nullptr;             // +0xc4, the music player (FUN_10083ee0)
    void* unitContainer = nullptr;     // +0xc8 (+200)
    void* timer = nullptr;             // +0xcc, the CXTimer
    std::string soundPath;             // +0xd0 (SetSoundFXPath)
    void* keyboard = nullptr;          // +0xdc, the keyboard poller (0x620 bytes)
    std::deque<WindowRiuMessage*> messages;  // +0xe8, a CFifoQuene (vt 0x58 push, vt 0x5c pop, 0 when empty)
    bool active = false;               // +0xec (Activate / OnActivateApp)
    WindowRiuOs* os = &refusedWindowRiuOs();

    // CWindow(HWND, CXSize) 0x100a2aa0: +0xc the window, +0x38 / +0x3c and +0x90 / +0x94 the size, +0x43 and +0xc0
    // set, the rest 0 or empty. its CoInitialize, srand(GetTickCount()), CXTimer, music player, createLog, keyboard
    // poller, listener arrays, message fifo and CCollisionInspector are the port's engine parts (unreachable in riu: no
    // reference but the export table)
    WindowRiu() = default;
    WindowRiu(uintptr_t hwnd, int w, int h);

    // the plain getters and setters (PIKLIB71 0x10001660 .. 0x10001a30, inlines of the class)
    uintptr_t getInstance() const { return instance; }            // 0x10001660 (ICF): +0x10
    gfx::Rect getClientRect() const { return client; }            // 0x10001860: +0x74 .. +0x80
    gfx::Rect getGlobalRect() const { return global; }            // 0x100018a0: +0x88 .. +0x94
    int width() const { return client.x1 - client.x0; }           // 0x100018e0: +0x7c - +0x74
    int height() const { return client.y1 - client.y0; }          // 0x100018f0: +0x80 - +0x78
    void* getApplicationInterface() const { return application; } // 0x10001900 (ICF): +0x30
    void setUnitContainer(void* c) { unitContainer = c; }         // 0x10001930: +0xc8
    void* getUnitContainer() const { return unitContainer; }      // 0x10001940: +0xc8
    void* getSurface() const { return surface; }                  // 0x10001980: +0x64
    uintptr_t getMainCursor() const { return mainCursor; }        // 0x10001990 (ICF): +0x54
    WindowRiuBigFile* resource() const { return bigFile; }        // 0x100019e0 (ICF): +0x6c
    void setClippingOut(const gfx::Rect& r) { clipOut = r; }      // 0x100019f0: CXRect::operator= into +0xac
    void setClippingIn(const gfx::Rect& r) { clipIn = r; }        // 0x10001a30: CXRect::operator= into +0x98
    void* getCollisionInspectorInterface() const { return collisionInspector; }  // 0x100a5ba0: +0x48
    void quit() { quitting = true; }                              // 0x100a5b90 (ICF CMC_Keyboard::enable): +0x41

    // ShowError 0x100a2170: +8 non zero: the code's text (-0x3e6, -0x3e5, 3000, any other: WindowParts::errorText,
    // the same four strings at 0x100f3b1c .. 0x100f3b84) in MessageBoxA(+0xc, text, +0x2c the title, 0)
    void showError();
    // InitApplication(icon, cursor, menu) 0x100a2320: menu -1 none; the class (style 0xb, the window procedure
    // 0x100a23d0, the icon and cursor of +0x10, GetStockObject(4), +0x20 the class name); the cursor into +0x54;
    // RegisterClassA 0: +8 = -1000, then +8 = GetLastError(). 0 either way
    int initApplication(int icon, int cursor, int menuId);
    // InitInstance(windowed) 0x100a3620: windowed: w = SM_CXFRAME(0x20) + +0x38, h = SM_CYFRAME(0x21) +
    // SM_CYMENU(0xf) + SM_CYCAPTION(4) + +0x3c, else 0, 0; CreateWindowExA(0, +0x20, +0x2c, windowed 0x10ca0000 else
    // 0x80000000, 0, 0, w, h, NULL, +0x60, +0x10, NULL) into +0xc; 0: +8 = -999, then GetLastError(), -1. windowed
    // with a menu: SetMenu; ShowWindow(+0x14), UpdateWindow, SetFocus; 0
    int initInstance(bool windowed);
    // OnMove(x, y) 0x100a4350 (vt): windowed (+0xc2) only: +0x74 = x, +0x7c = +0x38 + x, +0x78 = y, +0x80 = +0x3c + y,
    // and with a refresh screen its vt 0x34 (x, y) and CRefreshScreen::Invalidate(NULL); 0
    int onMove(int x, int y, void (*refreshMoved)(void* refresh, int x, int y) = nullptr,
               void (*invalidate)(void* refresh) = nullptr);
    // OnDestroy 0x100a4330 (vt): PostQuitMessage(0); 0
    int onDestroy();
    // Center 0x100a4710: dx = (Width - the refresh screen's vt 0x68 width) >> 1, dy = (Height - vt 0x6c height) >> 1
    // (arithmetic shifts), the global rect moved by them, then the refresh screen's vt 0x34 (dx, dy). unreachable in
    // riu: no reference but the export table
    void center(int refreshWidth, int refreshHeight, void (*refreshMoved)(void* refresh, int x, int y) = nullptr);
    // FileExists(name) 0x100a50d0 / DirExists(name) 0x100a5000: false without a big file, else its answer
    bool fileExists(const std::string& name) const { return bigFile && bigFile->fileExists(name); }
    bool dirExists(const std::string& name) const { return bigFile && bigFile->dirExists(name); }
    // FSeek(file, off, origin) 0x100a4f90 / FTell(file) 0x100a4fd0: the big file's when its +0xc is that file, else
    // CFile::Seek / Tell. unreachable in riu: no reference but the export table
    int fSeek(WindowRiuFile* f, int offset, int origin);
    int fTell(WindowRiuFile* f);
    // QuitOnError(object, text) 0x100a52f0: the object's +8; with a unit container and a current unit,
    // CUnit6::quitOnError 0x1008ddc0 (ICF: false) decides nothing; then code 2000: "Wystąpił błąd krytyczny, plik: "
    // (0x100f3c0c) + text + " nie został odnaleziony." (0x100f3bf0) in MessageBoxA(+0xc, .., +0x2c, MB_ICONHAND)
    void quitOnError(int32_t code, const std::string& text);
    static std::string quitOnErrorText(int32_t code, const std::string& text);
    // postMessage(m) 0x100a5b00: the fifo's push (vt 0x58)
    void postMessage(WindowRiuMessage* m) { messages.push_back(m); }
    // processMessages 0x100a5b20: pop (vt 0x5c, fifoPopRiu: an empty fifo is read anyway) until null: setResult(the receiver's vt 0x1c(m)), notify set: the
    // sender's vt 0x18(m); the message deleted (vt 0 with 1). the receiver / sender read through without a null test
    void processMessages();
    // OnWindowCommand(id) 0x100a51a0 (the menu's WM_COMMAND): 0x9c41: quit (+0x41), the application's vt 0x38(id);
    // 0x9c42 / 0x9c43: the dialog's list kind 0x102b55b8 = 0xd / 5, CreateDialogParamA(+0x10, 0x6b, +0xc, 0x100a5210)
    // and ShowWindow(5), then vt 0x38(id); any other id: vt 0x38(id). unreachable in riu: the exe has no menu (0 to
    // InitApplication) and nothing else calls it
    void onWindowCommand(int id, void (*appCommand)(void* application, int id) = nullptr);
    int dialogKind = 0;  // 0x102b55b8

    // GetCurrentUnit 0x100a4a10: +0x30 and its +0x14 (the CUnitContainer6) non null: CUnitContainer6::getCurrentUnit,
    // else null
    void* getCurrentUnit(void* (*containerOf)(void* application), void* (*currentUnit)(void* container)) const;
};

// riu's CFifoQuene::pop 0x10088730 (also CXFifoQuene's, ICF) and CLifoQuene::pop 0x10088750 (CXLifoQuene's): the
// front (the array's +0x18[0]) or the last slot (+0x18[+0x10 - 1]) read and removeAt'ed with no empty test (ric's
// CLifoQuene::pop 0x100c6020 returns 0 for an empty one). an empty queue reads a slot nothing wrote: strictCrash, the
// guard null
WindowRiuMessage* fifoPopRiu(std::deque<WindowRiuMessage*>& q);
void* lifoPopRiu(std::deque<void*>& q);

// the static log (CWindow::pLog 0x102b55d4, pRealtimeLog 0x102b55d8)
// createLog 0x100a58f0: none yet: new CLog5("Log.log") (FUN_1002b560); destroyLog 0x100a59e0: its CFile deleted
// (FUN_1002b5f0), the log deleted, the pointer 0; toLog(text, write) 0x100a5a10: write set: text + "\n" (operator+)
// written (FUN_1002b610: fprintf "%s", fflush) and send(text); send(text) 0x100a5840: with a realtime log
// FUN_10089750 (the dialog list's LB_ADDSTRING), whose pointer nothing in PIKLIB71 sets (xrefs 0x100a585a,
// 0x100a58c0 read it, 0x100c7568 the export table), so never
WindowRiuLog*& windowRiuLog();
void windowCreateLogRiu();
void windowDestroyLogRiu();
void windowToLogRiu(const std::string& text, bool write);
void windowSendRiu(const std::string& text);
// FUN_10089750 (the realtime log's add): a window (+0xc) set: a text ending in '\n' loses it (Left(-1)), then
// SendDlgItemMessageA(+0xc, 0x3ea, LB_ADDSTRING, -1, text); none in riu (above)
std::string realtimeLogLineRiu(const std::string& text);

// the box of QuitOnError with the exe's title, for CImage::Load's missing file (riu-btn's imageFileMissingRiu)
void quitOnErrorRiu(int32_t code, const std::string& text);

}
