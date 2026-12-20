// riu's CWindow parts (engine/window_riu.h), read with rea ghidra (u7)
#include "engine/window_riu.h"

#include "engine/game.h"
#include "engine/msgbox.h"
#include "engine/rvecstatics.h"
#include "engine/window.h"
#include "objects/behaviour.h"

#include <cstdio>

namespace bloomoo::engine {

namespace {
void refuse(const char* what) {
    if (objects::strictMode()) objects::strictCrash(what);
}
}

// the box goes to stderr in both modes and the call goes on (MB_OK / MB_ICONHAND give IDOK)
int WindowRiuOs::messageBox(uintptr_t, const std::string& text, const std::string& caption, uint32_t) {
    std::fprintf(stderr, "%s: %s\n", caption.c_str(), text.c_str());
    return 1;
}
uint16_t WindowRiuOs::registerClass(uintptr_t, const std::string&, uint32_t, uint32_t, uintptr_t, uintptr_t* cursor) {
    refuse("RegisterClassA (refused: CWindow::InitApplication 0x100a2320)");
    if (cursor) *cursor = 0;
    return 0;
}
uint32_t WindowRiuOs::getLastError() { return 0; }
int WindowRiuOs::getSystemMetrics(int) {
    refuse("GetSystemMetrics (refused: CWindow::InitInstance 0x100a3620)");
    return 0;
}
uintptr_t WindowRiuOs::createWindow(const std::string&, const std::string&, uint32_t, int, int, uintptr_t, uintptr_t) {
    refuse("CreateWindowExA (refused: CWindow::InitInstance 0x100a3620)");
    return 0;
}
void WindowRiuOs::setMenu(uintptr_t, uintptr_t) { refuse("SetMenu (refused: CWindow::InitInstance 0x100a3620)"); }
void WindowRiuOs::showWindow(uintptr_t, int) { refuse("ShowWindow (refused: riu's CWindow)"); }
void WindowRiuOs::updateWindow(uintptr_t) { refuse("UpdateWindow (refused: CWindow::InitInstance 0x100a3620)"); }
void WindowRiuOs::setFocus(uintptr_t) { refuse("SetFocus (refused: CWindow::InitInstance 0x100a3620)"); }
void WindowRiuOs::postQuitMessage(int) { refuse("PostQuitMessage (refused: CWindow::OnDestroy 0x100a4330)"); }
uintptr_t WindowRiuOs::createDialog(uintptr_t, int, uintptr_t) {
    refuse("CreateDialogParamA (refused: CWindow::OnWindowCommand 0x100a51a0)");
    return 0;
}

WindowRiuOs& refusedWindowRiuOs() {
    static WindowRiuOs o;
    return o;
}

WindowRiu::WindowRiu(uintptr_t h, int w, int hgt) : hwnd(h), sizeW(w), sizeH(hgt) {
    // +0x90 / +0x94 the size (+0x88 / +0x8c stay 0)
    global.x1 = w;
    global.y1 = hgt;
}

void WindowRiu::showError() {
    if (error == 0) return;
    os->messageBox(hwnd, WindowParts::errorText(error), title, 0);
}

int WindowRiu::initApplication(int icon, int cursor, int menuId) {
    // the menu name: none for -1, else MAKEINTRESOURCE(menu & 0xffff)
    uintptr_t menuName = menuId != -1 ? static_cast<uintptr_t>(menuId & 0xffff) : 0;
    uintptr_t cur = 0;
    uint16_t atom = os->registerClass(instance, className, static_cast<uint32_t>(icon & 0xffff),
                                      static_cast<uint32_t>(cursor & 0xffff), menuName, &cur);
    // LoadCursorA's handle goes to +0x54 before RegisterClassA
    mainCursor = cur;
    if (atom == 0) {
        error = -1000;
        error = static_cast<int32_t>(os->getLastError());
    }
    return 0;
}

int WindowRiu::initInstance(bool windowed) {
    int w = 0, h = 0;
    if (windowed) {
        w = os->getSystemMetrics(0x20) + sizeW;
        h = os->getSystemMetrics(0x21);
        h = h + os->getSystemMetrics(0xf) + os->getSystemMetrics(4) + sizeH;
    }
    const uint32_t style = windowed ? 0x10ca0000u : 0x80000000u;
    hwnd = os->createWindow(className, title, style, w, h, menu, instance);
    if (hwnd == 0) {
        error = -999;
        error = static_cast<int32_t>(os->getLastError());
        return -1;
    }
    if (windowed && menu != 0) os->setMenu(hwnd, menu);
    os->showWindow(hwnd, showCmd);
    os->updateWindow(hwnd);
    os->setFocus(hwnd);
    return 0;
}

int WindowRiu::onMove(int x, int y, void (*refreshMoved)(void*, int, int), void (*invalidate)(void*)) {
    if (!windowMode) return 0;
    client.x1 = sizeW + x;
    client.x0 = x;
    client.y1 = sizeH + y;
    client.y0 = y;
    if (refresh) {
        if (refreshMoved) refreshMoved(refresh, x, y);
        if (invalidate) invalidate(refresh);
    }
    return 0;
}

int WindowRiu::onDestroy() {
    os->postQuitMessage(0);
    return 0;
}

void WindowRiu::center(int refreshWidth, int refreshHeight, void (*refreshMoved)(void*, int, int)) {
    if (!refresh) {
        // vt 0x68 of a null +0x68
        refuse("CWindow::Center 0x100a4710 (the refresh screen +0x68 null)");
        return;
    }
    const int dx = ((client.x1 - client.x0) - refreshWidth) >> 1;
    const int dy = ((client.y1 - client.y0) - refreshHeight) >> 1;
    global.y0 += dy;
    global.x0 += dx;
    global.y1 += dy;
    global.x1 += dx;
    if (refreshMoved) refreshMoved(refresh, dx, dy);
}

int WindowRiu::fSeek(WindowRiuFile* f, int offset, int origin) {
    if (bigFile && bigFile->file() == f) return bigFile->seek(offset, origin);
    if (!f) {
        refuse("CWindow::FSeek 0x100a4f90 (CFile::Seek of a null file)");
        return -1;
    }
    return f->seek(offset, origin);
}

int WindowRiu::fTell(WindowRiuFile* f) {
    if (bigFile && bigFile->file() == f) return bigFile->tell();
    if (!f) {
        refuse("CWindow::FTell 0x100a4fd0 (CFile::Tell of a null file)");
        return -1;
    }
    return f->tell();
}

std::string WindowRiu::quitOnErrorText(int32_t code, const std::string& text) {
    if (code != 2000) return "";
    // the dll's cp1250 bytes (read_bytes 0x100f3bf0 .. 0x100f3c2b) written as utf-8, as ric's (window_ric.cpp)
    return "Wystąpił błąd krytyczny, plik: " + text + " nie został odnaleziony.";
}

void WindowRiu::quitOnError(int32_t code, const std::string& text) {
    // CUnit6::quitOnError of the current unit is the ICF body 0x1008ddc0 (return false): it never takes the error
    const std::string box = quitOnErrorText(code, text);
    if (box.empty()) return;
    os->messageBox(hwnd, box, title, 0x10);
    // the box itself (engine/msgbox.h): up until closed, then the call goes on (no quit in riu); +0x2c is the buffer
    // of the CXString at +0x24, the title. enhanced mode: the game goes on after it anyway, so the
    // stderr line alone; strict mode shows it
    if (objects::strictMode()) messageBoxA(quitOnErrorBoxText(text), title, kMbIconHand);
}

WindowRiuMessage* fifoPopRiu(std::deque<WindowRiuMessage*>& q) {
    if (q.empty()) {
        refuse("CFifoQuene::pop 0x10088730 (the front of an empty queue)");
        return nullptr;
    }
    WindowRiuMessage* m = q.front();
    q.pop_front();
    return m;
}

void* lifoPopRiu(std::deque<void*>& q) {
    if (q.empty()) {
        refuse("CLifoQuene::pop 0x10088750 (the slot before an empty queue's array)");
        return nullptr;
    }
    void* p = q.back();
    q.pop_back();
    return p;
}

void WindowRiu::processMessages() {
    for (;;) {
        WindowRiuMessage* m = fifoPopRiu(messages);
        if (!m) break;  // pop's null ends the loop
        if (!m->receiver) {
            refuse("CWindow::processMessages 0x100a5b20 (vt 0x1c of a null receiver)");
        } else {
            m->result = m->receiver->onMessage(*m);
        }
        if (m->notify) {
            if (!m->sender) refuse("CWindow::processMessages 0x100a5b20 (vt 0x18 of a null sender)");
            else m->sender->onAnswer(*m);
        }
        delete m;
    }
}

void WindowRiu::onWindowCommand(int id, void (*appCommand)(void*, int)) {
    auto app = [&] {
        if (!application) {
            refuse("CWindow::OnWindowCommand 0x100a51a0 (vt 0x38 of a null application)");
            return;
        }
        if (appCommand) appCommand(application, id);
    };
    if (id == 0x9c41) {
        quit();
        app();
        return;
    }
    if (id == 0x9c42 || id == 0x9c43) {
        dialogKind = id == 0x9c42 ? 0xd : 5;
        uintptr_t dlg = os->createDialog(instance, 0x6b, hwnd);
        os->showWindow(dlg, 5);
    }
    app();
}

void* WindowRiu::getCurrentUnit(void* (*containerOf)(void*), void* (*currentUnit)(void*)) const {
    if (!application || !containerOf) return nullptr;
    void* c = containerOf(application);
    if (!c || !currentUnit) return nullptr;
    return currentUnit(c);
}

WindowRiuLog*& windowRiuLog() {
    static WindowRiuLog* log = nullptr;
    return log;
}

void windowCreateLogRiu() {
    WindowRiuLog*& l = windowRiuLog();
    if (l) return;
    // a pLog random_vector wrote is not null to the test: no log is made
    const int s = game().randomVectorSlots.logPtr;
    if (s > 0 && rvec::written(s) && rvec::value(s) != 0) return;
    l = new WindowRiuLog;
    rvec::logPointerWritten();
    // CFile("Log.log", 0xe): the port opens no file
    l->name = "Log.log";
}

void windowDestroyLogRiu() {
    rvec::logPointer("CWindow::destroyLog 0x100a59e0 (the log 0x102b55d4 random_vector wrote)");
    WindowRiuLog*& l = windowRiuLog();
    delete l;
    l = nullptr;
}

void windowSendRiu(const std::string&) {
    // pRealtimeLog 0x102b55d8 is never set in PIKLIB71 but by random_vector's write: then FUN_10089750 through it
    (void)rvec::realtimeLogSet("CWindow::send 0x100a5840 (pRealtimeLog 0x102b55d8 random_vector wrote)");
}

void windowToLogRiu(const std::string& text, bool write) {
    if (!write) return;
    rvec::logPointer("CWindow::toLog 0x100a5a10 (the log 0x102b55d4 random_vector wrote)");
    WindowRiuLog* l = windowRiuLog();
    if (!l) {
        // FUN_1002b610 reads the CFile through ECX = pLog without a test
        refuse("CWindow::toLog 0x100a5a10 (the log 0x102b55d4 null)");
        return;
    }
    l->lines.push_back(text + "\n");
    windowSendRiu(text);
}

std::string realtimeLogLineRiu(const std::string& text) {
    if (!text.empty() && text.back() == '\n') return text.substr(0, text.size() - 1);
    return text;
}

void quitOnErrorRiu(int32_t code, const std::string& text) {
    WindowRiu w;
    w.title = "Reksio i Ufo";
    w.quitOnError(code, text);
}

}
