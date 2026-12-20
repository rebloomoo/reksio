#pragma once
// which keys a scene's own scripts really listen to, read from its cnv: the signals and the call the
// dll's keyboard has (CMC_Keyboard ONKEYDOWN^NAME, ONKEYUP^NAME, ONCHAR^NAME, KEYBOARD^ISKEYDOWN("NAME")).
// a bare ONKEYDOWN with GETLATESTKEY is how the games read cheat strings and skip cutscenes: it names no
// key, it does not count. what decides the on screen keys of a touch screen, nothing else
#include "script/cnv.h"

#include <cctype>
#include <functional>
#include <string>

namespace bloomoo::engine {

struct KeyUse {
    bool arrows = false, space = false;
    std::string digits;   // the digit keys named, once each
    std::string letters;  // the letter keys named, upper case, once each
    bool operator==(const KeyUse&) const = default;
    // the scene is played with the keyboard. letters alone are a debug or a page key (konst_eczka's D, F,
    // R, the episode's P)
    bool wanted() const { return arrows || space || !digits.empty(); }
    // the touch screen also has these, key names as a script writes them separated by commas ("UP,LEFT,RIGHT"): a
    // scene that reads its keys from an array (GameProfile::touchKeysShown)
    void show(const char* names);
    // the touch screen leaves these out (digits and letters, either case: a script's ONCHAR^o names it as typed): a
    // key the scene names that no player needs (GameProfile::touchKeysHidden, kTouchKeysHiddenEverywhere). the
    // keyboard still has them
    void hide(const char* keys) {
        if (!keys) return;
        for (const char* c = keys; *c; c++)
            for (std::string* s : {&digits, &letters})
                std::erase_if(*s, [&](char x) { return std::toupper((unsigned char)x) == std::toupper((unsigned char)*c); });
    }
};
// ("and p key ignore too"): P, the pause key every scene that names it has, gets no button
inline constexpr const char* kTouchKeysHiddenEverywhere = "P";

KeyUse keyUseOf(const script::CnvFile& cnv);

struct TouchKeyIf;
// the keys of the rules for this scene whose variable holds the rule's value, names separated by commas for
// KeyUse::show. read(name, text) gives the variable's text, false when there is no such variable; it only reads
std::string touchKeysIfShown(const TouchKeyIf* rules, const std::string& scene,
                             const std::function<bool(const char* name, std::string& text)>& read);

}
