#include "platform/tasmovie.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>

namespace bloomoo::platform::tas {

using engine::HostEvent;

uint64_t fnv64(const std::string& bytes) {
    uint64_t h = 1469598103934665603ull;
    for (unsigned char c : bytes) h = (h ^ c) * 1099511628211ull;
    return h;
}

std::string hex64(uint64_t v) {
    char b[20];
    std::snprintf(b, sizeof b, "%016llx", (unsigned long long)v);
    return b;
}

static const char kB64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string base64(const std::string& in) {
    std::string out;
    out.reserve((in.size() + 2) / 3 * 4);
    size_t i = 0;
    for (; i + 2 < in.size(); i += 3) {
        uint32_t v = (uint8_t)in[i] << 16 | (uint8_t)in[i + 1] << 8 | (uint8_t)in[i + 2];
        out += kB64[v >> 18];
        out += kB64[(v >> 12) & 63];
        out += kB64[(v >> 6) & 63];
        out += kB64[v & 63];
    }
    if (i + 1 == in.size()) {
        uint32_t v = (uint8_t)in[i] << 16;
        out += kB64[v >> 18];
        out += kB64[(v >> 12) & 63];
        out += "==";
    } else if (i + 2 == in.size()) {
        uint32_t v = (uint8_t)in[i] << 16 | (uint8_t)in[i + 1] << 8;
        out += kB64[v >> 18];
        out += kB64[(v >> 12) & 63];
        out += kB64[(v >> 6) & 63];
        out += '=';
    }
    return out;
}

bool unbase64(const std::string& text, std::string& out) {
    out.clear();
    uint32_t v = 0;
    int n = 0, pad = 0;
    for (char c : text) {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
        int d;
        if (c >= 'A' && c <= 'Z') d = c - 'A';
        else if (c >= 'a' && c <= 'z') d = c - 'a' + 26;
        else if (c >= '0' && c <= '9') d = c - '0' + 52;
        else if (c == '+') d = 62;
        else if (c == '/') d = 63;
        else if (c == '=') {
            d = 0;
            pad++;
        } else return false;
        if (pad && c != '=') return false;
        v = v << 6 | (uint32_t)d;
        if (++n == 4) {
            out += (char)(v >> 16);
            if (pad < 2) out += (char)(v >> 8);
            if (pad < 1) out += (char)v;
            v = 0;
            n = 0;
        }
    }
    return n == 0;
}

std::string playtime(int64_t passes) {
    // the fixed clock's 16, 17, 17: n passes are floor(n * 1000 / 60) ms
    const int64_t ms = passes * 1000 / 60;
    char b[40];
    std::snprintf(b, sizeof b, "%lld:%02lld:%02lld.%03lld", (long long)(ms / 3600000), (long long)(ms / 60000 % 60),
                  (long long)(ms / 1000 % 60), (long long)(ms % 1000));
    return b;
}

std::string duration(double seconds) {
    const int64_t ms = (int64_t)(seconds * 1000 + 0.5);
    char b[40];
    std::snprintf(b, sizeof b, "%lld:%02lld:%02lld.%03lld", (long long)(ms / 3600000), (long long)(ms / 60000 % 60),
                  (long long)(ms / 1000 % 60), (long long)(ms % 1000));
    return b;
}

static bool parseDuration(const std::string& t, double& out) {
    int h = 0, m = 0, s = 0, ms = 0;
    if (std::sscanf(t.c_str(), "%d:%d:%d.%d", &h, &m, &s, &ms) < 3) return false;
    out = h * 3600.0 + m * 60.0 + s + ms / 1000.0;
    return true;
}

void mergeMoves(std::vector<HostEvent>& ev, bool movesMerge) {
    if (!movesMerge) return;
    std::vector<HostEvent> out;
    for (auto& e : ev) {
        if (e.kind == HostEvent::Move && !out.empty() && out.back().kind == HostEvent::Move) out.back() = e;
        else out.push_back(e);
    }
    ev = std::move(out);
}

static const char* buttonWord(int b, bool down, bool touch) {
    static const char* const w[2][3][2] = {{{"up", "down"}, {"rup", "rdown"}, {"mup", "mdown"}},
                                           {{"tup", "tdown"}, {"trup", "trdown"}, {"tmup", "tmdown"}}};
    if (b < 0 || b > 2) return nullptr;
    return w[touch][b][down];
}

std::string eventsText(const std::vector<HostEvent>& ev) {
    std::string t;
    char b[48];
    for (auto& e : ev) {
        if (!t.empty()) t += ' ';
        switch (e.kind) {
        case HostEvent::Move: std::snprintf(b, sizeof b, "move %d,%d", e.a, e.b); break;
        case HostEvent::Button:
        case HostEvent::Touch:
            if (const char* w = buttonWord(e.a, e.b != 0, e.kind == HostEvent::Touch)) std::snprintf(b, sizeof b, "%s", w);
            else std::snprintf(b, sizeof b, "%s %d %d", e.kind == HostEvent::Touch ? "touch" : "button", e.a, e.b);
            break;
        case HostEvent::Key: std::snprintf(b, sizeof b, "%s %d", e.b ? "key" : "keyup", e.a); break;
        case HostEvent::Repeat: std::snprintf(b, sizeof b, "repeat %d", e.a); break;
        case HostEvent::DblClk: std::snprintf(b, sizeof b, "dbl %d,%d", e.a, e.b); break;
        case HostEvent::Focus: std::snprintf(b, sizeof b, "focus %s", e.a ? "on" : "off"); break;
        case HostEvent::Arrive: std::snprintf(b, sizeof b, "arrive"); break;
        case HostEvent::Locks: std::snprintf(b, sizeof b, "locks %d,%d", e.a, e.b); break;
        case HostEvent::Recentre: std::snprintf(b, sizeof b, "recentre %d,%d", e.a, e.b); break;
        case HostEvent::Relaunch: std::snprintf(b, sizeof b, "relaunch"); break;
        }
        t += b;
    }
    return t;
}

static std::vector<std::string> words(const std::string& s) {
    std::vector<std::string> w;
    std::istringstream in(s);
    for (std::string x; in >> x;) w.push_back(x);
    return w;
}

static bool toInt(const std::string& s, long long& v) {
    if (s.empty()) return false;
    char* end = nullptr;
    v = std::strtoll(s.c_str(), &end, 10);
    return end && *end == 0;
}

static bool toPair(const std::string& s, int& a, int& b) {
    size_t c = s.find(',');
    if (c == std::string::npos) return false;
    long long x, y;
    if (!toInt(s.substr(0, c), x) || !toInt(s.substr(c + 1), y)) return false;
    a = (int)x;
    b = (int)y;
    return true;
}

static bool parseWords(const std::vector<std::string>& w, size_t from, std::vector<HostEvent>& out, std::string& why) {
    for (size_t i = from; i < w.size(); i++) {
        const std::string& k = w[i];
        auto arg = [&](const char* what) -> const std::string* {
            if (i + 1 >= w.size()) {
                why = "'" + k + "' needs " + what;
                return nullptr;
            }
            return &w[++i];
        };
        HostEvent e;
        bool found = false;
        for (int touch = 0; touch < 2 && !found; touch++)
            for (int b = 0; b < 3 && !found; b++)
                for (int d = 0; d < 2 && !found; d++)
                    if (k == buttonWord(b, d, touch)) {
                        e = {touch ? HostEvent::Touch : HostEvent::Button, b, d};
                        found = true;
                    }
        if (found) {
        } else if (k == "move" || k == "dbl" || k == "recentre" || k == "locks") {
            const std::string* a = arg("X,Y");
            if (!a) return false;
            e.kind = k == "move" ? HostEvent::Move : k == "dbl" ? HostEvent::DblClk : k == "recentre" ? HostEvent::Recentre : HostEvent::Locks;
            if (!toPair(*a, e.a, e.b)) return why = "'" + k + "' needs X,Y, not '" + *a + "'", false;
        } else if (k == "key" || k == "keyup" || k == "repeat") {
            const std::string* a = arg("a key code");
            if (!a) return false;
            long long v;
            // (0: a key no code stood for, which the game never got: movies of before have it, it plays as nothing)
            if (!toInt(*a, v) || v < 0 || v > 255) return why = "'" + k + "' needs a key code 0..255, not '" + *a + "'", false;
            e = {k == "repeat" ? HostEvent::Repeat : HostEvent::Key, (int)v, k == "key" ? 1 : 0};
        } else if (k == "focus") {
            const std::string* a = arg("on or off");
            if (!a) return false;
            if (*a != "on" && *a != "off") return why = "'focus' needs on or off, not '" + *a + "'", false;
            e = {HostEvent::Focus, *a == "on" ? 1 : 0, 0};
        } else if (k == "arrive") {
            e = {HostEvent::Arrive, 0, 0};
        } else if (k == "relaunch") {
            e = {HostEvent::Relaunch, 0, 0};
        } else if (k == "button" || k == "touch") {
            const std::string* a = arg("a button");
            if (!a) return false;
            const std::string* d = arg("0 or 1");
            if (!d) return false;
            long long x, y;
            if (!toInt(*a, x) || !toInt(*d, y)) return why = "'" + k + "' needs two numbers", false;
            e = {k == "touch" ? HostEvent::Touch : HostEvent::Button, (int)x, (int)y};
        } else {
            return why = "unknown input '" + k + "'", false;
        }
        out.push_back(e);
    }
    return true;
}

bool parseEvents(const std::string& text, std::vector<HostEvent>& out, std::string& why) {
    return parseWords(words(text), 0, out, why);
}

static bool isComment(const std::string& t) { return (!t.empty() && t[0] == '#') || t.rfind("//", 0) == 0; }

static std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

bool parse(const std::string& text, Movie& m, std::string& why) {
    m = Movie();
    m.format = 0;
    bool body = false, haveEnd = false, haveStateHash = false;
    uint64_t stateHash = 0;
    std::string stateText;
    std::string kfBuild, kfData;
    bool haveKfGroup = false;
    int64_t last = -1;
    // body comments: their anchor is the pass of the next line that has one
    std::vector<std::string> pending;
    std::vector<std::pair<int64_t, std::string>> comments;
    // the lines of the body in the file's order (a hand inserted line may come before a lower pass)
    std::vector<std::pair<int64_t, std::vector<HostEvent>>> lines;
    size_t pos = 0;
    int lineNo = 0;
    auto fail = [&](const std::string& w) {
        why = "line " + std::to_string(lineNo) + ": " + w;
        return false;
    };
    while (pos <= text.size()) {
        size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) nl = text.size();
        std::string raw = text.substr(pos, nl - pos);
        pos = nl + 1;
        lineNo++;
        if (!stateText.empty() && !trim(raw).empty()) return fail("nothing may follow the state: line");
        if (raw.rfind("state:", 0) == 0) {
            stateText = raw.substr(6);
            if (trim(stateText).empty()) return fail("an empty state: line");
            continue;
        }
        const std::string t = trim(raw);
        if (t.empty()) {
            if (nl == text.size()) break;
            continue;
        }
        if (isComment(t)) {
            if (!body) {
                std::string n = t[0] == '#' ? t.substr(1) : t.substr(2);
                if (!n.empty() && n[0] == ' ') n.erase(0, 1);
                m.notes.push_back(n);
            } else pending.push_back(t);
            continue;
        }
        if (!body) {
            if (t == "---") {
                body = true;
                continue;
            }
            const size_t sp = t.find_first_of(" \t");
            const std::string key = t.substr(0, sp);
            const std::string val = sp == std::string::npos ? "" : trim(t.substr(sp));
            long long v = 0;
            auto num = [&](long long lo, long long hi) {
                if (!toInt(val, v) || v < lo || v > hi) return fail("'" + key + "' needs a number, not '" + val + "'");
                return true;
            };
            if (key == "created") m.created = val;
            else if (key == "rerecords") {
                if (!num(0, (long long)9e18)) return false;
                m.rerecords = (uint64_t)v;
            } else if (key == "playtime") {
                // written for the reader: the length is the body's end line
            } else if (key == "recordtime") {
                if (!parseDuration(val, m.recordSeconds)) return fail("'recordtime' needs h:mm:ss.mmm, not '" + val + "'");
            } else if (key == "game") m.game = val;
            else if (key == "build") m.build = val;
            else if (key == "mode") {
                if (val != "strict" && val != "enhanced") return fail("'mode' is strict or enhanced, not '" + val + "'");
                m.strict = val == "strict";
            } else if (key == "start") {
                auto w = words(val);
                if (w.size() == 1 && w[0] == "power-on") m.start = Movie::PowerOn;
                else if (w.size() == 2 && w[0] == "scene") m.start = Movie::Scene, m.scene = w[1];
                else if (w.size() == 1 && w[0] == "state") m.start = Movie::State;
                else return fail("'start' is power-on, scene NAME or state, not '" + val + "'");
            } else if (key == "rand") {
                auto w = words(val);
                if (w.size() == 1 && w[0] == "fixed") m.randMode = 1;
                else if (w.size() == 2 && w[0] == "seed" && toInt(w[1], v) && v >= 0 && v <= 0xffffffffll) m.randMode = 2, m.seed = (uint32_t)v;
                else return fail("'rand' is fixed or seed N, not '" + val + "'");
            } else if (key == "time") {
                if (!num(0, (long long)4e18)) return false;
                m.time = v;
            } else if (key == "user") m.user = val;
            else if (key == "mouse") {
                if (!toPair(val, m.mouseX, m.mouseY)) return fail("'mouse' needs X,Y, not '" + val + "'");
            } else if (key == "tickstep") m.tickstep = val == "default" ? "" : val;
            else if (key == "data") m.data = val;
            else if (key == "prefix") {
                auto w = words(val);
                if (w.size() != 2 || w[1].size() != 16) return fail("'prefix' needs FILE and its fnv64");
                m.prefix = w[0];
                m.prefixHash = std::strtoull(w[1].c_str(), nullptr, 16);
            } else if (key == "state-codec") {
                if (val != "zip base64") return fail("'state-codec' this build knows is 'zip base64', not '" + val + "'");
            } else if (key == "state-fnv64") {
                if (val.size() != 16) return fail("'state-fnv64' needs 16 hex digits");
                stateHash = std::strtoull(val.c_str(), nullptr, 16);
                haveStateHash = true;
            } else if (key == "format") {
                if (!num(1, 1 << 30)) return false;
                if (v > kFormat) return fail("format " + val + " is newer than this build's " + std::to_string(kFormat));
                m.format = (int)v;
            } else return fail("unknown header line '" + key + "'");
            continue;
        }
        auto w = words(t);
        // the keyframes (after the end line, before the state): "keyframes build B data D", then "keyframe P HASH B64"
        if (haveEnd && w[0] == "keyframes") {
            // (the build and the data are words each: "1.0.0 c23c5f1a", "index 60b2d3114facb2c9")
            size_t d = 0;
            for (size_t i = 3; i < w.size() && !d; i++)
                if (w[i] == "data") d = i;
            if (w.size() < 5 || w[1] != "build" || !d || d + 1 >= w.size()) return fail("'keyframes' needs build B... data D...");
            kfBuild.clear();
            kfData.clear();
            for (size_t i = 2; i < d; i++) kfBuild += (kfBuild.empty() ? "" : " ") + w[i];
            for (size_t i = d + 1; i < w.size(); i++) kfData += (kfData.empty() ? "" : " ") + w[i];
            if (kfData == "-") kfData.clear();
            haveKfGroup = true;
            continue;
        }
        if (haveEnd && w[0] == "keyframe") {
            long long kp = -1;
            if (!haveKfGroup) return fail("a keyframe before its 'keyframes' line");
            if (w.size() != 4 || !toInt(w[1], kp) || kp <= 0 || w[2].size() != 16) return fail("'keyframe' needs PASS HASH BASE64");
            Keyframe k;
            k.pass = kp;
            k.hash = std::strtoull(w[2].c_str(), nullptr, 16);
            k.build = kfBuild;
            k.data = kfData;
            if (!unbase64(w[3], k.blob)) return fail("the keyframe of pass " + w[1] + " is no base64");
            if (!m.keyframes.empty() && m.keyframes.back().pass >= kp) return fail("the keyframes go in the order of their passes");
            m.keyframes.push_back(std::move(k));
            continue;
        }
        if (w[0] == "end") {
            long long n = -1;
            if (w.size() != 2 || !toInt(w[1], n) || n < 0) return fail("'end' needs the movie's length in passes");
            m.length = n;
            haveEnd = true;
            for (auto& c : pending) comments.push_back({m.length, c});
            pending.clear();
            continue;
        }
        if (haveEnd) return fail("input after the end line");
        long long p;
        if (!toInt(w[0], p) || p < 0) return fail("a body line starts with its pass number, not '" + w[0] + "'");
        std::vector<HostEvent> ev;
        std::string w2;
        if (!parseWords(w, 1, ev, w2)) return fail(w2);
        for (auto& c : pending) comments.push_back({p, c});
        pending.clear();
        lines.push_back({p, std::move(ev)});
        last = std::max(last, (int64_t)p);
    }
    if (!body) return why = "no '---' line: this is not a tas movie", false;
    if (m.format == 0) return why = "the header has no format line", false;
    if (m.game.empty()) return why = "the header has no game line", false;
    // comments after everything: before the end
    if (!haveEnd) m.length = last + 1;
    for (auto& c : pending) comments.push_back({m.length, c});
    if (!m.keyframes.empty() && m.keyframes.back().pass > m.length)
        return why = "a keyframe of pass " + std::to_string(m.keyframes.back().pass) + " lies past the end (" + std::to_string(m.length) + ")", false;
    if (last >= m.length) return why = "a line of pass " + std::to_string(last) + " lies past the end (" + std::to_string(m.length) + ")", false;
    std::stable_sort(lines.begin(), lines.end(), [](auto& a, auto& b) { return a.first < b.first; });
    for (auto& [p, ev] : lines) {
        auto& slot = m.passes[p];
        slot.insert(slot.end(), ev.begin(), ev.end());
    }
    for (auto it = m.passes.begin(); it != m.passes.end();) it = it->second.empty() ? m.passes.erase(it) : std::next(it);
    std::stable_sort(comments.begin(), comments.end(), [](auto& a, auto& b) { return a.first < b.first; });
    m.comments = std::move(comments);
    if (m.start == Movie::State) {
        if (stateText.empty()) return why = "start state, but no state: line at the bottom", false;
        if (!unbase64(stateText, m.state)) return why = "the state: line is no base64", false;
        if (!haveStateHash) return why = "the header has no state-fnv64 for the state", false;
        if (fnv64(m.state) != stateHash)
            return why = "the embedded state is damaged: fnv64 " + hex64(fnv64(m.state)) + ", the header says " + hex64(stateHash), false;
    } else if (!stateText.empty()) {
        return why = "a state: line, but the start is not 'state'", false;
    }
    return true;
}

std::string write(const Movie& m) {
    std::string t;
    for (auto& n : m.notes) t += n.empty() ? "#\n" : "# " + n + "\n";
    t += "created " + m.created + "\n";
    t += "rerecords " + std::to_string(m.rerecords) + "\n";
    t += "playtime " + std::to_string(m.length) + " passes " + playtime(m.length) + "\n";
    t += "recordtime " + duration(m.recordSeconds) + "\n";
    t += "game " + m.game + "\n";
    t += "build " + m.build + "\n";
    t += std::string("mode ") + (m.strict ? "strict" : "enhanced") + "\n";
    t += std::string("start ") + (m.start == Movie::PowerOn ? "power-on" : m.start == Movie::Scene ? "scene " + m.scene : "state") + "\n";
    t += m.randMode == 2 ? "rand seed " + std::to_string(m.seed) + "\n" : "rand fixed\n";
    t += "time " + std::to_string(m.time) + "\n";
    t += "user " + m.user + "\n";
    t += "mouse " + std::to_string(m.mouseX) + "," + std::to_string(m.mouseY) + "\n";
    t += "tickstep " + (m.tickstep.empty() ? std::string("default") : m.tickstep) + "\n";
    if (!m.data.empty()) t += "data " + m.data + "\n";
    if (!m.prefix.empty()) t += "prefix " + m.prefix + " " + hex64(m.prefixHash) + "\n";
    if (m.start == Movie::State) {
        t += "state-codec zip base64\n";
        t += "state-fnv64 " + hex64(fnv64(m.state)) + "\n";
    }
    t += "format " + std::to_string(m.keyframes.empty() ? 1 : kFormat) + "\n";
    t += "---\n";
    size_t c = 0;
    for (auto& [p, ev] : m.passes) {
        while (c < m.comments.size() && m.comments[c].first <= p) t += m.comments[c++].second + "\n";
        t += std::to_string(p) + " " + eventsText(ev) + "\n";
    }
    while (c < m.comments.size()) t += m.comments[c++].second + "\n";
    t += "end " + std::to_string(m.length) + "\n";
    // the keyframes: a "keyframes" line for each run of one build and data, then theirs
    for (size_t i = 0; i < m.keyframes.size(); i++) {
        const Keyframe& k = m.keyframes[i];
        if (i == 0 || k.build != m.keyframes[i - 1].build || k.data != m.keyframes[i - 1].data)
            t += "keyframes build " + k.build + " data " + (k.data.empty() ? std::string("-") : k.data) + "\n";
        t += "keyframe " + std::to_string(k.pass) + " " + hex64(k.hash) + " " + base64(k.blob) + "\n";
    }
    if (m.start == Movie::State) t += "state:" + base64(m.state) + "\n";
    return t;
}

void truncate(Movie& m, int64_t pass) {
    if (pass < 0) pass = 0;
    m.passes.erase(m.passes.lower_bound(pass), m.passes.end());
    m.comments.erase(std::remove_if(m.comments.begin(), m.comments.end(), [&](auto& c) { return c.first >= pass; }), m.comments.end());
    // (a keyframe at the cut is the state before its pass: still this movie's)
    m.keyframes.erase(std::remove_if(m.keyframes.begin(), m.keyframes.end(), [&](auto& k) { return k.pass > pass; }), m.keyframes.end());
    m.length = pass;
}

bool exportEvents(const Movie& m, int64_t offset, std::string& out, std::string& why) {
    out.clear();
    for (auto& [p, ev] : m.passes) {
        const std::string f = std::to_string(p + offset) + ":";
        for (auto& e : ev) {
            std::string one;
            if (e.kind == HostEvent::Move) one = "move:" + std::to_string(e.a) + "," + std::to_string(e.b);
            else if ((e.kind == HostEvent::Button || e.kind == HostEvent::Touch) && e.a == 0) one = e.b ? "down" : "up";
            else if (e.kind == HostEvent::Key) one = (e.b ? "key:" : "keyup:") + std::to_string(e.a);
            else if (e.kind == HostEvent::DblClk) one = "dblclk";
            else {
                why = "pass " + std::to_string(p) + ": '" + eventsText({e}) + "' has no --events form";
                return false;
            }
            if (!out.empty()) out += ';';
            out += f + one;
        }
    }
    return true;
}

}
