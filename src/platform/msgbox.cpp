#include "platform/msgbox.h"

#include "platform/gamebox.h"
#include "platform/pointers.h"
#include "platform/video.h"

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#include <set>

namespace bloomoo::platform {

namespace {
int advance(const formats::FntFile& f, const std::string& t) {
    int x = 0;
    for (char c : t) x += f.letterWidth(0, c);
    return x;
}
}

std::vector<std::string> MsgBoxPane::lines(const formats::FntFile& f, const std::string& text, int w) {
    std::vector<std::string> out;
    std::string para;
    auto flush = [&](const std::string& p) {
        // its words onto lines, a word too long for one cut
        std::string line;
        size_t i = 0;
        const size_t before = out.size();
        while (i <= p.size()) {
            size_t j = p.find(' ', i);
            if (j == std::string::npos) j = p.size();
            std::string word = p.substr(i, j - i);
            i = j + 1;
            std::string tried = line.empty() ? word : line + " " + word;
            if (advance(f, tried) <= w) {
                line = tried;
                continue;
            }
            if (!line.empty()) out.push_back(line);
            line.clear();
            while (advance(f, word) > w) {
                size_t n = 1;
                while (n < word.size() && advance(f, word.substr(0, n + 1)) <= w) n++;
                out.push_back(word.substr(0, n));
                word = word.substr(n);
            }
            line = word;
        }
        if (!line.empty() || out.size() == before) out.push_back(line);
    };
    for (size_t i = 0; i < text.size(); i++) {
        if (text[i] == '\r' && i + 1 < text.size() && text[i + 1] == '\n') continue;
        if (text[i] == '\n' || text[i] == '\r') {
            flush(para);
            para.clear();
        } else {
            para += text[i];
        }
    }
    flush(para);
    return out;
}

MsgBoxPane::MsgBoxPane(const LauncherLook& look, const std::string& caption, const std::string& text, int pictureW, int pictureH,
                       std::vector<std::string> buttons)
    : look_(look) {
    const formats::FntFile& f = *look_.font;
    // the rows' label width: the pane's 640 less its 12 px margins and the label's 8 px insets
    std::vector<std::string> ls = lines(f, text, 640 - 24 - 16);
    if (ls.size() > kMaxLines) {
        ls.resize(kMaxLines);
        ls.back() += "...";
    }
    std::vector<ModalRow> rows;
    for (auto& l : ls) {
        ModalRow r;
        r.label = l;
        rows.push_back(r);
    }
    firstButton_ = rows.size();
    if (buttons.empty()) {
        ModalRow ok;
        ok.value = [] { return std::string("OK"); };
        ok.centered = true;
        ok.act = [this] { closed_ = true; };
        rows.push_back(ok);
    } else {
        choosing_ = true;
        for (size_t i = 0; i < buttons.size(); i++) {
            ModalRow b;
            b.value = [l = buttons[i]] { return l; };
            b.centered = b.framed = true;
            b.act = [this, i] {
                choice_ = (int)i;
                closed_ = true;
            };
            rows.push_back(b);
        }
    }
    modal_ = std::make_unique<Modal>(f, caption, rows, pictureW, pictureH);
    modal_->onClose = [this] {
        if (choosing_ && !closed_) choice_ = -1;
        closed_ = true;
    };
    modal_->open();
}

void MsgBoxPane::pointer(int kind, int x, int y) {
    mx_ = x, my_ = y;
    // the hover of the ok button and the x
    if (choosing_) {
        // a choice: only a button (or the x) closes it
        modal_->pointer(kind, x, y);
        return;
    }
    modal_->pointer(kind == 2 ? 0 : kind, x, y);
    if (kind == 1) pressed_ = true;
    if (kind == 2 && pressed_) closed_ = true;
}

void MsgBoxPane::key(SDL_Keycode k) {
    if (!choosing_) {
        closed_ = true;
        return;
    }
    if (k == SDLK_ESCAPE) {
        choice_ = -1;
        closed_ = true;
    } else if (k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_SPACE) {
        const int h = modal_->hover();
        choice_ = h >= (int)firstButton_ ? h - (int)firstButton_ : 0;
        closed_ = true;
    } else {
        modal_->key(k);
    }
}

const gfx::Surface& MsgBoxPane::compose(const gfx::Surface& under) {
    out_ = under;
    modal_->draw(out_);
    const int which = modal_->hover() >= 0 || modal_->closeHover() ? 1 : 0;
    const formats::Bitmap& h = look_.hand[which];
    if (!h.px.empty() && mx_ > -1000) gfx::blit(out_, h, mx_ + look_.handX[which], my_ + look_.handY[which], 255);
    return out_;
}

int MsgBoxLoop::run(MsgBoxPane& pane, const gfx::Surface& under, int x, int y) {
    pane.pointer(0, x, y);
    // what was pressed while it was up: their lifts are the box's. the other lifts (a press from before it) and
    // what is not the box's at all go back to the app's loop
    std::set<SDL_Scancode> keys;
    std::set<SDL_FingerID> fingers;
    std::set<uint8_t> buttons;
    std::vector<SDL_Event> back;
    while (!pane.closed()) {
        SDL_Event ev;
        while (!pane.closed() && poll(ev)) {
            switch (ev.type) {
            case SDL_EVENT_QUIT:
            case SDL_EVENT_TERMINATING:
                back.push_back(ev);
                pane.key();
                break;
            case SDL_EVENT_KEY_DOWN:
                if (ev.key.repeat) break;
                keys.insert(ev.key.scancode);
                if (toggleFullscreen && isFullscreenKey(ev.key.key, ev.key.mod)) toggleFullscreen();
                else pane.key(ev.key.key);
                break;
            case SDL_EVENT_KEY_UP:
                if (!keys.erase(ev.key.scancode)) back.push_back(ev);
                break;
            case SDL_EVENT_MOUSE_MOTION:
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_MOUSE_BUTTON_UP: {
                const bool motion = ev.type == SDL_EVENT_MOUSE_MOTION;
                int gx = 0, gy = 0;
                if (toPicture) toPicture(motion ? ev.motion.x : ev.button.x, motion ? ev.motion.y : ev.button.y, gx, gy);
                if (motion) {
                    pane.pointer(0, gx, gy);
                } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                    buttons.insert(ev.button.button);
                    pane.pointer(1, gx, gy);
                } else if (buttons.erase(ev.button.button)) {
                    pane.pointer(2, gx, gy);
                } else {
                    back.push_back(ev);
                }
                break;
            }
            case SDL_EVENT_FINGER_DOWN:
            case SDL_EVENT_FINGER_MOTION:
            case SDL_EVENT_FINGER_UP:
            case SDL_EVENT_FINGER_CANCELED: {
                // a trackpad's fingers are no pointer (its mouse events are), as for the game options box
                if (ev.tfinger.touchID == SDL_MOUSE_TOUCHID || ev.tfinger.touchID == SDL_PEN_TOUCHID || (takesFinger && !takesFinger(ev.tfinger.touchID))) break;
                int ww = 800, wh = 600, gx = 0, gy = 0;
                if (windowSize) windowSize(ww, wh);
                float wx = 0, wy = 0;
                Pointers::fingerAt(ev, ww, wh, wx, wy);
                if (toPicture) toPicture(wx, wy, gx, gy);
                if (ev.type == SDL_EVENT_FINGER_DOWN) {
                    fingers.insert(ev.tfinger.fingerID);
                    pane.pointer(1, gx, gy);
                } else if (ev.type == SDL_EVENT_FINGER_MOTION) {
                    if (fingers.count(ev.tfinger.fingerID)) pane.pointer(0, gx, gy);
                } else if (fingers.erase(ev.tfinger.fingerID)) {
                    // a tap; a cancelled finger closes nothing
                    if (ev.type == SDL_EVENT_FINGER_UP) pane.pointer(2, gx, gy);
                } else {
                    back.push_back(ev);
                }
                break;
            }
            case SDL_EVENT_MOUSE_WHEEL:
                break;
            default:
                back.push_back(ev);
                break;
            }
        }
        if (present) present(pane.compose(under));
        frames++;
        if (!pane.closed() && sleep) sleep(16);
    }
    for (auto& e : back) pushBack(e);
    return 1;
}

MsgBoxLoop MsgBoxLoop::forVideo(Video& video) {
    MsgBoxLoop l;
    l.present = [&video](const gfx::Surface& s) { video.present(s); };
    l.toPicture = [&video](float wx, float wy, int& gx, int& gy) { video.toGame(wx, wy, gx, gy); };
    l.windowSize = [&video](int& w, int& h) { SDL_GetWindowSize(video.window(), &w, &h); };
    l.toggleFullscreen = [&video] { video.toggleFullscreen(); };
    l.takesFinger = [](SDL_TouchID id) { return GameBox::takesFinger(SDL_GetTouchDeviceType(id)); };
    l.sleep = [](uint32_t ms) {
#ifdef __EMSCRIPTEN__
        emscripten_sleep(ms);
#else
        SDL_Delay(ms);
#endif
    };
    return l;
}

}
