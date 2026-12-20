#include "engine/msgbox.h"

namespace bloomoo::engine {

MsgBoxHook& msgBoxHook() {
    static MsgBoxHook h;
    return h;
}

std::string quitOnErrorBoxText(const std::string& text) {
    return "Wyst\xb9pi\xb3 b\xb3\xb9" "d krytyczny, plik: " + text + " nie zosta\xb3 odnaleziony.";
}

int messageBoxA(const std::string& text, const std::string& caption, uint32_t type) {
    MsgBoxHook& h = msgBoxHook();
    if (!h) return kIdOk;
    // a box while one is up (a hook's loop that reached the engine again) is never made: the dll's box is modal
    static bool up = false;
    if (up) return kIdOk;
    up = true;
    const int r = h(text, caption, type);
    up = false;
    return r;
}

}
