#include "engine/keyuse.h"

#include "engine/game.h"

#include <cctype>

namespace bloomoo::engine {

static void named(KeyUse& k, const std::string& n) {
    if (n == "LEFT" || n == "RIGHT" || n == "UP" || n == "DOWN") k.arrows = true;
    // " ": the name lookups go by the first character, a space is the space bar (keyCodeByName, riu's keyCodeRiu)
    else if (n == "SPACE" || n == " ") k.space = true;
    else if (n.size() == 1 && std::isdigit((unsigned char)n[0])) {
        if (k.digits.find(n[0]) == std::string::npos) k.digits += n[0];
    }
    else if (n.size() == 1 && std::isalpha((unsigned char)n[0]) && k.letters.find(n[0]) == std::string::npos) k.letters += n[0];
}

// a handler that does something only in the cheat difficulty ({@IF("SGAMEDIFFICULTY","_",""CHEAT"",...)}, dorozka's
// space): no key a player needs on the screen
static bool cheatOnly(const std::string& v) {
    static const std::string head = "{@IF(\"SGAMEDIFFICULTY\",\"_\",\"\"CHEAT\"\",";
    return v.rfind(head, 0) == 0 && v.find(';') == v.size() - 2 && v.back() == '}';
}

KeyUse keyUseOf(const script::CnvFile& cnv) {
    KeyUse k;
    // the literal name, with or without spaces around it (riu writes ISKEYDOWN( "LEFT" )); a name the script reads
    // from an array or a variable is not seen here (GameProfile::touchKeysShown names those scenes' keys)
    static const std::string kCall = "ISKEYDOWN(";
    for (auto& e : cnv.elements) {
        bool keyboard = e->type() == "KEYBOARD";
        for (auto& p : e->props) {
            if (keyboard) {
                for (const char* s : {"ONKEYDOWN^", "ONKEYUP^", "ONCHAR^"})
                    // an empty handler does nothing
                    if (p.name.rfind(s, 0) == 0 && p.value != "{}" && !p.value.empty() && !cheatOnly(p.value)) named(k, p.name.substr(std::string(s).size()));
            }
            for (size_t at = p.value.find(kCall); at != std::string::npos; at = p.value.find(kCall, at + 1)) {
                size_t q = at + kCall.size();
                while (q < p.value.size() && p.value[q] == ' ') q++;
                if (q >= p.value.size() || p.value[q] != '"') continue;
                size_t from = q + 1, to = p.value.find('"', from);
                if (to != std::string::npos) named(k, p.value.substr(from, to - from));
            }
        }
    }
    return k;
}

void KeyUse::show(const char* names) {
    if (!names) return;
    std::string n;
    for (const char* c = names;; c++) {
        if (*c == ',' || !*c) {
            if (!n.empty()) named(*this, n);
            n.clear();
            if (!*c) break;
        } else n += *c;
    }
}

std::string touchKeysIfShown(const TouchKeyIf* rules, const std::string& scene,
                             const std::function<bool(const char* name, std::string& text)>& read) {
    std::string out;
    if (!rules) return out;
    std::string up = scene;
    for (auto& c : up) c = (char)std::toupper((unsigned char)c);
    for (const TouchKeyIf* r = rules; r->scene; r++) {
        std::string text;
        if (up != r->scene || !read(r->variable, text) || text != r->value) continue;
        if (!out.empty()) out += ',';
        out += r->keys;
    }
    return out;
}

}
