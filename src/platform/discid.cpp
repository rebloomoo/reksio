// game and engine identification (discid.h)
#include "platform/discid.h"

#include "formats/textcoder.h"
#include "platform/games.h"
#include "platform/hostpath.h"
#include "platform/isofs.h"

#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <set>

namespace bloomoo::platform::discid {

namespace fs = std::filesystem;

namespace {

std::string lower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
    return s;
}
std::string upper(std::string s) {
    for (char& c : s)
        if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    return s;
}
uint16_t le16(const std::string& b, size_t o) { return (uint16_t)((uint8_t)b[o] | (uint8_t)b[o + 1] << 8); }
uint32_t le32(const std::string& b, size_t o) {
    return (uint32_t)(uint8_t)b[o] | (uint32_t)(uint8_t)b[o + 1] << 8 | (uint32_t)(uint8_t)b[o + 2] << 16 |
           (uint32_t)(uint8_t)b[o + 3] << 24;
}
std::string trim(std::string s) {
    size_t a = s.find_first_not_of(" \t\r");
    if (a == std::string::npos) return std::string();
    size_t b = s.find_last_not_of(" \t\r");
    return s.substr(a, b - a + 1);
}
std::string baseName(const std::string& p) {
    size_t s = p.rfind('/');
    return s == std::string::npos ? p : p.substr(s + 1);
}
std::string dirOf(const std::string& p) {
    size_t s = p.rfind('/');
    return s == std::string::npos ? std::string() : p.substr(0, s);
}

}  // namespace

Tree ofFolder(const std::string& dir) {
    Tree t;
    std::error_code ec;
    const fs::path top = hostFsPath(dir);
    for (auto it = fs::recursive_directory_iterator(top, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
        if (it->is_regular_file(ec)) {
            t.files.push_back(hostPathGeneric(fs::relative(it->path(), top, ec)));
            t.sizes.push_back((uint64_t)it->file_size(ec));
        }
    t.read = [dir](const std::string& f) -> std::optional<std::string> {
        std::FILE* fp = openHostFile(dir + "/" + f, "rb");
        if (!fp) return std::nullopt;
        std::string out;
        char buf[65536];
        size_t n;
        while ((n = std::fread(buf, 1, sizeof buf, fp)) > 0) out.append(buf, n);
        std::fclose(fp);
        return out;
    };
    t.open = [dir](const std::string& f) {
        std::string why;
        return iso::openFile(dir + "/" + f, why);
    };
    return t;
}

Tree ofImage(iso::Image& img) {
    Tree t;
    for (const iso::Entry& e : img.entries())
        if (!e.dir) t.files.push_back(e.path), t.sizes.push_back(e.size);
    t.read = [&img](const std::string& f) -> std::optional<std::string> {
        const iso::Entry* e = img.find(f);
        std::vector<uint8_t> b;
        if (!e || !img.readAll(*e, b)) return std::nullopt;
        return std::string(b.begin(), b.end());
    };
    t.open = [&img](const std::string& f) -> std::unique_ptr<iso::Source> {
        const iso::Entry* e = img.find(f);
        return e ? iso::sub(img, *e) : nullptr;
    };
    return t;
}

std::optional<Build> buildOf(const std::string& dll, const std::string& b) {
    if (b.size() < 0x40 || b[0] != 'M' || b[1] != 'Z') return std::nullopt;
    const uint32_t pe = le32(b, 0x3c);
    if (pe > b.size() - 24 || std::memcmp(b.data() + pe, "PE\0\0", 4) != 0) return std::nullopt;
    Build r;
    r.dll = dll;
    const uint16_t sections = le16(b, pe + 6);
    r.stamp = le32(b, pe + 8);
    const uint16_t optSize = le16(b, pe + 20);
    const size_t opt = pe + 24;
    // pe32 only: these engines are 32 bit
    if (opt + 104 > b.size() || le16(b, opt) != 0x10b) return std::nullopt;
    const uint32_t expRva = le32(b, opt + 96);
    struct Sec { uint32_t va, vs, raw, off; };
    std::vector<Sec> secs;
    for (int i = 0; i < sections; i++) {
        const size_t s = opt + optSize + 40 * (size_t)i;
        if (s + 40 > b.size()) return std::nullopt;
        secs.push_back({le32(b, s + 12), le32(b, s + 8), le32(b, s + 16), le32(b, s + 20)});
    }
    auto off = [&](uint32_t rva) -> int64_t {
        for (const Sec& s : secs)
            if (rva >= s.va && rva < s.va + std::max(s.vs, s.raw)) return (int64_t)rva - s.va + s.off;
        return -1;
    };
    std::vector<std::string> names;
    if (expRva) {
        const int64_t e = off(expRva);
        if (e < 0 || (size_t)e + 40 > b.size()) return std::nullopt;
        r.functions = le32(b, (size_t)e + 20);
        r.names = le32(b, (size_t)e + 24);
        const int64_t an = off(le32(b, (size_t)e + 32));
        if (r.names && (an < 0 || (size_t)an + 4ull * r.names > b.size())) return std::nullopt;
        for (uint32_t i = 0; i < r.names; i++) {
            const int64_t o = off(le32(b, (size_t)an + 4 * i));
            if (o < 0 || (size_t)o >= b.size()) return std::nullopt;
            const size_t z = b.find('\0', (size_t)o);
            if (z == std::string::npos) return std::nullopt;
            names.push_back(b.substr((size_t)o, z - (size_t)o));
        }
    }
    std::sort(names.begin(), names.end());
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < names.size(); i++) {
        if (i) h = (h ^ (uint8_t)'\n') * 1099511628211ull;
        for (unsigned char c : names[i]) h = (h ^ c) * 1099511628211ull;
    }
    r.nameSet = names.empty() ? 0 : h;
    return r;
}

std::string buildText(const Build& b) {
    std::string n = b.dll;
    size_t dot = n.rfind('.');
    if (dot != std::string::npos) n.resize(dot);
    const std::time_t t = (std::time_t)b.stamp;
    std::tm tm{};
#if defined(_WIN32)
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    char d[16];
    std::strftime(d, sizeof d, "%Y-%m-%d", &tm);
    return upper(n) + " " + d;
}

Result identify(const Tree& t) {
    Result r;
    // the application's definition nearest the top
    std::string def;
    for (const std::string& f : t.files) {
        const std::string l = lower(f);
        if (l == "dane/application.def" || (l.size() > 21 && l.compare(l.size() - 21, 21, "/dane/application.def") == 0))
            if (def.empty() || f.size() < def.size()) def = f;
    }
    std::set<std::string> scenes;
    if (!def.empty()) {
        const std::string dane = dirOf(def);
        r.root = dirOf(dane);
        if (auto d = t.read(def)) {
            for (const std::string& line : formats::readTextLines(*d)) {
                const size_t colon = line.find(':'), eq = line.find('=');
                if (colon == std::string::npos || eq == std::string::npos || eq < colon) continue;
                // risp's definitions have spaces around the '=' ("3NaWraku:type = SCENE")
                const std::string name = trim(line.substr(0, colon));
                const std::string field = upper(trim(line.substr(colon + 1, eq - colon - 1)));
                const std::string value = upper(trim(line.substr(eq + 1)));
                if (field != "TYPE") continue;
                if (value == "SCENE") scenes.insert(upper(name));
                if (value == "APPLICATION" && r.app.empty()) r.app = name;
            }
        }
    }
    r.scenes.assign(scenes.begin(), scenes.end());
    // the data release: what lies under dane/ by name and size
    if (!def.empty() && t.sizes.size() == t.files.size()) {
        const std::string dane = lower(dirOf(def)) + "/";
        const size_t cut = r.root.empty() ? 0 : r.root.size() + 1;
        std::vector<std::string> lines;
        for (size_t i = 0; i < t.files.size(); i++) {
            const std::string l = lower(t.files[i]), name = baseName(l);
            // a copy's own litter is no data: finder's .DS_Store and ._ files, windows' thumbs.db and desktop.ini
            if (name.empty() || name[0] == '.' || name == "thumbs.db" || name == "desktop.ini") continue;
            if (l.compare(0, dane.size(), dane) == 0) lines.push_back(l.substr(cut) + "\t" + std::to_string(t.sizes[i]));
        }
        std::sort(lines.begin(), lines.end());
        uint64_t h = 1469598103934665603ull;
        for (const std::string& s : lines) {
            for (unsigned char c : s) h = (h ^ c) * 1099511628211ull;
            h = (h ^ (uint8_t)'\n') * 1099511628211ull;
        }
        r.dataPrint = lines.empty() ? 0 : h;
    }
    // the nearest port by its scenes
    const PortRow* best = nullptr;
    for (const PortRow& p : ports()) {
        std::set<std::string> theirs(p.scenes.begin(), p.scenes.end());
        size_t both = 0;
        for (const std::string& s : scenes) both += theirs.count(s);
        const size_t any = scenes.size() + theirs.size() - both;
        const double j = any ? (double)both / (double)any : 0;
        if (j > r.score) {
            r.next = r.score;
            r.score = j;
            best = &p;
        } else if (j > r.next) {
            r.next = j;
        }
    }
    // at least 0.8: that game (every disc of ours scores 0.98 or 1, the nearest other 0.12); up to 0.3 none
    if (best && r.score > 0.3) r.nearest = best->game;
    if (best && r.score >= 0.8) r.game = best->game;
    // the engine: a dll of the engines' names in the game's folder (any folder when there is no definition)
    auto engineDll = [](const std::string& name) {
        const std::string l = lower(name);
        return l == "bloomoodll.dll" || (l.rfind("piklib", 0) == 0 && l.size() > 10 && l.compare(l.size() - 4, 4, ".dll") == 0) ||
               l == "dpiklib.dll";
    };
    std::string dll;
    for (const std::string& f : t.files) {
        if (!engineDll(baseName(f))) continue;
        if (!def.empty() && dirOf(f) != r.root) continue;
        if (dll.empty() || f.size() < dll.size()) dll = f;
    }
    if (!dll.empty())
        if (auto d = t.read(dll)) r.build = buildOf(baseName(dll), *d);
    if (!r.build) {
        for (const std::string& f : t.files) {
            const std::string l = lower(baseName(f));
            if (l == "pigames.exe") r.engine = "PULSAR (" + baseName(f) + ")";
            else if (r.engine.empty() && l.size() > 4 && l.compare(l.size() - 4, 4, ".msi") == 0) r.engine = "msi (" + baseName(f) + ")";
        }
    }
    if (best && r.build)
        r.portBuild = r.build->stamp == best->stamp && r.build->functions == best->functions && r.build->nameSet == best->nameSet;
    // ann files, loose, then in the cabinets (listed in place, nothing unpacked)
    auto isAnn = [](const std::string& f) {
        const std::string l = lower(f);
        return l.size() > 4 && l.compare(l.size() - 4, 4, ".ann") == 0;
    };
    for (const std::string& f : t.files)
        if (isAnn(f)) r.anns++;
    if (!r.anns && t.open) {
        for (const std::string& f : t.files) {
            const std::string l = lower(f);
            if (l.size() < 4 || l.compare(l.size() - 4, 4, ".cab") != 0) continue;
            iso::Cab cab;
            std::string why;
            if (!cab.open(t.open(f), why)) continue;
            for (const iso::Cab::File& c : cab.files())
                if (isAnn(c.name)) r.cabAnns++;
        }
        r.anns = r.cabAnns;
    }
    r.verdict = r.anns ? Verdict::Pick : Verdict::Unsupported;
    if (r.anns) r.best = bestPort(r);
    return r;
}

std::string bestPort(const Result& r) {
    // the engine dll's family always decides, the game the scenes name only shows: piklib 6x and
    // older (41, 60, dpiklib 2.0) risp, 7x riu, 8 ric; bloomoo the one of rikn / rikwa / riwc whose dll was linked
    // nearest in time. no engine dll: the port the scenes are near, if any
    if (!r.build) return r.nearest;
    const std::string l = lower(r.build->dll);
    if (l.rfind("dpiklib", 0) == 0) return "risp";
    if (l.rfind("piklib", 0) == 0) {
        const char d = l.size() > 6 ? l[6] : 0;
        return d == '8' ? "ric" : d == '7' ? "riu" : "risp";
    }
    if (l != "bloomoodll.dll") return "";
    const PortRow* pick = nullptr;
    int64_t far = 0;
    for (const PortRow& p : ports()) {
        if (lower(p.dll) != "bloomoodll.dll") continue;
        const int64_t d = std::llabs((int64_t)p.stamp - (int64_t)r.build->stamp);
        if (!pick || d < far) pick = &p, far = d;
    }
    return pick ? pick->game : "";
}

std::string saveTag(const Result& r, const std::string& port) {
    if (discSaves == DiscSaves::ShareExact && r.portBuild && r.game == port)
        for (const PortRow& p : ports())
            if (port == p.game && r.dataPrint && (r.dataPrint == p.dataPrint || r.dataPrint == p.dataPrintOriginal)) return "";
    char t[40];
    std::snprintf(t, sizeof t, "%08x-%016llx", r.build ? r.build->stamp : 0u, (unsigned long long)r.dataPrint);
    return t;
}

std::vector<const iso::Entry*> keptFiles(const iso::Image& img, const Result& r) {
    const std::string top = r.root.empty() ? std::string() : lower(r.root) + "/";
    auto ext = [](const std::string& l) {
        const size_t d = l.rfind('.');
        return d == std::string::npos ? std::string() : l.substr(d);
    };
    // the folders below the game's with an installer's or another game's program in them
    std::set<std::string> left;
    for (const iso::Entry& e : img.entries()) {
        const std::string l = lower(e.path);
        if (e.dir || l.compare(0, top.size(), top) != 0) continue;
        const std::string rest = l.substr(top.size());
        const size_t s = rest.find('/');
        const std::string x = ext(rest);
        if (s != std::string::npos && (x == ".exe" || x == ".msi" || x == ".cab")) left.insert(rest.substr(0, s));
    }
    // the game's own folders whatever they hold (ric 1.0's dane/game/przygoda/arcade/dtagen.exe)
    left.erase("dane");
    left.erase("common");
    std::set<std::string> exes;
    for (const Game& g : allGames()) exes.insert(lower(g.exe));
    std::vector<const iso::Entry*> out;
    for (const iso::Entry& e : img.entries()) {
        const std::string l = lower(e.path);
        if (e.dir || l.compare(0, top.size(), top) != 0) continue;
        const std::string rest = l.substr(top.size());
        const size_t s = rest.find('/');
        if (s != std::string::npos) {
            if (left.count(rest.substr(0, s))) continue;
        } else {
            const std::string x = ext(rest);
            if (x == ".cab" || x == ".msi" || (x == ".exe" && !exes.count(rest))) continue;
        }
        out.push_back(&e);
    }
    return out;
}

std::string keptKey(const Result& r) {
    char t[40];
    std::snprintf(t, sizeof t, "%08x-%016llx", r.build ? r.build->stamp : 0u, (unsigned long long)r.dataPrint);
    return t;
}

std::string keptLabel(const Result& r) {
    const Game* g = r.nearest.empty() ? nullptr : findGame(r.nearest);
    std::string name = g ? g->title : r.app.empty() ? std::string("disc") : r.app;
    if (r.build) {
        const std::string b = buildText(*r.build);
        name += b.substr(b.rfind(' '));
    }
    return name;
}

std::vector<EngineRow> engineRows() {
    static const struct { const char* game; const char* name; } kNames[] = {
        {"risp", "RiSP"}, {"riu", "RiU"}, {"ric", "RiC"}, {"riwc", "RiWC"}, {"rikn", "RiKN"}, {"rikwa", "RiKwA"}};
    // oldest first, by the engine dll's link time
    std::vector<const PortRow*> list;
    for (const PortRow& p : ports()) list.push_back(&p);
    std::stable_sort(list.begin(), list.end(), [](const PortRow* a, const PortRow* b) { return a->stamp < b->stamp; });
    std::vector<EngineRow> out;
    for (const PortRow* p : list) {
        std::string name = p->game;
        for (auto& k : kNames)
            if (name == k.game) name = k.name;
        const std::string l = lower(p->dll);
        std::string engine;
        if (l == "bloomoodll.dll") {
            Build b;
            b.dll = "x";
            b.stamp = p->stamp;
            engine = "BlooMoo" + buildText(b).substr(1);  // "X 2004-10-27" -> "BlooMoo 2004-10-27"
        } else {
            // piklib61 -> 6.1, piklib8 -> 8
            std::string digits;
            for (size_t i = 6; i < l.size() && l[i] >= '0' && l[i] <= '9'; i++) digits += l[i];
            engine = "PIKLib " + (digits.size() == 2 ? digits.substr(0, 1) + "." + digits.substr(1) : digits);
        }
        out.push_back({p->game, engine + " (" + name + ")", p->stamp});
    }
    return out;
}

const std::vector<PortRow>& ports() {
    static const std::vector<PortRow> rows = {
#include "platform/discid_table.inc"
    };
    return rows;
}

}  // namespace bloomoo::platform::discid
