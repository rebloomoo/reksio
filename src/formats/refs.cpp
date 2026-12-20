#include "formats/refs.h"

#include "formats/ann.h"
#include "formats/textcoder.h"

#include <algorithm>
#include <cctype>
#include <set>

namespace bloomoo::formats {

namespace {
const char* const kExts[] = {".ANN", ".IMG", ".WAV", ".OGG", ".SEQ", ".ARR", ".DTA", ".FNT", ".CNV",
                             ".CLASS", ".TXT", ".DEF"};

bool nameChar(char c) {
    return std::isalnum((unsigned char)c) || c == '_' || c == '$' || c == '\\' || c == '/' || c == '.' || c == '-' ||
           c == '&';
}

std::string upper(std::string s) {
    for (char& c : s) c = (char)std::toupper((unsigned char)c);
    return s;
}

std::string normalize(const std::string& p) {
    std::string out;
    for (char c : p) {
        if (c == '\\') c = '/';
        if (c == '/' && (out.empty() || out.back() == '/')) continue;
        out += (char)std::tolower((unsigned char)c);
    }
    return out;
}
}

std::vector<std::string> textFileRefs(const std::string& data) {
    std::vector<std::string> out;
    std::set<std::string> seen;
    auto add = [&](std::string s) {
        if (!s.empty() && seen.insert(s).second) out.push_back(std::move(s));
    };
    for (const std::string& raw : readTextLines(data)) {
        std::string line = upper(raw);
        // sequence speakers name their wav without the extension
        size_t w = line.find("WAVFN");
        if (w != std::string::npos) {
            size_t eq = line.find('=', w);
            if (eq != std::string::npos) {
                size_t a = eq + 1;
                while (a < line.size() && line[a] == ' ') a++;
                size_t b = a;
                while (b < line.size() && nameChar(line[b])) b++;
                if (b > a) {
                    std::string n = line.substr(a, b - a);
                    add(n.find('.') == std::string::npos ? n + ".WAV" : n);
                }
            }
        }
        for (size_t i = 0; i < line.size();) {
            if (!nameChar(line[i])) {
                i++;
                continue;
            }
            size_t j = i;
            while (j < line.size() && nameChar(line[j])) j++;
            std::string tok = line.substr(i, j - i);
            i = j;
            for (const char* e : kExts) {
                size_t el = std::char_traits<char>::length(e);
                if (tok.size() > el && tok.compare(tok.size() - el, el, e) == 0) {
                    add(tok);
                    break;
                }
            }
        }
    }
    return out;
}

std::vector<std::string> annSoundRefs(const std::string& data) {
    std::vector<std::string> out;
    auto a = loadAnn(data);
    if (!a) return out;
    std::set<std::string> seen;
    for (auto& e : a->events)
        for (auto& f : e.frames) {
            // a frame may list several, "SFX\A.WAV;SFX\B.WAV" (eifeltower 3_flame.ann)
            size_t at = 0;
            while (at <= f.sound.size()) {
                size_t semi = f.sound.find(';', at);
                std::string one = f.sound.substr(at, semi == std::string::npos ? std::string::npos : semi - at);
                if (!one.empty() && seen.insert(upper(one)).second) out.push_back(upper(one));
                if (semi == std::string::npos) break;
                at = semi + 1;
            }
        }
    return out;
}

std::vector<std::string> resolveRefs(const std::vector<std::string>& names, const std::vector<std::string>& dirs,
                                     const std::function<bool(const std::string&)>& exists) {
    std::vector<std::string> out;
    std::set<std::string> seen;
    auto tryPath = [&](const std::string& p) {
        std::string n = normalize(p);
        if (!n.empty() && exists(n) && seen.insert(n).second) out.push_back(n);
    };
    for (const std::string& name : names) {
        if (!name.empty() && (name[0] == '$' || name[0] == '&')) {
            // rooted: "$WAVS\X" style, the rest is a game-root path; "$COMMON" and "$DANE" too
            tryPath(name.substr(1));
            continue;
        }
        for (const std::string& d : dirs) tryPath(d + "/" + name);
        tryPath("wavs/" + name);
        tryPath("common/" + name);
        tryPath("common/classes/" + name);
        tryPath(name);
    }
    return out;
}

}
