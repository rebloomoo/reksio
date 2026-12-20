// assetpack: copies game data into the runtime layout, wav -> ogg opus, the script texts decoded
// into <game>_cnv.bin, writes index.txt. --game names the row of games.tsv: its files go under its
// data folder of --dst, and what an earlier game already has there is stored only once
#include "formats/ann.h"
#include "formats/bundle.h"
#include "formats/cnvpack.h"
#include "formats/cursor.h"
#include "formats/image.h"
#include "formats/png.h"
#include "formats/reach.h"
#include "formats/refs.h"
#include "engine/game.h"
#include "formats/textcoder.h"
#include "audio/opusdec.h"
#include "formats/wavsnd.h"
#include "audio/pcm.h"
#include "script/cnv.h"
#include "tools/assetpack/audioeval.h"
#include "tools/assetpack/ogg.h"
#include "tools/assetpack/recode.h"
#include "tools/assetpack/soundmatch.h"
#include "formats/webpframes.h"
#include "platform/games.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <unistd.h>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using namespace bloomoo::formats;
using bloomoo::platform::Game;

static std::string slurp(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

static bool spit(const fs::path& p, const std::string& d) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    // write next to the target and rename so an interrupted run never leaves half files
    fs::path tmp = p;
    tmp += ".part";
    {
        std::ofstream f(tmp, std::ios::binary);
        if (!f) return false;
        f << d;
        if (!f) return false;
    }
    fs::rename(tmp, p, ec);
    return !ec;
}

// assetpack --dump file.img|file.ann outprefix
static int dump(const std::string& in, const std::string& out) {
    auto d = slurp(in);
    if (auto img = loadImg(d)) {
        spit(out + ".png", encodePng(img->bmp.w, img->bmp.h, toRgba(img->bmp.px, img->bmp.alpha)));
        std::printf("img %dx%d at %d,%d comp %d\n", img->bmp.w, img->bmp.h, img->x, img->y, img->packed.compression);
        return 0;
    }
    if (auto a = loadAnn(d)) {
        auto all = decodeAnnImages(*a);
        for (size_t i = 0; i < a->images.size(); i++) {
            auto& b = all[i];
            spit(out + "_" + std::to_string(i) + ".png", encodePng(b.w, b.h, toRgba(b.px, b.alpha)));
        }
        for (auto& e : a->events) std::printf("event %s frames %zu\n", e.name.c_str(), e.frames.size());
        return 0;
    }
    std::fprintf(stderr, "unknown file\n");
    return 1;
}

static std::string lowerExt(const fs::path& p) {
    std::string e = p.extension().string();
    for (char& c : e) c = (char)std::tolower((unsigned char)c);
    return e;
}

// windows side of the original install, not game data
static bool skipped(const fs::path& rel) {
    std::string first = rel.begin()->string();
    for (char& c : first) c = (char)std::tolower((unsigned char)c);
    if (first == "shaders") return true;
    // riu's directX/ and risp's DirectX/, the installer's DirectX redistributable (dxsetup.exe, its dlls and cabs):
    // no script, def or class names it, neither engine dll nor exe has a string of it, and no run opens it
    // (BLOOMOO_FILELOG on the game folders, riu and risp to their first scenes)
    if (first == "directx") return true;
    std::string e = lowerExt(rel);
    static const std::set<std::string> drop = {".exe", ".dll", ".zip", ".sh", ".glsl"};
    if (drop.count(e)) return true;
    std::string n = rel.filename().string();
    // os leftovers (finder, windows explorer, macos resource forks on foreign disks)
    std::string ln = n;
    for (char& c : ln) c = (char)std::tolower((unsigned char)c);
    if (n == ".DS_Store" || n.rfind("._", 0) == 0 || ln == "thumbs.db" || ln == "desktop.ini" || ln == "ddraw.ini" ||
        ln == "licencja.txt")
        return true;
    // rikn's bdusa and wykopaliska levdef.fld: no script, def, seq, the engine or the dll names them or builds the
    // name, and no run of any scene opens them (BLOOMOO_FILELOG over every scene of both games)
    if (ln == "levdef.fld") return true;
    // rikwa's rtype/bazy/struktura_bazy.txt, notes on the base files' layout, and the display wrapper's
    // shaders/readme.txt: named and opened by nothing, the same check
    if (ln == "struktura_bazy.txt" || ln == "readme.txt") return true;
    return false;
}

struct Job {
    fs::path src;
    std::string logical, stored;
    bool convert = false;
    std::string hash;
    // its own stored path (stored may name another path's identical copy instead)
    std::string home;
    const std::string& own() const { return home; }
    bool rebuilt = false;
    // the same sound as an earlier game's (matchSoundsOf): its stored file, hash and path there
    std::string shareStored, shareHash, shareLogical;
};

static std::string lowerStr(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    for (char& c : s)
        if (c == '\\') c = '/';
    return s;
}

static std::vector<std::string> prefixFiles(const std::string& text, const std::set<std::string>& files,
                                            const std::vector<std::string>& dirs, bool withPrefixes);

// the world files the sekai games name (WPATH:FILENAME=TEMPLATE.SEK, a level's .SCN), which formats::textFileRefs
// leaves to the engine: names with these extensions, as written
static std::vector<std::string> worldRefs(const std::string& text) {
    static const char* const exts[] = {".sek", ".scn", ".evt", ".edt"};
    std::vector<std::string> out;
    std::string low = lowerStr(text);
    for (const char* e : exts) {
        size_t n = std::strlen(e);
        for (size_t at = low.find(e); at != std::string::npos; at = low.find(e, at + n)) {
            if (at + n < low.size() && (std::isalnum((unsigned char)low[at + n]) || low[at + n] == '_')) continue;
            size_t a = at;
            while (a > 0 && (std::isalnum((unsigned char)low[a - 1]) || low[a - 1] == '_' || low[a - 1] == '\\' || low[a - 1] == '$'))
                a--;
            if (a < at) out.push_back(text.substr(a, at + n - a));
        }
    }
    return out;
}

// a name written without extension: whatever file of that name exists in the scene folders,
// the wavs folder or the root
static void bareNames(const std::string& word, const std::set<std::string>& files, const std::vector<std::string>& dirs,
                      std::vector<std::string>& out) {
    static const char* const exts[] = {".ann", ".img", ".wav", ".arr", ".dta"};
    std::vector<std::string> where = dirs;
    where.push_back("wavs");
    where.push_back("");
    for (auto& d : where)
        for (const char* e : exts) {
            std::string f = (d.empty() ? "" : d + "/") + word + e;
            if (files.count(f)) out.push_back(f);
        }
}

// what a scene's scripts name, closed over classes, sequences and animation sounds: the files
// the web build fetches before the scene starts (the runtime does the same scan as a check).
// `prefixes` false leaves out the names built at run time from a quoted prefix and what only they
// lead to: what loading the scene reads, without what its scripts pick later
static std::vector<std::string> sceneFiles(const fs::path& src, const std::set<std::string>& files,
                                           const std::string& cnv, const std::vector<std::string>& dirs,
                                           bool prefixes = true) {
    auto exists = [&](const std::string& f) { return files.count(f) > 0; };
    std::vector<std::string> out;
    std::set<std::string> seen;
    auto add = [&](const std::vector<std::string>& ps) {
        for (auto& f : ps)
            if (seen.insert(f).second) out.push_back(f);
    };
    if (!exists(cnv)) return out;
    add({cnv});
    for (size_t i = 0; i < out.size(); i++) {
        std::string f = out[i];
        std::string ext = f.substr(f.rfind('.') + 1);
        std::string data = slurp((src / f).string());
        if (ext == "cnv" || ext == "class" || ext == "seq") {
            for (const std::string& line : readTextLines(data))
                if (line.rfind("OBJECT=", 0) == 0) {
                    std::vector<std::string> named;
                    bareNames(lowerStr(line.substr(7)), files, {"wavs"}, named);
                    add(named);
                }
            std::vector<std::string> d2 = dirs;
            d2.push_back(f.substr(0, f.rfind('/')));
            // a cnv loaded by CNVLOADER keeps its files in the folder named after it
            d2.push_back(f.substr(0, f.rfind('.')));
            add(resolveRefs(textFileRefs(data), d2, exists));
            {
                std::string text;
                for (auto& l : readTextLines(data)) text += l + '\n';
                add(resolveRefs(worldRefs(text), d2, exists));
            }
            d2.push_back("wavs");
            add(prefixFiles(data, files, d2, prefixes));
        } else if (ext == "ann") {
            add(resolveRefs(annSoundRefs(data), {"wavs"}, exists));
        }
    }
    return out;
}

// names the scripts build at run time from a quoted prefix ("KRET_E"+n, "BKG"+n): every file of
// that folder whose name starts with the prefix. `prefixes` false: only the bare names
static std::vector<std::string> prefixFiles(const std::string& text, const std::set<std::string>& files,
                                            const std::vector<std::string>& dirs, bool withPrefixes) {
    std::vector<std::string> out;
    std::set<std::string> prefixes;
    for (const std::string& line : readTextLines(text))
        for (size_t q = line.find('"'); q != std::string::npos; q = line.find('"', q + 1)) {
            size_t e = line.find('"', q + 1);
            if (e == std::string::npos) break;
            size_t a = e + 1;
            while (a < line.size() && line[a] == ' ') a++;
            std::string word = lowerStr(line.substr(q + 1, e - q - 1));
            if (withPrefixes && a < line.size() && line[a] == '+' && e - q - 1 >= 3) prefixes.insert(word);
            // bare names get their extension from the code that uses them: music ("PARYZ"),
            // walker animations (LOADANIM("KRET9_CIEMNY")), paths ("PARYZ\PATHS"), sounds
            if (!word.empty()) bareNames(word, files, dirs, out);
            q = e;
        }
    for (auto& d : dirs)
        for (auto& pre : prefixes) {
            std::string key = d + "/" + pre;
            for (auto it = files.lower_bound(key); it != files.end() && it->compare(0, key.size(), key) == 0; ++it) {
                if (it->find('/', d.size() + 1) != std::string::npos) continue;
                std::string ext = it->substr(it->rfind('.') + 1);
                if (ext == "ann" || ext == "img" || ext == "wav") out.push_back(*it);
            }
        }
    return out;
}

// an ARRAY's file (CMC_Array::load 0x10007270, objects/collections.h): u32 count, then per element a u32 type
// (1 int, 2 string as u32 length and its bytes, 3 bool, 4 double as i32) and its value. its strings, one a line,
// the way a text table's rows read: ric's rooms keep the talks they play there ("NAR_U009", no extension).
// a file that does not read through to its end that way is a text table
static std::vector<std::string> arrStrings(const std::string& data, bool& ok) {
    std::vector<std::string> out;
    ok = false;
    auto u32 = [&](size_t at) {
        return (uint32_t)(unsigned char)data[at] | (uint32_t)(unsigned char)data[at + 1] << 8 |
               (uint32_t)(unsigned char)data[at + 2] << 16 | (uint32_t)(unsigned char)data[at + 3] << 24;
    };
    if (data.size() < 4) return out;
    uint32_t n = u32(0);
    size_t at = 4;
    for (uint32_t i = 0; i < n; i++) {
        if (at + 8 > data.size()) return {};
        uint32_t type = u32(at), v = u32(at + 4);
        at += 8;
        if (type == 2) {
            if (v > data.size() - at) return {};
            out.push_back(data.substr(at, v));
            at += v;
        } else if (type < 1 || type > 4)
            return {};
    }
    ok = at == data.size();
    if (!ok) out.clear();
    return out;
}
// a table's lines: a text table's rows, or an array file's strings
static std::vector<std::string> tableLines(const std::string& f, const std::string& data) {
    if (f.size() > 4 && f.compare(f.size() - 4, 4, ".arr") == 0) {
        bool ok;
        auto s = arrStrings(data, ok);
        if (ok) return s;
    }
    return readTextLines(data);
}

// what a table names: the files of its cells (own folder, wavs; bare names get their extension from the
// folder), in row order, and the sounds the animations among them play on their frames
// `more`: other folders its names are read against first (a room's _def table, read by its room in another folder)
static std::vector<std::string> tableRefs(const fs::path& src, const std::set<std::string>& files, const std::string& f,
                                          const std::vector<std::string>& more = {}) {
    auto exists = [&](const std::string& x) { return files.count(x) > 0; };
    std::string dir = f.substr(0, f.rfind('/'));
    std::vector<std::string> where = more;
    where.push_back(dir);
    std::vector<std::string> list, names;
    for (const std::string& line : tableLines(f, slurp((src / f).string()))) {
        size_t a = 0;
        while (a <= line.size()) {
            size_t b = line.find('|', a);
            std::string cell = line.substr(a, b == std::string::npos ? std::string::npos : b - a);
            while (!cell.empty() && (cell.back() == ' ' || cell.back() == '\r')) cell.pop_back();
            if (cell.find('.') != std::string::npos) names.push_back(cell);
            else if (cell.size() >= 3) {
                std::vector<std::string> named;
                bareNames(lowerStr(cell), files, where, named);
                for (auto& n : named) names.push_back("$" + n);
            }
            if (b == std::string::npos) break;
            a = b + 1;
        }
    }
    where.push_back("wavs");
    for (auto& r : resolveRefs(names, where, exists)) list.push_back(r);
    for (size_t i = 0, n = list.size(); i < n; i++)
        if (list[i].size() > 4 && list[i].compare(list[i].size() - 4, 4, ".ann") == 0)
            for (auto& w : resolveRefs(annSoundRefs(slurp((src / list[i]).string())), {"wavs"}, exists)) list.push_back(w);
    return list;
}

static std::string extOf(const std::string& f) { return f.substr(f.rfind('.') + 1); }
static bool scriptExt(const std::string& f) {
    std::string e = extOf(f);
    return e == "cnv" || e == "class" || e == "seq" || e == "def";
}
static bool tableExt(const std::string& f) {
    std::string e = extOf(f);
    return e == "txt" || e == "dta" || e == "arr";
}

struct ReachEntry {
    std::string type, name, dir, parent;
    std::vector<std::string> list;
};

// --preload-check: no limit on bytes or counts below holds (a later line's 2 mb, four rounds, twelve boards), so the
// lines say everything the scripts can load, however much; never for a manifest that ships. what tells one kind of
// name from another stays (a talk's forty sounds at most: a longer run is a start of other names, rikn's "NEMO_" of
// an animation's events)
static bool gNoCaps = false;

// a talk's sounds named by a quoted start the code adds a number to ("K_UNIWERSYTET_" and 1 .. 7,
// BEHTALKIDLE of ric's arcade): the wavs whose name starts with it, a word that ends in '_' and is
// five characters at least, forty files at most
static void wavPrefixFiles(const std::string& word, const std::set<std::string>& files, std::vector<std::string>& out) {
    if (word.size() < 5 || word.back() != '_' || word.find_first_of("\\/. ") != std::string::npos) return;
    std::string key = "wavs/" + lowerStr(word);
    std::vector<std::string> got;
    for (auto it = files.lower_bound(key); it != files.end() && it->compare(0, key.size(), key) == 0; ++it) {
        if (it->find('/', 5) != std::string::npos || it->size() < 4 || it->compare(it->size() - 4, 4, ".wav") != 0) continue;
        got.push_back(*it);
        if (got.size() > 40) return;
    }
    out.insert(out.end(), got.begin(), got.end());
}

// the numbers a name built at run time can end in ("GORKI0\HILL"+_I_+".ANN" of a loop, "CNVLEVEL"+N+".CNV"):
// tried with every template like the quoted words
static constexpr int kNumberedUpTo = 64;
// the boards a scene's code names fetched ahead with its next scenes, at most
static constexpr size_t kBoardsAhead = 12;
// a folder a template names whole (a value no word gives) for a scene's later files, at most this many packed bytes
static constexpr uintmax_t kTemplateFolder = 2u << 20;

static std::string upperStr(std::string s) {
    for (auto& c : s) c = (char)std::toupper((unsigned char)c);
    return s;
}
// a quoted word that can be a board's name: a plain name, no path or extension, three characters at least
static bool isBoardWord(const std::string& w) {
    if (w.size() < 3) return false;
    for (char c : w)
        if (!std::isalnum((unsigned char)c) && c != '_') return false;
    return true;
}

// the lines the page fetches ahead by (Vfs::sceneEntered), per scene:
//   "rest", scene, files: what its scripts can load later that its own line does not hold: names they build
//     from a quoted start and end around a variable ("$COMMON\HELP\"+NAME+".TXT") with the scene's own quoted
//     words or a cell of a table found that way, and what those tables name in turn
//   "next", scene, scenes: where its scripts can go (formats/reach.h), in the order found
//   "unresolved", scene, lines: each goto target that leads to no scene, said once in the page's log
//   "fnext", scene, cnvs: the boards its own code names that a next scene loads by name (see below)
// the counts go to stdout; ASSETPACK_REACH=1 prints each scene's
static std::string chainLines(const fs::path& src, const std::set<std::string>& files, const std::vector<ReachEntry>& entries);
// `parts`: the tables a scene plays one after the other (chainLines' fnext lines), fetched ahead as boards, and the
// ones keyed by a scene's or a board's name (keyedRows), a row each
static std::string reachLines(const fs::path& src, const std::set<std::string>& files, const bloomoo::script::CnvFile& def,
                              const std::vector<ReachEntry>& entries, const std::map<std::string, size_t>& packed,
                              const std::set<std::string>& parts) {
    auto exists = [&](const std::string& f) { return files.count(f) > 0; };
    ReachIndex idx;
    for (auto& e : def.elements) {
        std::string t = e->type(), n = e->name;
        for (auto& c : n) c = (char)std::toupper((unsigned char)c);
        if (t == "SCENE") idx.scenes.insert(n);
        if (t == "EPISODE" || t == "APPLICATION") idx.runners.insert(n);
        if (t == "EPISODE" && !e->get("STARTWITH").empty()) idx.startWith[n] = e->get("STARTWITH");
    }
    std::map<std::string, std::vector<std::string>> lines;
    for (auto& f : files)
        if (scriptExt(f) || tableExt(f)) {
            lines[f] = tableExt(f) ? tableLines(f, slurp((src / f).string())) : readTextLines(slurp((src / f).string()));
            if (scriptExt(f)) idx.add(f, lines[f]);
        }
    std::map<std::string, size_t> byName;
    for (size_t i = 0; i < entries.size(); i++) byName[entries[i].name] = i;
    auto scriptsOf = [&](size_t i, std::set<std::string>& out) {
        for (auto& f : entries[i].list)
            if (scriptExt(f)) out.insert(f);
    };
    static const bool verbose = std::getenv("ASSETPACK_REACH") != nullptr;
    std::ostringstream m;
    size_t scenes = 0, withNext = 0, targets = 0, unresolved = 0, restFiles = 0, watched = 0, boardLinks = 0;
    // the scenes', episodes' and the application's own cnvs: no board
    std::set<std::string> entryCnvs;
    for (auto& e : entries) entryCnvs.insert(e.dir + "/" + lowerStr(e.name) + ".cnv");
    // the boards by name (formats/reach.h), and every table's cells
    std::map<std::string, std::vector<std::string>> boardPaths;
    for (auto& f : files)
        if (extOf(f) == "cnv" && !entryCnvs.count(f)) {
            std::string base = f.substr(f.rfind('/') + 1);
            base = upperStr(base.substr(0, base.size() - 4));
            idx.boards.insert(base);
            boardPaths[base].push_back(f);
        }
    for (auto& [f, ls] : lines)
        if (tableExt(f))
            for (auto& c : tableCells(ls)) idx.cells.insert(c);
    size_t nofiles = 0, boardTargets = 0;
    // the quoted words of each scene's own scripts: a table of one scene's folder another scene names is a board that
    // scene picks (rikwa's GSAVE^SET("CS_NAME","MIOTLY13") for CUTSCENKI's miotly13.txt), fetched ahead as its board
    std::map<std::string, std::set<std::string>> namedBy;
    for (size_t i = 0; i < entries.size(); i++) {
        if (entries[i].type != "SCENE") continue;
        std::set<std::string> own;
        scriptsOf(i, own);
        for (auto& f : own)
            for (auto& w : quotedWords(lines[f])) namedBy[w].insert(entries[i].name);
    }
    // the boards a scene's __INIT__ loads from a store's key: store, key, the scene's folder (initboard below)
    std::vector<std::tuple<std::string, std::string, std::string>> storeBoards;
    for (size_t i = 0; i < entries.size(); i++) {
        const ReachEntry& e = entries[i];
        if (e.type != "SCENE") continue;
        scenes++;
        std::set<std::string> own, scope;
        scriptsOf(i, own);
        scope = own;
        auto ep = byName.find(e.parent);
        if (ep != byName.end()) scriptsOf(ep->second, scope);
        for (size_t k = 0; k < entries.size(); k++)
            if (entries[k].type == "APPLICATION") scriptsOf(k, scope);
        Reach r = sceneReach(idx, e.name, scope, own);
        // names built at run time: the templates of the whole scope with its words, the episode's and the application's
        // too (a class of the application builds a name from a word of its own: ric's G_AMBIENT, the music of a room)
        std::set<NameTemplate> tmpl;
        for (auto& f : scope) {
            auto t = nameTemplates(lines[f]);
            tmpl.insert(t.begin(), t.end());
        }
        std::set<std::string> words, scopeWords;
        for (auto& f : scope) {
            auto w = quotedWords(lines[f]);
            (own.count(f) ? words : scopeWords).insert(w.begin(), w.end());
        }
        std::set<std::string> have(e.list.begin(), e.list.end()), tried;
        // what the boot brought (the application's and its episode's lines) is no later file of it
        for (size_t k = 0; k < entries.size(); k++)
            if (entries[k].type == "APPLICATION" || (ep != byName.end() && k == ep->second))
                have.insert(entries[k].list.begin(), entries[k].list.end());
        std::vector<std::string> rest;
        std::vector<std::string> dirs = {e.dir};
        if (ep != byName.end()) dirs.push_back(entries[ep->second].dir);
        auto take = [&](const std::string& f) {
            if (have.insert(f).second) rest.push_back(f);
        };
        // the scene's talks: the wavs a quoted start names
        for (auto& w : words) {
            std::vector<std::string> wv;
            wavPrefixFiles(w, files, wv);
            for (auto& f : wv) take(f);
        }
        // the cells of a table found feed the templates again, a few rounds at most; the numbers too. `known` takes
        // the cells found
        auto rounds = [&](std::set<std::string> fresh, std::set<std::string>& known) {
            for (int round = 0; (round < 4 || gNoCaps) && !fresh.empty(); round++) {
                std::vector<std::string> names;
                for (auto& w : fresh)
                    for (auto& t : tmpl) names.push_back(t.pre + w + t.post);
                fresh.clear();
                for (auto& f : resolveRefs(names, dirs, exists)) {
                    if (!tried.insert(f).second) continue;
                    take(f);
                    if (tableExt(f)) {
                        for (auto& r2 : tableRefs(src, files, f)) take(r2);
                        for (auto& c : tableCells(lines[f]))
                            if (known.insert(c).second) fresh.insert(c);
                    }
                    if (extOf(f) == "ann")
                        for (auto& w : resolveRefs(annSoundRefs(slurp((src / f).string())), {"wavs"}, exists)) take(w);
                }
            }
        };
        {
            std::set<std::string> fresh = words;
            for (int k = 0; k < kNumberedUpTo; k++) fresh.insert(std::to_string(k));
            rounds(fresh, words);
        }
        // then the episode's and the application's words, for the templates only: the boards and talks below stay
        // the scene's own words' (and the cells those found)
        {
            std::set<std::string> fresh, known = words;
            for (auto& w : scopeWords)
                if (known.insert(w).second) fresh.insert(w);
            rounds(fresh, known);
        }
        // a template of a folder and an extension around a value no word gives ("ITEMS\"+SITEM|NAME+".ANN": ric's
        // arcade shows the items a save holds): every file of that folder with that extension, while the folder is
        // small (ric's arcade items, 0.5 MB)
        for (auto& t : tmpl) {
            if (t.pre.size() < 2 || (t.pre.back() != '\\' && t.pre.back() != '/') || t.post.size() < 2 || t.post[0] != '.' ||
                t.post.find_first_of("\\/", 1) != std::string::npos)
                continue;
            std::string ext = lowerStr(t.post);
            for (auto& d : dirs) {
                std::string sub = lowerStr(t.pre);
                if (!sub.empty() && sub[0] == '$') continue;
                std::string folder = d + "/" + sub;
                std::vector<std::string> in;
                uintmax_t bytes = 0;
                for (auto it = files.lower_bound(folder); it != files.end() && it->compare(0, folder.size(), folder) == 0; ++it) {
                    if (it->find('/', folder.size()) != std::string::npos || it->size() < ext.size() ||
                        it->compare(it->size() - ext.size(), ext.size(), ext) != 0)
                        continue;
                    auto p = packed.find(*it);
                    std::error_code ec;
                    bytes += p != packed.end() ? p->second : fs::file_size(src / *it, ec);
                    in.push_back(*it);
                }
                if (in.empty() || (bytes > kTemplateFolder && !gNoCaps)) continue;
                for (auto& f : in) take(f);
                break;
            }
        }
        // what the tables of its own folder name, the ones its line holds: a table is read when the code picks it
        // (an array of talks a behaviour plays, a database a click loads), its rows' sounds and pictures right after
        // it; a table's read sends for them (Vfs::sendForRefs), but the first of them is then read on the network
        // (ric's arcade rooms' item arrays: TUBA.ARR and its KRETES_U058.WAV, a click on the tuba)
        // not a board's own table (<room>_def, <room>0: what the board's read brings, the room's pictures), nor a part
        // the scene plays one after the other (rikwa's CUTSCENKI tables, each fetched ahead as a board), nor one keyed
        // by the scenes' and boards' names (riwc's arcade/ambient.dta: the row of the room it is in, which the room's
        // own line has), nor one that names more than a talk's worth
        // and the tables the application's and its episode's lines hold, which a class of theirs reads in any scene
        // (ric's common/hints.dta and trigs.dta, the wizard's talks INVESTIGATION plays: the first one after the
        // table's read waited on the network)
        // its folder is its own when no other scene's lies below it (formats::ownFolder)
        bool ownDir = true;
        for (auto& o : entries)
            if (o.type == "SCENE" && o.dir.size() > e.dir.size() && o.dir.compare(0, e.dir.size() + 1, e.dir + "/") == 0) ownDir = false;
        std::vector<std::string> tables;
        for (auto& f : e.list)
            if (tableExt(f) && f.compare(0, e.dir.size() + 1, e.dir + "/") == 0 && f.find('/', e.dir.size() + 1) == std::string::npos)
                tables.push_back(f);
        for (size_t k = 0; k < entries.size(); k++)
            if (entries[k].type == "APPLICATION" || (ep != byName.end() && k == ep->second))
                for (auto& f : entries[k].list)
                    if (tableExt(f) && f.find('/') != std::string::npos) tables.push_back(f);
        for (auto& f : tables) {
            if (parts.count(f)) continue;
            {
                std::string dir = f.substr(0, f.rfind('/')), name = f.substr(dir.size() + 1, f.rfind('.') - dir.size() - 1), base = name;
                if (base.size() > 4 && base.compare(base.size() - 4, 4, "_def") == 0) base.resize(base.size() - 4);
                else if (base.size() > 1 && base.back() == '0') base.pop_back();
                std::string cnv = dir + "/" + base + ".cnv";
                if (files.count(cnv) && !entryCnvs.count(cnv)) continue;
                auto nb = namedBy.find(upperStr(name));
                if (dir == e.dir && nb != namedBy.end() && (nb->second.size() > 1 || !nb->second.count(e.name))) continue;
            }
            // a talk's worth of what it adds: not what the scene has by now, nor what lies in its own folder, which
            // the page fetches whole (Vfs::sceneFolder; rikwa's CUTSCENKI: labirynty6.txt names 2.3 mb, 0.3 mb of it
            // sounds, the rest the folder's pictures, and its sounds were left to its read)
            auto refs = tableRefs(src, files, f);
            uintmax_t bytes = 0;
            for (auto& r : refs) {
                if (have.count(r) || (ownDir && r.compare(0, e.dir.size() + 1, e.dir + "/") == 0)) continue;
                auto p = packed.find(r);
                std::error_code ec;
                bytes += p != packed.end() ? p->second : fs::file_size(src / r, ec);
            }
            if (bytes > kTemplateFolder && !gNoCaps) continue;
            for (auto& r : refs) take(r);
        }
        // --preload-check: each template that ends like a file, a "template" line: start, end, and 1 when a word, a
        // cell or a number made a file of it here (0 everywhere: a name only a value from outside gives, a save's)
        if (gNoCaps)
            for (auto& t : tmpl) {
                size_t dot = t.post.rfind('.');
                if (dot == std::string::npos || t.post.size() - dot < 3 || t.post.size() - dot > 6 || !isBoardWord(t.post.substr(dot + 1) + "__"))
                    continue;
                std::string pre = lowerStr(t.pre), post = lowerStr(t.post);
                if (!pre.empty() && pre[0] == '$') pre.erase(0, 1);
                bool any = false;
                for (auto& f : have) {
                    if (f.size() <= post.size() || f.compare(f.size() - post.size(), post.size(), post) != 0) continue;
                    // the start at the head of the path or of a folder's name in it, a value between the two
                    std::string headOf = f.substr(0, f.size() - post.size());
                    for (size_t at = headOf.find(pre); at != std::string::npos && !any; at = headOf.find(pre, at + 1))
                        any = (at == 0 || headOf[at - 1] == '/') && at + pre.size() < headOf.size();
                    if (any) break;
                }
                m << "template\t" << e.name << '\t' << t.pre << '\t' << t.post << '\t' << (any ? 1 : 0) << '\n';
            }
        // the whole of it, however much (Vfs::sceneEntered paces it: memory first, the cache for the rest)
        uintmax_t restBytes = 0;
        for (auto& f : rest) {
            auto p = packed.find(f);
            std::error_code ec;
            uintmax_t n = p != packed.end() ? p->second : fs::file_size(src / f, ec);
            if (!ec) restBytes += n;
        }
        if (verbose) std::printf("reach %s: rest %.1f MB\n", e.name.c_str(), (double)restBytes / 1e6);
        if (!rest.empty()) {
            m << "rest\t" << e.name;
            for (auto& f : rest) m << '\t' << f;
            m << '\n';
            restFiles += rest.size();
        }
        // the boards its own code names: a cnv a next scene loads by name at run time (ric's arcade rooms:
        // G_SARCADEOBJECTS^SET("BIALO") here, CNVLOADER^LOAD([G_SARCADEOBJECTS+".CNV"]) there), fetched ahead
        // with the next scenes' start files (what each names comes with it: its "file" line)
        {
            // only the next scenes' folders: the scene's own boards come by what it reads (the board's fnext)
            std::vector<std::string> bdirs;
            for (auto& n : r.next) {
                for (size_t k = 0; k < entries.size(); k++)
                    if (upperStr(entries[k].name) == n && entries[k].type == "SCENE" && entries[k].dir != e.dir &&
                        std::find(bdirs.begin(), bdirs.end(), entries[k].dir) == bdirs.end())
                        bdirs.push_back(entries[k].dir);
            }
            std::vector<std::string> boards;
            std::set<std::string> seenB;
            // the boards its goto targets name first, then the ones its words name
            for (auto& b : r.boards)
                for (auto& f : boardPaths[b]) {
                    std::string d = f.substr(0, f.rfind('/'));
                    if ((boards.size() < kBoardsAhead || gNoCaps) && std::find(bdirs.begin(), bdirs.end(), d) != bdirs.end() &&
                        seenB.insert(f).second)
                        boards.push_back(f);
                }
            boardTargets += r.boards.size();
            for (auto& w : words) {
                // a few: a scene that names many (a menu of every cutscene) leaves them to their own reads
                if (!isBoardWord(w) || (boards.size() >= kBoardsAhead && !gNoCaps)) continue;
                for (auto& d : bdirs) {
                    std::string f = d + "/" + lowerStr(w) + ".cnv";
                    if (files.count(f) && !entryCnvs.count(f) && seenB.insert(f).second) boards.push_back(f);
                    // or a table of the next scene named so, what it plays its "file" line (rikwa's cutscenes:
                    // GSAVE^SET("CS_NAME","MIOTLY_PL_POWITALNA") here, DBSCENE^LOAD([SCSNAME+".TXT"]) there)
                    for (const char* x : {".txt", ".dta", ".arr"}) {
                        std::string t = d + "/" + lowerStr(w) + x;
                        if (files.count(t) && seenB.insert(t).second) boards.push_back(t);
                    }
                    // or a folder of the next scene named so, with the tables it reads from there (rikn's
                    // cutscenes: GSAVE^SET("CS_SCENE_NAME","00A_INTRO") here, [SPATHNAME+"\__SCENA.TXT"] there)
                    std::string folder = d + "/" + lowerStr(w) + "/";
                    for (auto it = files.lower_bound(folder); it != files.end() && it->compare(0, folder.size(), folder) == 0; ++it)
                        if (it->find('/', folder.size()) == std::string::npos && (tableExt(*it) || extOf(*it) == "seq") &&
                            seenB.insert(*it).second)
                            boards.push_back(*it);
                }
            }
            if (!boards.empty()) {
                m << "fnext\t" << e.name;
                for (auto& f : boards) m << '\t' << f;
                m << '\n';
                boardLinks += boards.size();
            }
        }
        if (!r.next.empty()) {
            withNext++;
            targets += r.next.size();
            m << "next\t" << e.name;
            for (auto& n : r.next) m << '\t' << n;
            m << '\n';
            // where the ones a goto elsewhere leads to begin (the episode's, a value a save brings back)
            if (r.near < r.next.size()) m << "far\t" << e.name << '\t' << r.near << '\n';
            // where its __INIT__ goes on by itself: fetched ahead first, alone on the line
            if (!r.sure.empty()) {
                m << "sure\t" << e.name;
                for (auto& n : r.sure) m << '\t' << n;
                m << '\n';
            }
        }
        // the board its __INIT__ loads by a variable's value (ric's ARCADE, the room G_SARCADEOBJECTS names): the page
        // reads the value as the scene is asked for and fetches that board with its start (Runtime::prepared)
        {
            std::string cnv = e.dir + "/" + lowerStr(e.name) + ".cnv";
            auto ln = lines.find(cnv);
            if (ln != lines.end()) {
                auto vars = initBoardVars(ln->second);
                if (!vars.empty()) {
                    m << "initboard\t" << e.name;
                    for (auto& v : vars) m << '\t' << v;
                    m << '\n';
                    for (auto& v : vars)
                        if (v.rfind("store ", 0) == 0) {
                            size_t sp = v.find(' ', 6);
                            if (sp != std::string::npos) storeBoards.push_back({v.substr(6, sp - 6), v.substr(sp + 1), e.dir});
                        }
                }
                // and the files it loads by a variable's value (ric's DIALOGS: the character's .ANN and _TLO.IMG), an
                // "initload" line each, when the scene's folder has a file of that end
                for (auto& l : initLoads(ln->second)) {
                    std::string post = lowerStr(l.post), folder = e.dir + "/";
                    bool any = false;
                    for (auto it = files.lower_bound(folder); !any && it != files.end() && it->compare(0, folder.size(), folder) == 0; ++it)
                        any = it->find('/', folder.size()) == std::string::npos && it->size() > post.size() &&
                              it->compare(it->size() - post.size(), post.size(), post) == 0;
                    if (any) m << "initload\t" << e.name << '\t' << l.var << '\t' << l.post << '\n';
                }
            }
        }
        // what the page reads at run time for the targets the scripts do not name here
        if (!r.watch.empty()) {
            m << "watch\t" << e.name;
            for (auto& w : r.watch) m << '\t' << w;
            m << '\n';
            watched += r.watch.size();
        }
        // goto targets that name nothing of the game: said in the manifest, never fetched
        if (!r.nofile.empty()) {
            nofiles += r.nofile.size();
            m << "nofile\t" << e.name;
            for (std::string u : r.nofile) {
                for (auto& c : u)
                    if (c == '\t' || c == '\n' || c == '\r') c = ' ';
                m << '\t' << u;
            }
            m << '\n';
        }
        if (!r.unresolved.empty()) {
            unresolved += r.unresolved.size();
            m << "unresolved\t" << e.name;
            for (std::string u : r.unresolved) {
                for (auto& c : u)
                    if (c == '\t' || c == '\n' || c == '\r') c = ' ';
                m << '\t' << u;
            }
            m << '\n';
        }
        if (verbose) {
            std::printf("reach %s: next", e.name.c_str());
            for (auto& n : r.next) std::printf(" %s", n.c_str());
            std::printf("; rest %zu\n", rest.size());
            for (auto& u : r.unresolved) std::printf("  unresolved %s\n", u.c_str());
            for (auto& w : r.watch) std::printf("  watch %s\n", w.c_str());
        }
    }
    // a board a next scene's __INIT__ loads from a store's key ("initboard ... store S K") that a script sets with a
    // literal (rikn's CUTSCENKI: BFITMP9 GSAVE^SET("ARCADE_SCENE_NAME","PARYZ"), the behaviour its ONCHANGED^01_PARYZ
    // runs): an "fnext" line from the tables of the folder that line names (cutscenki/01_paryz/__scena.txt) to the
    // board, so the page fetches the room as soon as the cutscene's table is read, not when the key is set at its end
    {
        std::map<std::string, std::set<std::string>> tableBoards;
        for (auto& [f, ls] : lines) {
            if (!scriptExt(f)) continue;
            std::map<std::string, std::set<std::string>> objBoards;  // code object -> the boards its SETs name
            for (auto& l : ls) {
                size_t colon = l.find(':');
                if (colon == std::string::npos) continue;
                std::string owner = upperStr(l.substr(0, colon)), u = upperStr(l);
                for (auto& [store, key, dir] : storeBoards) {
                    std::string pat = store + "^SET(\"" + key + "\",\"";
                    for (size_t a = u.find(pat); a != std::string::npos; a = u.find(pat, a + 1)) {
                        size_t b = a + pat.size(), e2 = u.find('"', b);
                        if (e2 == std::string::npos) break;
                        std::string board = dir + "/" + lowerStr(u.substr(b, e2 - b)) + ".cnv";
                        if (files.count(board)) objBoards[owner].insert(board);
                    }
                }
            }
            if (objBoards.empty()) continue;
            std::string fdir = f.substr(0, f.rfind('/'));
            for (auto& l : ls) {
                std::string u = upperStr(l);
                size_t eq = u.find('=');
                for (auto& [obj, boards] : objBoards) {
                    if (u.find("\"" + obj + "\"") == std::string::npos && u.find(obj + "^RUN") == std::string::npos) continue;
                    // the words of the line: an event's parameter (NAME:ONCHANGED^01_PARYZ=) and its quoted words
                    std::set<std::string> ws = bloomoo::formats::quotedWords({l});
                    std::string head = eq == std::string::npos ? "" : u.substr(0, eq);
                    if (size_t hat = head.find('^'); hat != std::string::npos) ws.insert(head.substr(hat + 1));
                    for (auto& w : ws) {
                        std::string folder = fdir + "/" + lowerStr(w) + "/";
                        for (auto it = files.lower_bound(folder); it != files.end() && it->compare(0, folder.size(), folder) == 0; ++it)
                            if (it->find('/', folder.size()) == std::string::npos && tableExt(*it))
                                tableBoards[*it].insert(boards.begin(), boards.end());
                    }
                }
            }
        }
        for (auto& [t, boards] : tableBoards) {
            m << "fnext\t" << t;
            for (auto& b : boards) m << '\t' << b;
            m << '\n';
        }
    }
    std::printf("assetpack: %zu scenes, %zu with next scenes (%zu in all), %zu goto targets not resolved (%zu values read at run "
                "time), %zu files for later in a scene, %zu boards named (%zu goto targets that are boards), %zu goto targets "
                "that name nothing of the game\n",
                scenes, withNext, targets, unresolved, watched, restFiles, boardLinks, boardTargets, nofiles);
    return m.str();
}

// the tables whose rows begin with a scene's or a board's name, the rest of the row what that scene or board plays
// (riwc's common/ambient.dta, read by its AMBIENTSOUNDS class as each scene and arcade room starts: "NUREK|sfx_amb04|
// NURKOWANIE.WAV", the ambient sound and the music): name (upper case) -> the row's files. a table counts when three
// of its rows or more begin so; a cell names what tableRefs would make of it
// `tables` takes the tables that count
static std::map<std::string, std::vector<std::string>> keyedRows(const fs::path& src, const std::set<std::string>& files,
                                                                 const std::set<std::string>& names, std::set<std::string>& tables) {
    auto exists = [&](const std::string& x) { return files.count(x) > 0; };
    std::map<std::string, std::vector<std::string>> out;
    for (auto& f : files) {
        if (!tableExt(f)) continue;
        std::string dir = f.substr(0, f.rfind('/'));
        std::vector<std::pair<std::string, std::vector<std::string>>> rows;
        for (const std::string& line : tableLines(f, slurp((src / f).string()))) {
            std::vector<std::string> cells;
            size_t a = 0;
            for (;;) {
                size_t b = line.find('|', a);
                std::string c = line.substr(a, b == std::string::npos ? std::string::npos : b - a);
                while (!c.empty() && (c.back() == ' ' || c.back() == '\r')) c.pop_back();
                while (!c.empty() && c.front() == ' ') c.erase(0, 1);
                cells.push_back(c);
                if (b == std::string::npos) break;
                a = b + 1;
            }
            if (cells.size() < 2 || !names.count(upperStr(cells[0]))) continue;
            std::vector<std::string> refs;
            for (size_t i = 1; i < cells.size(); i++) {
                if (cells[i].find('.') != std::string::npos) refs.push_back(cells[i]);
                else if (cells[i].size() >= 3) {
                    std::vector<std::string> named;
                    bareNames(lowerStr(cells[i]), files, {dir}, named);
                    for (auto& n : named) refs.push_back("$" + n);
                }
            }
            rows.push_back({upperStr(cells[0]), resolveRefs(refs, {dir, "wavs"}, exists)});
        }
        if (rows.size() < 3) continue;
        tables.insert(f);
        for (auto& [k, v] : rows)
            for (auto& r : v)
                if (std::find(out[k].begin(), out[k].end(), r) == out[k].end()) out[k].push_back(r);
    }
    return out;
}

// a scene that plays one part after the other, each part a table of its folder (rikn's CUTSCENKI: each cutscene a
// folder with its __scena.txt; rikwa's: <name>.txt), and its code says which part follows which:
// SFINISHEDSCENE:ONCHANGED^00A_INTRO={GSAVE^SET("CS_SCENE_NAME","00B_INTRO");...} (rikn's intro, 00a then 00b then
// 01_paryz), a behaviour it names one level down, a quoted start a number is added to (["OUTROB0"+RANDOM^GET(4)]).
// as "fnext" lines keyed by the part's table: once it is read (the part begins), the next part's tables come ahead
// with what they play (Vfs::boardRead, a board's exits)
static std::string chainLines(const fs::path& src, const std::set<std::string>& files, const std::vector<ReachEntry>& entries) {
    std::ostringstream out;
    for (auto& e : entries) {
        if (e.type != "SCENE") continue;
        std::string cnv = e.dir + "/" + lowerStr(e.name) + ".cnv";
        if (!files.count(cnv)) continue;
        auto lines = readTextLines(slurp((src / cnv).string()));
        // a part's tables by its name (upper case): the tables of the folder of that name, or the table of that name
        auto tablesOf = [&](const std::string& w) {
            std::vector<std::string> t;
            if (!isBoardWord(w)) return t;
            std::string low = lowerStr(w), folder = e.dir + "/" + low + "/";
            for (auto it = files.lower_bound(folder); it != files.end() && it->compare(0, folder.size(), folder) == 0; ++it)
                if (it->find('/', folder.size()) == std::string::npos && tableExt(*it)) t.push_back(*it);
            for (const char* x : {".txt", ".dta", ".arr"})
                if (files.count(e.dir + "/" + low + x)) t.push_back(e.dir + "/" + low + x);
            return t;
        };
        // a quoted start the code adds to: the parts whose name begins so (four at most)
        auto startsOf = [&](const std::string& pre) {
            std::vector<std::string> t;
            std::string low = lowerStr(pre);
            for (const std::string& base : {e.dir + "/" + low})
                for (auto it = files.lower_bound(base); it != files.end() && it->compare(0, base.size(), base) == 0; ++it) {
                    std::string rest = it->substr(e.dir.size() + 1);
                    if (rest.find('/') != std::string::npos || !tableExt(*it)) continue;
                    t.push_back(*it);
                }
            if (t.size() > 4 && !gNoCaps) t.clear();
            return t;
        };
        std::map<std::string, std::vector<const std::string*>> code;
        for (auto& l : lines) {
            size_t c = l.find(':');
            if (c != std::string::npos && upperStr(l.substr(c + 1, 5)) == "CODE=") code[upperStr(l.substr(0, c))].push_back(&l);
        }
        std::map<std::string, std::vector<std::string>> links;
        for (auto& l : lines) {
            // OBJ:EVENT^PART=
            size_t c = l.find(':'), hat = c == std::string::npos ? c : l.find('^', c), eq = hat == std::string::npos ? hat : l.find('=', hat);
            if (eq == std::string::npos || l.find('{', c) < hat) continue;
            std::string part = upperStr(l.substr(hat + 1, eq - hat - 1));
            auto from = tablesOf(part);
            if (from.empty()) continue;
            std::vector<std::string> body = {l};
            for (auto& w : quotedWords({l})) {
                auto it = code.find(w);
                if (it != code.end())
                    for (auto* b : it->second) body.push_back(*b);
            }
            std::vector<std::string> to;
            for (auto& b : body) {
                for (auto& w : quotedWords({b}))
                    if (w != part)
                        for (auto& t : tablesOf(w)) to.push_back(t);
                for (auto& tp : nameTemplates({b}))
                    if (tp.post.empty() && isBoardWord(tp.pre))
                        for (auto& t : startsOf(tp.pre)) to.push_back(t);
            }
            for (auto& f : from)
                for (auto& t : to)
                    if (t != f && std::find(links[f].begin(), links[f].end(), t) == links[f].end()) links[f].push_back(t);
        }
        for (auto& [f, to] : links) {
            out << "fnext\t" << f;
            for (auto& t : to) out << '\t' << t;
            out << '\n';
        }
    }
    return out.str();
}

static std::string buildManifest(const fs::path& src, const std::vector<std::string>& logical, bool cursors,
                                 bool scripts, const std::string& cnvPack, const std::map<std::string, size_t>& packed) {
    std::set<std::string> files;
    for (auto& l : logical) files.insert(lowerStr(l));
    auto def = bloomoo::script::parseCnv(slurp((src / "dane" / "application.def").string()));
    std::ostringstream m;
    std::map<std::string, std::string> epDir;
    for (auto& e : def.elements)
        if (e->type() == "EPISODE") epDir[e->name] = lowerStr("dane/" + e->get("PATH"));
    // the scenes' and the boards' names, for the tables keyed by them. `parts`: the tables that are no scene's own to
    // send for whole: a keyed one (each row its scene's or board's), a part of a chain (below)
    std::map<std::string, std::vector<std::string>> keyed;
    std::set<std::string> parts;
    {
        std::set<std::string> names;
        for (auto& e : def.elements)
            if (e->type() == "SCENE") names.insert(upperStr(e->name));
        for (auto& f : files)
            if (extOf(f) == "cnv") names.insert(upperStr(f.substr(f.rfind('/') + 1, f.size() - f.rfind('/') - 5)));
        keyed = keyedRows(src, files, names, parts);
    }
    // what each scene, episode and the application lists, for the lines after them
    std::vector<ReachEntry> entries;
    for (auto& e : def.elements) {
        std::string t = e->type();
        if (t != "SCENE" && t != "EPISODE" && t != "APPLICATION") continue;
        std::string dir = lowerStr("dane/" + e->get("PATH"));
        std::vector<std::string> dirs = {dir};
        for (auto& [ep, d] : epDir)
            if (dir.rfind(d + "/", 0) == 0) dirs.push_back(d);
        auto list = sceneFiles(src, files, dir + "/" + lowerStr(e->name) + ".cnv", dirs);
        // the scene's own music and background picture, from the definition
        if (!e->get("MUSIC").empty() && files.count(lowerStr(e->get("MUSIC")))) list.push_back(lowerStr(e->get("MUSIC")));
        std::string bkg = lowerStr(dir + "/" + e->get("BACKGROUND"));
        if (!e->get("BACKGROUND").empty() && files.count(bkg)) list.push_back(bkg);
        if (t == "APPLICATION") {
            list.insert(list.begin(), "dane/application.def");
            // read at start before the application: the window title, the exe's cursors
            if (files.count("bloomoo.ini")) list.insert(list.begin(), "bloomoo.ini");
            if (cursors) list.insert(list.begin(), "cursors.dat");
            // every cnv, class and def, decoded (they stay named below for what they name)
            if (scripts) list.insert(list.begin(), cnvPack);
        }
        // names its own cnv builds from a quoted start and end around a number (a loop's _I_: ric's hills load
        // "GORKI0\HILL"+_I_+".ANN" as they start), files of its own folder: with its start files, 4 mb at most,
        // and waited for (no "built" line: the hills read them in __INIT__)
        std::set<std::string> numbered;
        if (t == "SCENE") {
            std::string cnv = dir + "/" + lowerStr(e->name) + ".cnv";
            if (files.count(cnv)) {
                std::set<std::string> have(list.begin(), list.end());
                std::vector<std::string> names;
                for (auto& tp : nameTemplates(readTextLines(slurp((src / cnv).string()))))
                    for (int k = 0; k < kNumberedUpTo; k++) names.push_back(tp.pre + std::to_string(k) + tp.post);
                auto exists = [&](const std::string& f) { return files.count(f) > 0; };
                uintmax_t bytes = 0;
                std::vector<std::string> add;
                for (auto& f : resolveRefs(names, dirs, exists)) {
                    if (f.compare(0, dir.size() + 1, dir + "/") != 0 || have.count(f)) continue;
                    std::error_code ec;
                    bytes += fs::file_size(src / f, ec);
                    add.push_back(f);
                }
                if (bytes <= (4u << 20) || gNoCaps)
                    for (auto& f : add)
                        if (have.insert(f).second) list.push_back(f), numbered.insert(f);
            }
        }
        // what a table's row of its name gives it (riwc's ambient sound and music): read as it starts, so with its
        // start files and waited for like them
        if (t == "SCENE") {
            auto k = keyed.find(upperStr(e->name));
            if (k != keyed.end()) {
                std::set<std::string> have(list.begin(), list.end());
                for (auto& f : k->second)
                    if (have.insert(f).second) list.push_back(f), numbered.insert(f);
            }
        }
        // the tables and cnvs a scene may pick at run time (which cutscene, which minigame):
        // a few kb each, fetched with the scene so what they name can start early
        if (t == "SCENE") {
            std::set<std::string> have(list.begin(), list.end());
            std::string prefix = dir + "/";
            for (auto it = files.lower_bound(prefix); it != files.end() && it->compare(0, prefix.size(), prefix) == 0; ++it) {
                std::string ext = it->substr(it->rfind('.') + 1);
                if (ext != "txt" && ext != "dta" && ext != "arr" && ext != "cnv" && ext != "seq") continue;
                std::error_code ec;
                if ((fs::file_size(src / *it, ec) > (ext == "cnv" ? (1u << 20) : (64u << 10)) && !gNoCaps) || ec) continue;
                if (have.insert(*it).second) list.push_back(*it);
            }
        }
        m << (t == "SCENE" ? "scene" : t == "EPISODE" ? "episode" : "application") << '\t' << e->name;
        for (auto& f : list) m << '\t' << f;
        m << '\n';
        // "built", scene, files: what of its line only the names its scripts build at run time reach
        // ("STRONA"+n+".IMG", "NAR_I00"+n). the page fetches these behind the rest of the line: ric's
        // INTRO_1 waited for its 18 album pages and their narration (6 of its 10 mb) before its first
        // picture, under START's music (Runtime::prepared)
        if (t == "SCENE") {
            auto start = sceneFiles(src, files, dir + "/" + lowerStr(e->name) + ".cnv", dirs, false);
            std::set<std::string> now(start.begin(), start.end());
            // a name its __INIT__ (or a behaviour that names) builds is read as it starts (rikn's MENUSLOTY:
            // SETBACKGROUND(["BKG"+I1+".IMG"])): with the start, not in the tail
            std::vector<std::pair<std::string, std::string>> atInit;
            {
                std::string cnvPath = dir + "/" + lowerStr(e->name) + ".cnv";
                std::vector<std::string> ls = files.count(cnvPath) ? readTextLines(slurp((src / cnvPath).string())) : std::vector<std::string>{};
                std::set<std::string> owners = {"__INIT__"};
                for (auto& l : ls)
                    if (l.rfind("__INIT__:CODE=", 0) == 0)
                        for (auto& w : quotedWords({l})) owners.insert(w);
                std::vector<std::string> initLines;
                for (auto& l : ls) {
                    size_t c = l.find(':');
                    if (c != std::string::npos && owners.count(upperStr(l.substr(0, c)))) initLines.push_back(l);
                }
                auto base = [](std::string x) {
                    size_t k = x.find_last_of("\\/");
                    return lowerStr(k == std::string::npos ? x : x.substr(k + 1));
                };
                for (auto& tp : nameTemplates(initLines))
                    if (!base(tp.pre).empty() || !tp.post.empty()) atInit.push_back({base(tp.pre), lowerStr(tp.post)});
            }
            auto readAtInit = [&](const std::string& f) {
                std::string b = f.substr(f.rfind('/') + 1);
                for (auto& [pre, post] : atInit)
                    if (b.size() > pre.size() + post.size() && b.compare(0, pre.size(), pre) == 0 &&
                        b.compare(b.size() - post.size(), post.size(), post) == 0 && !pre.empty())
                        return true;
                return false;
            };
            std::vector<std::string> built;
            for (auto& f : list)
                if (!now.count(f) && !numbered.count(f) && !readAtInit(f) && !tableExt(f) && !scriptExt(f)) built.push_back(f);
            // the music and the background from the definition are read as it loads
            if (!e->get("MUSIC").empty()) std::erase(built, lowerStr(e->get("MUSIC")));
            std::erase(built, bkg);
            // the order the page streams them in, behind the start: the sounds first (a few kb each), then by the
            // numbers in the names, so "STRONA"+n comes as n goes (strona2 after strona1, not after strona19).
            // ric's INTRO_1 waited 3.8 s on the 8 mbit line for nar_i001 behind all 18 pages
            auto natural = [](const std::string& a, const std::string& b) {
                size_t i = 0, j = 0;
                while (i < a.size() && j < b.size()) {
                    if (std::isdigit((unsigned char)a[i]) && std::isdigit((unsigned char)b[j])) {
                        size_t i2 = i, j2 = j;
                        while (i2 < a.size() && std::isdigit((unsigned char)a[i2])) i2++;
                        while (j2 < b.size() && std::isdigit((unsigned char)b[j2])) j2++;
                        unsigned long long x = std::stoull(a.substr(i, std::min<size_t>(i2 - i, 18)));
                        unsigned long long y = std::stoull(b.substr(j, std::min<size_t>(j2 - j, 18)));
                        if (x != y) return x < y;
                        i = i2, j = j2;
                        continue;
                    }
                    if (a[i] != b[j]) return a[i] < b[j];
                    i++, j++;
                }
                return a.size() - i < b.size() - j;
            };
            std::stable_sort(built.begin(), built.end(), [&](const std::string& a, const std::string& b) {
                bool wa = extOf(a) == "wav", wb = extOf(b) == "wav";
                if (wa != wb) return wa;
                return natural(a, b);
            });
            if (!built.empty()) {
                m << "built\t" << e->name;
                for (auto& f : built) m << '\t' << f;
                m << '\n';
            }
        }
        if (t == "EPISODE" && !e->get("STARTWITH").empty()) m << "start\t" << e->get("STARTWITH") << '\n';
        std::string parent;
        for (auto& [ep, d] : epDir)
            if (dir.rfind(d + "/", 0) == 0 && d.size() > (epDir.count(parent) ? epDir[parent].size() : 0)) parent = ep;
        entries.push_back({t, e->name, dir, parent, list});
    }
    // a scene's parts in a chain (below): boards, not its own tables
    std::string chain = chainLines(src, files, entries);
    {
        std::istringstream cs(chain);
        for (std::string l; std::getline(cs, l);) {
            size_t a = l.find('\t');
            while (a != std::string::npos) {
                size_t b = l.find('\t', a + 1);
                parts.insert(l.substr(a + 1, b == std::string::npos ? std::string::npos : b - a - 1));
                a = b;
            }
        }
    }
    m << reachLines(src, files, def, entries, packed, parts);
    // tables and scripts loaded by name at run time (cutscene rows, dialog lists, minigame
    // cnvs): what each names, fetched as soon as the table itself is read
    auto exists = [&](const std::string& f) { return files.count(f) > 0; };
    std::set<std::string> entryCnvs;
    for (auto& e : entries) entryCnvs.insert(e.dir + "/" + lowerStr(e.name) + ".cnv");
    std::ostringstream fnext;
    // the tables named <name>_def.<ext>, by that file name (any folder): a board's own (below)
    std::map<std::string, std::string> defTables;
    for (auto& f : files) {
        std::string base = f.substr(f.rfind('/') + 1);
        if (tableExt(f) && base.find("_def.") != std::string::npos) defTables.emplace(base, f);
    }
    // the quoted words of the scenes' own cnvs, by the scene's folder: a board there that has a table of that name
    // has it read as it is loaded (boardfirst below)
    std::map<std::string, std::set<std::string>> dirWords;
    for (auto& e : entries) {
        std::string cnv = e.dir + "/" + lowerStr(e.name) + ".cnv";
        if (!files.count(cnv)) continue;
        auto w = bloomoo::formats::quotedWords(readTextLines(slurp((src / cnv).string())));
        dirWords[e.dir].insert(w.begin(), w.end());
    }
    // the names the scenes' own cnvs build from a folder and an extension around a value, by the scene's folder
    // (ric's ARCADE: ["ITEMS\"+SITEM|NAME+".ANN"], the inventory picture of an item a room's _def row names,
    // TUBA_BUT; read as the item is picked up)
    std::map<std::string, std::set<NameTemplate>> dirTemplates;
    for (auto& e : entries) {
        std::string cnv = e.dir + "/" + lowerStr(e.name) + ".cnv";
        if (!files.count(cnv)) continue;
        for (auto& t : nameTemplates(readTextLines(slurp((src / cnv).string()))))
            if (t.pre.size() >= 2 && (t.pre.back() == '\\' || t.pre.back() == '/') && t.pre[0] != '$' && t.post.size() >= 2 &&
                t.post[0] == '.' && t.post.find_first_of("\\/", 1) == std::string::npos && upperStr(t.post) != ".CNV")
                dirTemplates[e.dir].insert(t);
    }
    std::ostringstream boardFirst;
    for (auto& f : files) {
        std::string ext = f.substr(f.rfind('.') + 1);
        if (ext != "txt" && ext != "dta" && ext != "arr" && ext != "cnv" && ext != "seq" && ext != "class") continue;
        std::string dir = f.substr(0, f.rfind('/'));
        std::vector<std::string> dirs = {dir};
        // a table's rows name files of its own folder or the wavs folder, often without $;
        // kept in row order so the first rows' files can be waited for
        std::vector<std::string> list = {f};
        std::string data = slurp((src / f).string());
        std::vector<std::string> names;
        for (const std::string& line : ext == "cnv" || ext == "seq" || ext == "class" ? readTextLines(data) : tableLines(f, data)) {
            size_t a = 0;
            while (a <= line.size()) {
                size_t b = line.find('|', a);
                std::string cell = line.substr(a, b == std::string::npos ? std::string::npos : b - a);
                while (!cell.empty() && (cell.back() == ' ' || cell.back() == '\r')) cell.pop_back();
                if (cell.find('.') != std::string::npos) names.push_back(cell);
                else if (cell.size() >= 3) {
                    std::vector<std::string> named;
                    bareNames(lowerStr(cell), files, {dir}, named);
                    for (auto& n : named) names.push_back("$" + n);
                }
                if (b == std::string::npos) break;
                a = b + 1;
            }
        }
        {
            std::vector<std::string> where = {dir, "wavs"};
            // a table's names may be read against a folder below its own (rikwa's cutscene tables: "timer.ann|load",
            // CutScenki loads ["GFX\"+SOBJNAME]): its subfolders that hold no cnv (no scene's, no board's), after it
            if (tableExt(f)) {
                std::set<std::string> subs, withCnv;
                std::string p = dir + "/";
                for (auto it = files.lower_bound(p); it != files.end() && it->compare(0, p.size(), p) == 0; ++it) {
                    size_t s = it->find('/', p.size());
                    if (s == std::string::npos) continue;
                    std::string sub = it->substr(0, s);
                    subs.insert(sub);
                    if (extOf(*it) == "cnv") withCnv.insert(sub);
                }
                for (auto& s : subs)
                    if (!withCnv.count(s)) where.push_back(s);
            }
            for (auto& r : resolveRefs(names, {dir, "wavs"}, exists)) list.push_back(r);
            if (where.size() > 2) {
                std::set<std::string> have(list.begin(), list.end());
                // only names the table's own folder and wavs do not have
                for (auto& r : resolveRefs(names, where, exists))
                    if (have.insert(r).second) list.push_back(r);
            }
        }
        // and the sounds those animations play on their frames
        for (size_t i = 1, n = list.size(); i < n; i++)
            if (list[i].size() > 4 && list[i].compare(list[i].size() - 4, 4, ".ann") == 0)
                for (auto& w : resolveRefs(annSoundRefs(slurp((src / list[i]).string())), {"wavs"}, exists))
                    list.push_back(w);
        std::set<std::string> have(list.begin(), list.end());
        for (auto& r : sceneFiles(src, files, f, dirs))
            if (have.insert(r).second) list.push_back(r);
        // a board (a cnv loaded by name at run time, no scene's own): its folder, the one named after it (ric's
        // arcade rooms keep their pictures there, named by the tables the room loads), the talks it names, and
        // the boards it names in turn (its exits, the cutscenes it starts), on an "fnext" line: what the page
        // fetches ahead once the board is read
        if (ext == "cnv" && !entryCnvs.count(f)) {
            std::string folder = f.substr(0, f.size() - 4) + "/";
            // its own table elsewhere, named after it (ric's common/bialo_def.dta for the arcade's bialo.cnv: the
            // game copies it into the save folder and loads that copy right after the board, its rows the room's
            // pictures and the figure walked there, REX30.ANN, both read against the board's folder)
            // what the room reads first as it is loaded goes on a "boardfirst" line, the page's start request asks for it
            // ahead of the room's music and folder (Runtime::prepared): the _def table's rows (the pictures the
            // room's database loads, in row order), then the talks of the folder's tables the scene's code names
            // (ric's ARCADE: BEHLOADSEQARREX^RUN("WST0",FALSE), the room's wst0.arr, the entry talk)
            std::vector<std::string> first;
            {
                // the files its own objects name (CNVLOADER makes them as it loads the board: pompa's ELECTRIC.WAV)
                std::vector<std::string> d2 = {dir, folder.substr(0, folder.size() - 1), "wavs"};
                for (auto& r : resolveRefs(textFileRefs(data), d2, exists)) first.push_back(r);
                std::string base = f.substr(dir.size() + 1, f.size() - 4 - dir.size() - 1);
                std::set<std::string> items;
                for (const char* e : {"dta", "arr"}) {
                    auto it = defTables.find(base + "_def." + e);
                    if (it == defTables.end()) continue;
                    for (auto& r : tableRefs(src, files, it->second, {dir})) {
                        if (have.insert(r).second) list.push_back(r);
                        first.push_back(r);
                    }
                    for (auto& c : bloomoo::formats::tableCells(tableLines(it->second, slurp((src / it->second).string()))))
                        if (isBoardWord(c)) items.insert(c);
                }
                // its cells as the scene's code builds names of them: the inventory pictures of the room's items
                // (TUBA_BUT, ITEMS\TUBA_BUT.ANN), read as each is picked up, with the room, not past it
                // (ric's telep_warsztat: each pick waited 0.1 s on the 8 mbit line for the picture and its
                // pixel copy, planned behind the next scenes' starts). and the items its own code and its folder's
                // tables name: the ones it makes or gives back (ric's alchemy: ELIKSIR_BUT; riwc's aleja: O_KOT_BUT)
                if (auto dt = dirTemplates.find(dir); dt != dirTemplates.end()) {
                    for (auto& w : bloomoo::formats::quotedWords(readTextLines(data)))
                        if (isBoardWord(w)) items.insert(w);
                    for (auto it = files.lower_bound(folder); it != files.end() && it->compare(0, folder.size(), folder) == 0; ++it)
                        if (tableExt(*it))
                            for (auto& c : bloomoo::formats::tableCells(tableLines(*it, slurp((src / *it).string()))))
                                if (isBoardWord(c)) items.insert(c);
                    std::vector<std::string> names;
                    for (auto& c : items)
                        for (auto& t : dt->second) names.push_back(t.pre + c + t.post);
                    for (auto& r : resolveRefs(names, {dir}, exists)) {
                        if (r.size() > 4 && r.compare(r.size() - 4, 4, ".cnv") == 0) continue;
                        if (have.insert(r).second) list.push_back(r);
                        if (extOf(r) == "ann")
                            for (auto& w : resolveRefs(annSoundRefs(slurp((src / r).string())), {"wavs"}, exists))
                                if (have.insert(w).second) list.push_back(w);
                    }
                }
                // the scene's words and the board's own (olbrzym's "WST0_BK")
                std::set<std::string> words;
                if (auto dw = dirWords.find(dir); dw != dirWords.end()) words = dw->second;
                for (auto& w : bloomoo::formats::quotedWords(readTextLines(data))) words.insert(w);
                for (auto& w : words)
                    for (const char* e : {".arr", ".dta"}) {
                        std::string t = folder + lowerStr(w) + e;
                        if (!files.count(t)) continue;
                        first.push_back(t);
                        for (auto& r : tableRefs(src, files, t)) first.push_back(r);
                    }
            }
            if (!first.empty()) {
                std::set<std::string> seen;
                boardFirst << "boardfirst\t" << f;
                for (auto& r : first)
                    if (seen.insert(r).second) boardFirst << '\t' << r;
                boardFirst << '\n';
            }
            // what a table's row of its name gives it (riwc's arcade rooms: their ambient sound and music)
            {
                auto k = keyed.find(upperStr(f.substr(dir.size() + 1, f.size() - 4 - dir.size() - 1)));
                if (k != keyed.end())
                    for (auto& r : k->second)
                        if (have.insert(r).second) list.push_back(r);
            }
            uintmax_t bytes = 0;
            std::vector<std::string> in;
            for (auto it = files.lower_bound(folder); it != files.end() && it->compare(0, folder.size(), folder) == 0; ++it) {
                std::error_code ec;
                bytes += fs::file_size(src / *it, ec);
                in.push_back(*it);
            }
            if (bytes <= (16u << 20) || gNoCaps)
                for (auto& r : in)
                    if (have.insert(r).second) list.push_back(r);
            std::vector<std::string> words;
            // the exits its _def table's rows name first (ric's krolowa_def.dta: DO_KROLEWNY.ANN|DO_KROLEWNY|3|KROLEWNA, a
            // room the board's code never names; krolewna came 27 s after krolowa with 1.9 s of waits)
            {
                std::string base = f.substr(dir.size() + 1, f.size() - 4 - dir.size() - 1);
                for (const char* e : {"dta", "arr"}) {
                    auto it = defTables.find(base + "_def." + e);
                    if (it == defTables.end()) continue;
                    for (auto& c : bloomoo::formats::tableCells(tableLines(it->second, slurp((src / it->second).string())))) {
                        if (!isBoardWord(c)) continue;
                        std::string b = dir + "/" + lowerStr(c) + ".cnv";
                        if (b != f && files.count(b) && !entryCnvs.count(b) &&
                            std::find(words.begin(), words.end(), b) == words.end())
                            words.push_back(b);
                    }
                }
            }
            for (auto& w : bloomoo::formats::quotedWords(readTextLines(data))) {
                std::vector<std::string> wv;
                wavPrefixFiles(w, files, wv);
                for (auto& r : wv)
                    if (have.insert(r).second) list.push_back(r);
                if (!isBoardWord(w)) continue;
                std::string b = dir + "/" + lowerStr(w) + ".cnv";
                if (b != f && files.count(b) && !entryCnvs.count(b) && std::find(words.begin(), words.end(), b) == words.end())
                    words.push_back(b);
            }
            if (words.size() > kBoardsAhead && !gNoCaps) words.resize(kBoardsAhead);
            if (!words.empty()) {
                fnext << "fnext\t" << f;
                for (auto& b : words) fnext << '\t' << b;
                fnext << '\n';
            }
        }
        if (list.size() <= 1) continue;
        m << "file\t" << f;
        for (size_t i = 1; i < list.size(); i++) m << '\t' << list[i];
        m << '\n';
    }
    m << fnext.str();
    m << boardFirst.str();
    m << chain;
    return m.str();
}

static std::vector<std::string> tabs(const std::string& line) {
    std::vector<std::string> c;
    size_t a = 0, b;
    while ((b = line.find('\t', a)) != std::string::npos) c.push_back(line.substr(a, b - a)), a = b + 1;
    c.push_back(line.substr(a));
    return c;
}

// web: the start packs (formats::startPacks), from the manifest's
// lines as the page reads them: the boot's start (the application, the episodes and the first scene, in
// Vfs::bootEntries' order) and each scene's (expandScene less its "built" line, Runtime::prepared's start).
// only what the game's own folder stores (`list`): shared/ is fetched by its own url. `sizes`: the index's
static std::vector<StartPack> packPlan(const std::string& man, const std::vector<Job>& list,
                                       const std::map<std::string, size_t>& sizes) {
    std::map<std::string, std::vector<std::string>> entries, refs;
    std::map<std::string, std::set<std::string>> built;
    std::vector<std::string> bootNames, sceneNames;
    std::istringstream ms(man);
    std::string line;
    while (std::getline(ms, line)) {
        std::vector<std::string> c = tabs(line);
        if (c.size() < 2) continue;
        if (c[0] == "start" || c[0] == "application" || c[0] == "episode") bootNames.push_back(c[1]);
        if (c[0] == "scene" || c[0] == "episode" || c[0] == "application")
            entries[c[1]] = std::vector<std::string>(c.begin() + 2, c.end());
        if (c[0] == "scene") sceneNames.push_back(c[1]);
        if (c[0] == "file") refs[c[1]] = std::vector<std::string>(c.begin() + 2, c.end());
        if (c[0] == "built") built[c[1]].insert(c.begin() + 2, c.end());
    }
    std::map<std::string, const Job*> byLogical;
    for (auto& j : list) byLogical[lowerStr(j.logical)] = &j;
    // an entry's start as stored files of this game's folder
    auto start = [&](const std::string& name) {
        std::vector<std::string> out;
        auto e = entries.find(name);
        if (e == entries.end()) return out;
        auto b = built.find(name);
        for (auto& f : expandScene(e->second, refs, sizes)) {
            if (b != built.end() && b->second.count(f)) continue;
            auto it = byLogical.find(f);
            if (it != byLogical.end()) out.push_back(it->second->stored);
        }
        return out;
    };
    std::vector<std::string> boot;
    for (auto& n : bootNames)
        for (auto& f : start(n)) boot.push_back(f);
    std::map<std::string, std::vector<std::string>> scenes;
    for (auto& n : sceneNames) scenes[n] = start(n);
    return startPacks(boot, scenes);
}

static std::string piece(const fs::path& zcache, const std::string& hash, const std::string& data);

// the packs written to home/packs (what is no longer one removed) and their manifest lines: "pack", name,
// the hash its url carries (of its files' paths and hashes: a changed pack is another url), the end
// frame's offset, then each stored file with its offset in the pack (web/bundle.js asks for a file, or a
// run of them, by a byte range)
static bool writePacks(const fs::path& dst, const fs::path& home, const std::vector<StartPack>& packs,
                       const std::vector<Job>& list, const fs::path& zcache, int jobs, std::string& lines) {
    std::map<std::string, const Job*> byStored;
    for (auto& j : list) byStored.emplace(j.stored, &j);
    std::error_code ec;
    fs::create_directories(home / "packs", ec);
    std::vector<std::string> made(packs.size());
    std::atomic<size_t> next{0}, written{0};
    std::atomic<uintmax_t> plain{0}, packed{0};
    std::atomic<bool> failed{false};
    auto work = [&] {
        for (size_t i; (i = next++) < packs.size();) {
            std::vector<std::string> data;
            std::vector<PackFile> files;
            std::string ids = "pack 2\n";
            for (auto& f : packs[i].files) {
                const Job* j = byStored.at(f);
                data.push_back(slurp((dst / j->stored).string()));
                ids += j->stored + ':' + j->hash + '\n';
            }
            for (size_t k = 0; k < data.size(); k++) {
                const Job* j = byStored.at(packs[i].files[k]);
                files.push_back({j->stored, j->hash, data[k], piece(zcache, j->hash, data[k])});
                plain += data[k].size();
            }
            std::string hash = contentHash(ids);
            std::vector<size_t> at;
            std::string body = packBytes(files, "{\"skipped\":[],\"list\":\"" + hash + "\"}", at);
            packed += body.size();
            made[i] = "pack\t" + packs[i].name + '\t' + hash + '\t' + std::to_string(at.back());
            for (size_t k = 0; k < files.size(); k++) made[i] += '\t' + files[k].name + '\t' + std::to_string(at[k]);
            made[i] += '\n';
            fs::path out = home / "packs" / (packs[i].name + ".bmz");
            if (slurp(out.string()) == body) continue;
            fs::path tmp = out;
            tmp += ".part";
            if (!spit(tmp, body)) failed = true;
            std::error_code e;
            fs::rename(tmp, out, e);
            if (e) failed = true;
            written++;
        }
    };
    std::vector<std::thread> pool;
    for (int i = 0; i < std::max(1, jobs); i++) pool.emplace_back(work);
    for (auto& t : pool) t.join();
    if (failed) {
        std::fprintf(stderr, "assetpack: cannot write the packs\n");
        return false;
    }
    std::set<std::string> keep;
    for (auto& p : packs) keep.insert(p.name + ".bmz");
    for (auto& e : fs::directory_iterator(home / "packs", ec))
        if (!keep.count(e.path().filename().string())) fs::remove(e.path(), ec);
    for (auto& l : made) lines += l;
    std::printf("assetpack: %zu start packs, %zu written, %.2f MB of files in %.2f MB\n", packs.size(), (size_t)written,
                (double)plain / 1e6, (double)packed / 1e6);
    return true;
}

// a file's compressed copy (a pack holds it):
// <hash>.dz, a raw deflate piece, or an empty <hash>.st when deflating does not pay (ogg). made once,
// kept in `zcache` when there is one; returns the piece, empty for a file that goes stored
static std::string piece(const fs::path& zcache, const std::string& hash, const std::string& data) {
    std::error_code ec;
    bool keep = !zcache.empty() && !hash.empty();
    if (keep && fs::exists(zcache / (hash + ".dz"), ec)) return slurp((zcache / (hash + ".dz")).string());
    if (keep && fs::exists(zcache / (hash + ".st"), ec)) return {};
    std::string z = deflatePiece(data);
    if (keep) spit(zcache / (hash + (z.empty() ? ".st" : ".dz")), z);
    return z;
}
static void writePiece(const fs::path& zcache, const std::string& hash, const fs::path& file) {
    std::error_code ec;
    if (fs::exists(zcache / (hash + ".dz"), ec) || fs::exists(zcache / (hash + ".st"), ec)) return;
    piece(zcache, hash, slurp(file.string()));
}

static double mb(uintmax_t n) { return (double)n / 1e6; }

// the cnv, class and def files decoded (the very lines parseCnv reads from the coded file) into
// one deflated <game>_cnv.bin. rewritten only when a source or kCnvPackVersion changed: the key
// in its header says what it was made from. a file whose text cannot be given plain stays out
// and is copied as it is (`left`)
static bool packScripts(const std::vector<Job>& scripts, const fs::path& home, const std::string& name, std::vector<Job>& left,
                        bool risp) {
    uintmax_t coded = 0;
    std::string all = "cnvpack " + std::to_string(kCnvPackVersion) + (risp ? " risp" : "") + '\n';
    std::vector<std::string> raw;
    for (auto& j : scripts) {
        raw.push_back(slurp(j.src.string()));
        coded += raw.back().size();
        all += j.logical + '\n' + std::to_string(raw.back().size()) + '\n' + raw.back();
    }
    std::string key = contentHash(all);
    fs::path out = home / name;
    std::string have = slurp(out.string());
    std::vector<CnvPackEntry> files;
    bool fresh = cnvPackKey(have) == key && unpackCnv(have, files);
    if (!fresh) {
        files.clear();
        for (size_t i = 0; i < scripts.size(); i++)
            // the small data files byte for byte, the scripts decoded
            if (cnvPackRaw(scripts[i].logical)) files.push_back({scripts[i].logical, raw[i]});
            // risp's scripts as shipped, coded: CMElementsLoader::load 0x100426b0 reads them through its own coder
            // (GameProfile::textLinesRisp), whose end of file (fgets / feof: a last line read twice, the coded tail)
            // no plain text reproduces for every file
            else if (risp) files.push_back({scripts[i].logical, raw[i]});
            else if (auto plain = plainText(raw[i])) files.push_back({scripts[i].logical, std::move(*plain)});
        have = packCnv(files, key);
        if (!spit(out, have)) {
            std::fprintf(stderr, "assetpack: cannot write %s\n", name.c_str());
            return false;
        }
    }
    std::set<std::string> in;
    uintmax_t plain = 0;
    for (auto& f : files) {
        in.insert(f.name);
        plain += f.data.size();
    }
    for (auto& j : scripts)
        if (!in.count(j.logical)) {
            std::fprintf(stderr, "assetpack: %s does not read back plain, copied coded\n", j.logical.c_str());
            left.push_back(j);
        }
    std::printf("assetpack: %s: %zu scripts and small files, %.2f MB as shipped -> %.2f MB plain -> %.2f MB deflated, %d rebuilt\n",
                name.c_str(), files.size(), mb(coded), mb(plain), mb(have.size()), fresh ? 0 : 1);
    return true;
}

// what the progress calls a file: its extension, without the dot
static std::string packedKind(const std::string& logical) {
    std::string e = lowerExt(fs::path(logical));
    return e.empty() ? "file" : e.substr(1);
}

// the first bytes of a file, enough to tell what it holds
static std::string head(const fs::path& p, size_t n = 8) {
    std::ifstream f(p, std::ios::binary);
    std::string d(n, '\0');
    f.read(d.data(), (std::streamsize)n);
    d.resize((size_t)f.gcount());
    return d;
}

// what a packed file is: 0 not an image, 1 webp copy of the current packer, 2 an image left
// as it was, 3 a webp copy of another packer version
static int packedState(const std::string& h) {
    using namespace bloomoo::assetpack;
    if (h.size() >= 8 && h.compare(0, 4, kWebpImgMagic) == 0) return rd32le((const uint8_t*)h.data() + 4) == kImgVersion ? 1 : 3;
    if (h.size() >= 8 && (h.compare(0, 4, kWebpAnnMagic) == 0 || h.compare(0, 4, bloomoo::formats::kWebpAnnMagicV3) == 0))
        return rd32le((const uint8_t*)h.data() + 4) == kAnnVersion ? 1 : 3;
    if (h.size() >= 4 && (h.compare(0, 3, "BWI") == 0 || h.compare(0, 3, "BWA") == 0)) return 3;
    // a stub whose pixels lie in an earlier game's copy: made again from the webp copy each run
    if (h.size() >= 4 && h.compare(0, 4, kWebpSharedMagic) == 0) return 3;
    if (h.size() >= 4 && (h.compare(0, 4, std::string("PIK\0", 4)) == 0 || h.compare(0, 3, "NVI") == 0 ||
                          h.compare(0, 3, "NV+") == 0 || h.compare(0, 3, "NVP") == 0))
        return 2;
    return 0;
}

// an img of compression 5 keeps its JPEG as it is: the engine decodes it with the dll's decoder
// (formats/jpeg.cpp), its alpha plane with the dll's lzo, the way the file has them
static bool keptAsIs(const std::string& h) {
    return h.size() >= 0x1c && h.compare(0, 4, std::string("PIK\0", 4)) == 0 &&
           rd32le((const uint8_t*)h.data() + 0x18) == (uint32_t)bloomoo::formats::CompJpeg;
}

// an ann with a frame kept rle packed whose alpha stream the coder does not give as it is (formats/ann.h)
static bool annNeedsRleNotes(const std::string& d) {
    if (bloomoo::assetpack::imageKind(d) != bloomoo::assetpack::Kind::Ann) return false;
    auto a = loadAnn(d);
    if (!a) return false;
    for (auto& im : a->images) {
        if (!bloomoo::formats::annKeepsRle(im)) continue;
        uint8_t past = 0;
        if (bloomoo::formats::annRleNoteFor(im, bloomoo::formats::decodePixels(im.packed), past) != bloomoo::formats::AnnImage::RleNote::None)
            return true;
    }
    return false;
}

struct Recoding {
    bool on = true;
    int effort = 9;
    fs::path cache;  // <source hash>-v<version>.bw (or .keep: not convertible), shared by builds
    bool sharePixels = false;  // a copy with other fields takes an earlier game's frames (--share-pixels)
    // the game reads the rle alpha streams of its packed frames (GameProfile::annRleAlpha): its ann copies give them
    // again (recode's rleNotes), cached apart
    bool rleNotes = false;
};

static std::string cacheBase(const std::string& d, const std::string& version) {
    return contentHash(d) + "-v" + version;
}

// img and ann (found by content) into their lossless webp copies, through the cache
static std::string recodeCached(const std::string& d, const Recoding& rc) {
    if (keptAsIs(d)) return d;
    const auto kind = bloomoo::assetpack::imageKind(d);
    unsigned version = bloomoo::assetpack::recodeVersion(kind);
    std::string base = cacheBase(d, bloomoo::assetpack::recodeCacheVersion(kind, rc.rleNotes));
    std::error_code ec;
    std::string older;
    if (!rc.cache.empty()) {
        if (fs::exists(rc.cache / (base + ".keep"), ec)) return d;
        std::string c = slurp((rc.cache / (base + ".bw")).string());
        if (packedState(c) == 1) return c;
        // the copy without rle notes, or an older packer's copy: its key frames need no encoding again
        if (rc.rleNotes && kind == bloomoo::assetpack::Kind::Ann)
            older = slurp((rc.cache / (cacheBase(d, std::to_string(version)) + ".bw")).string());
        for (unsigned v = version; v-- > 1 && older.empty();)
            older = slurp((rc.cache / (cacheBase(d, std::to_string(v)) + ".bw")).string());
    }
    auto r = bloomoo::assetpack::recode(d, rc.effort, older.empty() ? nullptr : &older, rc.rleNotes);
    if (!rc.cache.empty()) spit(rc.cache / (base + (r ? ".bw" : ".keep")), r ? *r : std::string());
    return r ? *r : d;
}

// RiKN-Original's wavs/wav.snd (formats/wavsnd.h), held whole
struct WavSnd {
    std::string bytes;
    struct Entry { size_t at, size; };
    std::map<std::string, Entry> entries;  // lower case name
    bool load(const fs::path& p) {
        bytes = slurp(p.string());
        std::vector<bloomoo::formats::WavSndEntry> list;
        auto read = [&](uint64_t at, void* to, size_t n) {
            if (at > bytes.size() || n > bytes.size() - at) return false;
            std::memcpy(to, bytes.data() + at, n);
            return true;
        };
        if (!bloomoo::formats::wavSndEntries(bytes.size(), read, list)) return false;
        for (auto& e : list) entries.emplace(lowerStr(e.name), Entry{(size_t)e.at, (size_t)e.size});
        return true;
    }
    // the entry of a game path under wavs/, null when there is none
    const Entry* find(const std::string& logical) const {
        std::string l = lowerStr(logical);
        if (l.rfind("wavs/", 0) != 0) return nullptr;
        auto it = entries.find(fs::path(l).filename().string());
        return it == entries.end() ? nullptr : &it->second;
    }
    // the rate in the stream's first page (the identification header)
    int rate(const Entry& e) const {
        if (e.size < 44) return 0;
        return (int)rd32le((const uint8_t*)bytes.data() + e.at + 40);
    }
    // the file setup.exe makes of an entry (a stream without samples leaves it empty); false when
    // the entry cannot be decoded
    bool wav(const Entry& e, std::string& out) const { return bloomoo::formats::wavOfVorbis(bytes.data() + e.at, e.size, out); }
};

// an earlier game a later one's wavs are compared against (--match-from)
struct MatchSource {
    const Game* game;
    fs::path dir;
};

struct AudioCoding {
    bool vorbis = false;  // the coder before opus, for comparing
    fs::path wavSnd;      // the sounds' source, decoded as the installer does
    WavSnd snd;
    fs::path cache;       // <source hash>-o<version>-<kbps>-<hint>.ogg, shared by builds
    std::vector<MatchSource> matchFrom;  // earlier games a wav may be the same sound as
};

static bool writeWebParts(const fs::path& src, const fs::path& dst, const Game& game, const fs::path& zcache, int jobs);

// the rate and channels a wav's header gives (0 when there is none in its first bytes)
static std::pair<int, int> wavFormat(const std::string& h) {
    if (h.size() < 12 || h.compare(0, 4, "RIFF") || h.compare(8, 4, "WAVE")) return {0, 0};
    for (size_t i = 12; i + 8 <= h.size();) {
        uint32_t sz = rd32le((const uint8_t*)h.data() + i + 4);
        if (!h.compare(i, 4, "fmt ") && i + 24 <= h.size())
            return {(int)rd32le((const uint8_t*)h.data() + i + 12), (uint8_t)h[i + 10] | (uint8_t)h[i + 11] << 8};
        i += 8 + sz + (sz & 1);
    }
    return {0, 0};
}

// what a wav is coded with: opus at its class's bitrate, vorbis for a rate opus has none for
// (no game file) or when asked
struct AudioPlan {
    bool opus = false;
    SoundClass cls = SoundClass::Speech;
    OpusChoice choice{0, 0};
};
static AudioPlan audioPlan(const std::string& logical, int rate, const AudioCoding& ac) {
    AudioPlan p;
    p.cls = soundClass(logical, rate);
    p.choice = opusChoice(p.cls);
    p.opus = !ac.vorbis && bloomoo::audio::opusCodedRate(rate);
    return p;
}

// a packed sound made the way the plan says (the file's first bytes are enough)
static bool audioCurrent(const std::string& h, const AudioPlan& p) {
    if (h.empty()) return true;  // an empty wav's copy
    if (p.opus) return bloomoo::audio::isOggOpus(h) && h.find(opusMark(p.choice.kbps, p.choice.hint)) != std::string::npos;
    return h.size() >= 35 && !h.compare(0, 4, "OggS") && !h.compare(28, 7, "\x01vorbis");
}

static bool codeSound(const std::string& wav, const AudioPlan& p, const AudioCoding& ac, std::string& out) {
    if (!p.opus) return wavToOgg(wav, out);
    fs::path cached;
    if (!ac.cache.empty() && !wav.empty()) {
        cached = ac.cache / (contentHash(wav) + "-o" + std::to_string(kOpusVersion) + "-" + std::to_string(p.choice.kbps) +
                             "-" + std::to_string(p.choice.hint) + ".ogg");
        out = slurp(cached.string());
        if (bloomoo::audio::isOggOpus(out)) return true;
    }
    if (!wavToOpus(wav, p.choice.kbps, p.choice.hint, out)) return false;
    if (!cached.empty()) spit(cached, out);
    return true;
}

static std::vector<bloomoo::assetpack::MonoSound> decodeGameWavs(const fs::path& src, const std::string& namePrefix = "");

static std::string earlierLogical(const std::string& name) { return name.substr(name.find(':') + 1); }

// the report's first line, and one wav's row. a source is named <game>:<its path>
static const char* const kMatchHeader = "wav\tsource\tcategory\twav_frames\tsource_frames\tsame_form\tlag\tcorr\tsnr_db\tgain_db\tshared\n";
static std::string matchRow(const bloomoo::assetpack::SoundMatch& m) {
    char num[128];
    std::snprintf(num, sizeof num, "%d\t%d\t%.4f\t%.1f\t%.2f\t%d\n", m.sameForm ? 1 : 0, m.lag, m.corr, m.snrDb, m.gainDb, m.accepted ? 1 : 0);
    return m.wav + '\t' + m.stream + '\t' + bloomoo::assetpack::categoryName(m.category) + '\t' + std::to_string(m.wavFrames) + '\t' +
           std::to_string(m.streamFrames) + '\t' + num;
}
constexpr int kMatchVersion = 3;

// the earlier games' indexes, game -> logical -> stored, hash
using EarlierIndexes = std::map<std::string, std::map<std::string, std::pair<std::string, std::string>>>;
static EarlierIndexes earlierIndexes(const std::vector<MatchSource>& from, const fs::path& dst) {
    EarlierIndexes indexes;
    for (auto& f : from) {
        std::istringstream is(slurp((dst / f.game->dataDir / "index.txt").string()));
        std::string l;
        while (std::getline(is, l)) {
            std::vector<std::string> c;
            size_t a = 0, b;
            while ((b = l.find('\t', a)) != std::string::npos) c.push_back(l.substr(a, b - a)), a = b + 1;
            c.push_back(l.substr(a));
            if (c.size() >= 3) indexes[f.game->key][c[0]] = {c[1], c.size() > 3 ? c[3] : ""};
        }
    }
    return indexes;
}

// which wavs of the game are an earlier game's sound: their wavs are what the original plays, so
// those are compared. decoded and compared once, the answer kept in the audio cache by what went
// in; <cache>/<game>-sounds.tsv holds every wav's numbers. such a job names the earlier game's
// stored file (its index.txt) and is not coded at all
static bool matchSoundsOf(const Game& g, const fs::path& src, const std::vector<MatchSource>& from, const fs::path& dst,
                          std::vector<Job>& list, const fs::path& cache, int jobs) {
    std::string all = "match " + std::to_string(kMatchVersion) + '\n';
    auto hashWavs = [&](const fs::path& dir) {
        for (auto it = fs::recursive_directory_iterator(dir); it != fs::recursive_directory_iterator(); ++it)
            if (it->is_regular_file() && lowerExt(it->path()) == ".wav" && !skipped(fs::relative(it->path(), dir)))
                all += fs::relative(it->path(), dir).generic_string() + '\n' + contentHash(slurp(it->path().string())) + '\n';
    };
    hashWavs(src);
    for (auto& f : from) {
        all += f.game->key + '\n';
        hashWavs(f.dir);
    }
    std::string key = contentHash(all);
    fs::path cached = cache.empty() ? fs::path() : cache / ("sounds-" + key + ".tsv");
    std::string table = cached.empty() ? std::string() : slurp(cached.string());
    if (table.empty()) {
        std::vector<bloomoo::assetpack::MonoSound> theirs;
        for (auto& f : from) {
            auto one = decodeGameWavs(f.dir, f.game->key + ":");
            std::move(one.begin(), one.end(), std::back_inserter(theirs));
        }
        auto res = bloomoo::assetpack::matchSounds(decodeGameWavs(src), theirs, jobs);
        table = kMatchHeader;
        for (auto& m : res) table += matchRow(m);
        if (!cached.empty()) spit(cached, table);
    }
    if (!cache.empty()) spit(cache / (g.key + "-sounds.tsv"), table);
    auto indexes = earlierIndexes(from, dst);
    std::map<std::string, Job*> byLogical;
    for (auto& j : list) byLogical[j.logical] = &j;
    std::map<std::string, size_t> perCategory;
    std::istringstream ss(table);
    std::string line;
    std::getline(ss, line);
    while (std::getline(ss, line)) {
        std::vector<std::string> c;
        size_t a = 0, b;
        while ((b = line.find('\t', a)) != std::string::npos) c.push_back(line.substr(a, b - a)), a = b + 1;
        c.push_back(line.substr(a));
        if (c.size() < 11 || c[10] != "1") continue;
        std::string game = c[1].substr(0, c[1].find(':')), theirPath = earlierLogical(c[1]);
        auto& idx = indexes[game];
        auto st = idx.find(theirPath);
        auto job = byLogical.find(c[0]);
        if (st == idx.end() || job == byLogical.end()) {
            std::fprintf(stderr, "assetpack: %s should share %s, which is not packed\n", c[0].c_str(), c[1].c_str());
            return false;
        }
        job->second->shareStored = st->second.first;
        job->second->shareHash = st->second.second;
        job->second->shareLogical = theirPath;
        perCategory[c[2]]++;
    }
    std::string counts;
    for (auto& [cat, n] : perCategory) counts += " " + cat + " " + std::to_string(n);
    std::printf("assetpack: sounds that are an earlier game's, same audio and length:%s\n", counts.empty() ? " none" : counts.c_str());
    return true;
}

// what the coder takes of a wav (readWav): channels, rate, bits and the samples, as one hash; "" for
// a file it cannot read (the empty placeholders among them)
static std::string pcmKey(const std::string& wav) {
    WavPcm w;
    if (wav.empty() || !readWav(wav, w)) return "";
    std::string k = std::to_string(w.channels) + '/' + std::to_string(w.rate) + '/' + std::to_string(w.bits) + '/';
    k.append((const char*)w.samples.data(), w.samples.size() * sizeof w.samples[0]);
    return contentHash(k);
}

// which wavs of the game have the format and samples of an earlier game's wav (sounds "exact"):
// such a job names the earlier game's stored file and is not coded at all. what is shared is what
// the game's own coding would have made: the coder sees only those samples, and a share is taken
// only between wavs of the same encode settings (music with music, speech and effects together).
// an earlier game's wavs are read from its folder; rikn codes wav.snd's entries, and those are its
// installed wavs byte for byte (ctest wav_snd_decoder). a louder or longer copy of the same
// recording is not the same samples and stays the game's own
static bool exactSoundsOf(const Game& g, const fs::path& src, const std::vector<MatchSource>& from, const fs::path& dst,
                          std::vector<Job>& list, int jobs) {
    struct Wav {
        std::string game, logical, key;
        fs::path path;
        int rate = 0;
    };
    std::vector<Wav> all;
    auto collect = [&](const std::string& game, const fs::path& dir) {
        std::vector<Wav> one;
        for (auto it = fs::recursive_directory_iterator(dir); it != fs::recursive_directory_iterator(); ++it) {
            if (!it->is_regular_file() || lowerExt(it->path()) != ".wav") continue;
            fs::path rel = fs::relative(it->path(), dir);
            if (!skipped(rel)) one.push_back({game, rel.generic_string(), "", it->path(), 0});
        }
        std::sort(one.begin(), one.end(), [](const Wav& a, const Wav& b) { return a.logical < b.logical; });
        std::move(one.begin(), one.end(), std::back_inserter(all));
    };
    for (auto& f : from) collect(f.game->key, f.dir);
    collect(g.key, src);
    std::atomic<size_t> next{0};
    auto work = [&] {
        for (size_t i; (i = next++) < all.size();) {
            std::string d = slurp(all[i].path.string());
            all[i].key = pcmKey(d);
            all[i].rate = wavFormat(d.substr(0, 256)).first;
        }
    };
    std::vector<std::thread> pool;
    for (int i = 0; i < std::max(1, jobs); i++) pool.emplace_back(work);
    for (auto& t : pool) t.join();
    // the first earlier wav of each key and group, the games in their order
    std::map<std::pair<std::string, bool>, const Wav*> first;
    for (auto& w : all)
        if (w.game != g.key && !w.key.empty()) first.insert({{w.key, soundClass(w.logical, w.rate) == SoundClass::Music}, &w});
    auto indexes = earlierIndexes(from, dst);
    std::map<std::string, Job*> byLogical;
    for (auto& j : list) byLogical[j.logical] = &j;
    std::map<std::string, size_t> perCategory;
    size_t otherGroup = 0;
    for (auto& w : all) {
        if (w.game != g.key || w.key.empty()) continue;
        SoundClass mine = soundClass(w.logical, w.rate);
        auto e = first.find({w.key, mine == SoundClass::Music});
        if (e == first.end()) {
            if (first.count({w.key, mine != SoundClass::Music})) otherGroup++;
            continue;
        }
        auto& idx = indexes[e->second->game];
        auto st = idx.find(e->second->logical);
        auto job = byLogical.find(w.logical);
        if (st == idx.end() || job == byLogical.end()) {
            std::fprintf(stderr, "assetpack: %s should share %s:%s, which is not packed\n", w.logical.c_str(),
                         e->second->game.c_str(), e->second->logical.c_str());
            return false;
        }
        job->second->shareStored = st->second.first;
        job->second->shareHash = st->second.second;
        job->second->shareLogical = e->second->logical;
        perCategory[bloomoo::assetpack::categoryName(mine)]++;
    }
    std::string counts;
    for (auto& [cat, n] : perCategory) counts += " " + cat + " " + std::to_string(n);
    if (otherGroup) counts += " (" + std::to_string(otherGroup) + " more of other encode settings, coded as their own)";
    std::printf("assetpack: sounds that are an earlier game's, the same format and samples:%s\n", counts.empty() ? " none" : counts.c_str());
    return true;
}

// a shared sound must decode to the wav's length, rate and category: the build stops otherwise
static bool checkSharedSounds(const fs::path& dst, const std::vector<Job>& list) {
    size_t bad = 0;
    for (auto& j : list) {
        if (j.shareStored.empty()) continue;
        WavPcm w, d;
        std::string why;
        if (!readWav(slurp(j.src.string()), w) || !decodeCoded(slurp((dst / j.stored).string()), d)) why = "cannot be decoded";
        else why = bloomoo::assetpack::sharedSoundProblem(j.logical, w, j.shareLogical, d);
        if (why.empty()) continue;
        std::fprintf(stderr, "assetpack: %s must not share %s: %s\n", j.logical.c_str(), j.stored.c_str(), why.c_str());
        bad++;
    }
    return bad == 0;
}

// what a packed img or ann looks like, frames and all, as one hash (kept in the webp cache by the
// file's own hash, decoding every one of them takes a while)
static std::string pixelKey(const std::string& packed, const fs::path& cache) {
    fs::path keep = cache.empty() ? fs::path() : cache / (contentHash(packed) + ".pk");
    if (!keep.empty()) {
        std::string k = slurp(keep.string());
        if (!k.empty()) return k;
    }
    std::string all;
    auto addBitmap = [&](const Bitmap& b) {
        all += std::to_string(b.w) + 'x' + std::to_string(b.h);
        all += contentHash(std::string_view((const char*)b.px.data(), b.px.size() * sizeof b.px[0]));
        all += contentHash(std::string_view((const char*)b.alpha.data(), b.alpha.size()));
    };
    if (auto m = loadImg(packed)) addBitmap(m->bmp);
    else if (auto a = loadAnn(packed))
        for (auto& b : decodeAnnImages(*a)) addBitmap(b);
    else return "";
    std::string k = contentHash(all);
    if (!keep.empty()) spit(keep, k);
    return k;
}

// the logical name a stub gives the earlier copy its pixels lie in: the copy's stored path at
// the time, behind a prefix no game file has
static const std::string kPixelsPrefix = "~pixels/";

// every frame of two webp copies kept the same way (the flags a frame's decode goes by)
static bool sameWebpFlags(const std::string& a, const std::string& b) {
    if (isWebpImg(a) || isWebpImg(b)) return isWebpImg(a) && isWebpImg(b) && a[kWebpImgHead - 1] == b[kWebpImgHead - 1];
    auto x = loadAnn(a), y = loadAnn(b);
    if (!x || !y || x->images.size() != y->images.size()) return false;
    for (size_t i = 0; i < x->images.size(); i++) {
        auto &p = x->images[i].packed, &q = y->images[i].packed;
        if (p.webpFlags != q.webpFlags || p.webpMode != q.webpMode) return false;
    }
    return true;
}

// a file an earlier game already stores (its index.txt, column by column)
struct EarlierFile {
    std::string stored, hash;
    uintmax_t size = 0;
};
static std::vector<EarlierFile> earlierFiles(const fs::path& dst, const Game& g) {
    std::vector<EarlierFile> out;
    std::set<std::string> seen;
    for (auto& other : bloomoo::platform::allGames()) {
        if (other.key == g.key) break;
        std::istringstream ss(slurp((dst / other.dataDir / "index.txt").string()));
        std::string line;
        while (std::getline(ss, line)) {
            std::vector<std::string> c;
            size_t a = 0, b;
            while ((b = line.find('\t', a)) != std::string::npos) c.push_back(line.substr(a, b - a)), a = b + 1;
            c.push_back(line.substr(a));
            if (c.size() < 3 || !seen.insert(c[1]).second) continue;
            out.push_back({c[1], c.size() > 3 ? c[3] : "", std::stoull(c[2])});
        }
    }
    return out;
}

// the game's own files that an earlier game has too, byte for byte or, for an img or ann, decoding
// to the very same frames and fields: those paths name the earlier copy from now on
static void shareWithEarlier(const fs::path& dst, const Game& g, std::vector<Job>& list, const Recoding& rc, int jobs, bool pixels) {
    auto earlier = earlierFiles(dst, g);
    if (earlier.empty()) return;
    std::error_code ec;
    std::map<uintmax_t, std::vector<const EarlierFile*>> bySize;
    for (auto& e : earlier) bySize[e.size].push_back(&e);
    std::vector<Job*> own;
    for (auto& j : list)
        if (j.stored == j.own()) own.push_back(&j);
    // the same bytes
    std::map<std::string, const EarlierFile*> moved;  // stored path -> the earlier copy
    std::vector<Job*> pictures;
    for (Job* j : own) {
        // a sound is shared by what it sounds like and is, never by its coded bytes alone: two
        // wavs of other categories can come out the same
        if (j->convert) continue;
        uintmax_t size = fs::file_size(dst / j->stored, ec);
        std::string bytes;
        auto it = bySize.find(size);
        if (it != bySize.end()) {
            bytes = slurp((dst / j->stored).string());
            for (const EarlierFile* e : it->second)
                if (slurp((dst / e->stored).string()) == bytes) {
                    moved[j->stored] = e;
                    break;
                }
        }
        if (!moved.count(j->stored) && !j->convert && packedState(head(dst / j->stored)) == 1) pictures.push_back(j);
    }
    size_t sameBytes = moved.size(), samePixels = 0, otherFields = 0;
    // the same frames: decoded both ways (the earlier ones once, in the cache)
    std::vector<const EarlierFile*> theirs;
    for (auto& e : earlier)
        if (packedState(head(dst / e.stored)) == 1) theirs.push_back(&e);
    std::vector<std::string> theirKeys(theirs.size()), ownKeys(pictures.size());
    std::atomic<size_t> next{0};
    size_t total = theirs.size() + pictures.size();
    auto work = [&] {
        for (size_t i; (i = next++) < total;) {
            if (i < theirs.size()) theirKeys[i] = pixelKey(slurp((dst / theirs[i]->stored).string()), rc.cache);
            else ownKeys[i - theirs.size()] = pixelKey(slurp((dst / pictures[i - theirs.size()]->stored).string()), rc.cache);
        }
    };
    std::vector<std::thread> pool;
    for (int i = 0; i < std::max(1, jobs); i++) pool.emplace_back(work);
    for (auto& t : pool) t.join();
    std::map<std::string, std::vector<const EarlierFile*>> byKey;
    for (size_t i = 0; i < theirs.size(); i++)
        if (!theirKeys[i].empty()) byKey[theirKeys[i]].push_back(theirs[i]);
    // the same frames but other fields: the copy keeps its own bytes up to its pixels and takes
    // the pixels of the earlier copy (a stub, formats/webpframes.h), when that comes out as the
    // very copy again
    std::map<Job*, std::pair<const EarlierFile*, std::string>> stubs;
    for (size_t i = 0; i < pictures.size(); i++) {
        auto k = byKey.find(ownKeys[i]);
        if (ownKeys[i].empty() || k == byKey.end()) continue;
        std::string mine = slurp((dst / pictures[i]->stored).string());
        bool found = false;
        for (const EarlierFile* e : k->second)
            // a game that reads its packed frames' rle streams takes an earlier copy only when it gives them too
            if (bloomoo::assetpack::sameDecode(mine, slurp((dst / e->stored).string()), nullptr, rc.rleNotes)) {
                moved[pictures[i]->stored] = e;
                samePixels++;
                found = true;
                break;
            }
        if (found) continue;
        otherFields++;
        if (!pixels) continue;
        for (const EarlierFile* e : k->second) {
            std::string theirs = slurp((dst / e->stored).string());
            if (theirs.compare(0, 4, mine, 0, 4) != 0) continue;
            std::string stub = webpSharedStub(mine, kPixelsPrefix + e->stored);
            // a stub only where it is smaller than the file itself: near empty frames would cost
            // more as a reference than stored whole
            if (stub.size() >= mine.size()) continue;
            auto joined = webpJoinShared(stub, theirs);
            if (!joined || !sameWebpFlags(*joined, mine) || !bloomoo::assetpack::sameDecode(*joined, mine, nullptr, rc.rleNotes)) continue;
            stubs[pictures[i]] = {e, stub};
            break;
        }
    }
    uintmax_t saved = 0;
    for (auto& [stored, e] : moved) {
        saved += e->size;
        fs::remove(dst / stored, ec);
    }
    size_t paths = 0;
    for (auto& j : list) {
        auto m = moved.find(j.stored);
        if (m == moved.end()) continue;
        j.stored = m->second->stored;
        j.hash = m->second->hash;
        paths++;
    }
    // the stubs, and the earlier copies under the names they give them (the index row of such a
    // name is what --move-shared and the web go by; no game names it otherwise)
    // bytes: the stubs against the copies they stand for (the pixels of riwc's are a few bytes, the
    // own fields most of the file, so this can be below 0)
    long long stubSaved = 0;
    std::set<std::string> named;
    std::vector<Job> rows;
    for (auto& [j, es] : stubs) {
        auto& [e, stub] = es;
        stubSaved += (long long)fs::file_size(dst / j->stored, ec) - (long long)stub.size();
        spit(dst / j->stored, stub);
        if (!j->hash.empty()) j->hash = contentHash(stub);
        if (!named.insert(e->stored).second) continue;
        Job r;
        r.logical = kPixelsPrefix + e->stored;
        r.stored = e->stored;
        r.home = e->stored;
        r.hash = e->hash;
        rows.push_back(std::move(r));
    }
    // the paths stored as a stub's copy name the stub's bytes now
    std::map<std::string, std::string> stubHash;
    for (auto& [j, es] : stubs) stubHash[j->stored] = j->hash;
    for (auto& j : list)
        if (auto h = stubHash.find(j.stored); h != stubHash.end()) j.hash = h->second;
    for (auto& r : rows) list.push_back(std::move(r));
    if (!stubs.empty())
        std::printf("assetpack: %zu img and ann take an earlier game's pixels with their own fields (%zu earlier copies, %lld bytes saved)\n",
                    stubs.size(), named.size(), stubSaved);
    std::printf("assetpack: %zu paths (%zu files, %.2f MB) stored as an earlier game's copy: %zu the same bytes, %zu the "
                "same frames; %zu more have the same frames but other fields\n",
                paths, moved.size(), (double)saved / 1e6, sameBytes, samePixels, otherFields);
}

// assetpack --wav-snd-check wav.snd WAVS_DIR: the decoder against the installed wavs, byte for byte
// (the files, headers too). a look at the installed wavs only here, the build never reads them
static int wavSndCheck(const fs::path& archive, const fs::path& wavs) {
    WavSnd snd;
    if (!snd.load(archive)) {
        std::fprintf(stderr, "assetpack: sound archive %s not found or not readable\n", archive.string().c_str());
        return 1;
    }
    std::map<std::string, fs::path> files;
    for (auto it = fs::recursive_directory_iterator(wavs); it != fs::recursive_directory_iterator(); ++it)
        if (it->is_regular_file()) files[lowerStr(it->path().filename().string())] = it->path();
    size_t same = 0, empty = 0, bad = 0;
    for (auto& [name, e] : snd.entries) {
        std::string ours;
        auto f = files.find(name);
        if (f == files.end() || !snd.wav(e, ours) || ours != slurp(f->second.string())) {
            std::fprintf(stderr, "assetpack: %s differs\n", name.c_str());
            bad++;
            continue;
        }
        same++;
        if (ours.empty()) empty++;
    }
    std::printf("assetpack: %zu of %zu files identical to the installed wavs (%zu empty), %zu differ\n", same,
                snd.entries.size(), empty, bad);
    return bad ? 1 : 0;
}

static int pack(const fs::path& src, const fs::path& dst, int jobs, bool web, const fs::path& zcache,
                const Recoding& rcIn, const AudioCoding& acIn, const Game& game, bool noPacks) {
    Recoding rc = rcIn;
    if (const bloomoo::engine::GameProfile* was = &bloomoo::engine::game(); bloomoo::engine::setGame(game.key)) {
        rc.rleNotes = bloomoo::engine::game().annRleAlpha;
        bloomoo::engine::swapGame(was);
    }
    if (!fs::is_directory(src)) {
        std::fprintf(stderr, "assetpack: game folder %s not found\n", src.string().c_str());
        return 1;
    }
    // the game's own folder of dst; stored paths are named from dst itself
    const fs::path home = dst / game.dataDir;
    const std::string prefix = game.dataDir.empty() ? std::string() : game.dataDir + "/";
    const std::string cnvPack = game.cnvPack();
    AudioCoding ac = acIn;
    if (game.matchSounds || game.exactSounds) ac.wavSnd.clear();
    if (!ac.wavSnd.empty() && !ac.snd.load(ac.wavSnd)) {
        std::fprintf(stderr, "assetpack: sound archive %s not found or not readable\n", ac.wavSnd.string().c_str());
        return 1;
    }
    std::error_code ec;
    fs::create_directories(home, ec);
    if (ec) {
        std::fprintf(stderr, "assetpack: cannot create %s: %s\n", home.string().c_str(), ec.message().c_str());
        return 1;
    }

    std::vector<Job> list, scripts;
    for (auto it = fs::recursive_directory_iterator(src); it != fs::recursive_directory_iterator(); ++it) {
        if (!it->is_regular_file()) continue;
        fs::path rel = fs::relative(it->path(), src);
        if (skipped(rel)) continue;
        Job j;
        j.src = it->path();
        j.logical = rel.generic_string();
        j.stored = prefix + j.logical;
        if (lowerExt(rel) == ".wav") {
            j.convert = true;
            j.stored = prefix + (rel.parent_path().empty() ? rel.stem().string() + ".ogg"
                                                           : (rel.parent_path() / rel.stem()).generic_string() + ".ogg");
        }
        j.home = j.stored;
        if (cnvPackable(j.logical)) scripts.push_back(std::move(j));
        else list.push_back(std::move(j));
    }
    if (game.matchSounds) {
        if (!ac.matchFrom.empty() && !matchSoundsOf(game, src, ac.matchFrom, dst, list, ac.cache, jobs)) return 1;
    } else if (game.exactSounds) {
        if (!ac.matchFrom.empty() && !exactSoundsOf(game, src, ac.matchFrom, dst, list, jobs)) return 1;
    } else if (!ac.wavSnd.empty()) {
        // every archive entry has exactly one wav of the game
        std::map<std::string, int> seen;
        for (auto& j : list)
            if (j.convert && ac.snd.find(j.logical)) seen[fs::path(lowerStr(j.logical)).filename().string()]++;
        size_t bad = 0;
        for (auto& [name, e] : ac.snd.entries)
            if (seen[name] != 1) {
                std::fprintf(stderr, "assetpack: %s in the archive has %d wavs in the game\n", name.c_str(), seen[name]);
                bad++;
            }
        if (bad) return 1;
        std::printf("assetpack: %zu sounds from %s\n", ac.snd.entries.size(), ac.wavSnd.string().c_str());
    }
    auto byName = [](const Job& a, const Job& b) { return a.logical < b.logical; };
    std::sort(scripts.begin(), scripts.end(), byName);
    bool haveScripts = !scripts.empty();
    // a game whose row reads its scripts with its own coder (risp's textLinesRisp) keeps them as shipped
    bool ownReader = false;
    if (const bloomoo::engine::GameProfile* was = &bloomoo::engine::game(); bloomoo::engine::setGame(game.key)) {
        ownReader = bloomoo::engine::game().textLinesRisp != nullptr;
        bloomoo::engine::swapGame(was);
    }
    if (haveScripts && !packScripts(scripts, home, cnvPack, list, ownReader)) return 1;
    std::sort(list.begin(), list.end(), byName);

    // hashes of files this run leaves alone come from the last index.txt (older than it), and
    // what each path was stored as (another path's copy, see below)
    std::map<std::string, std::pair<uint64_t, std::string>> oldHash;
    std::map<std::string, std::string> oldStored;
    fs::file_time_type indexTime;
    {
        std::error_code e;
        indexTime = fs::last_write_time(home / "index.txt", e);
        std::istringstream ss(e ? std::string() : slurp((home / "index.txt").string()));
        std::string line;
        while (std::getline(ss, line)) {
            std::vector<std::string> c;
            size_t a = 0, b;
            while ((b = line.find('\t', a)) != std::string::npos) c.push_back(line.substr(a, b - a)), a = b + 1;
            c.push_back(line.substr(a));
            if (c.size() >= 4 && c[3].size() == kBundleHash) oldHash[c[1]] = {std::stoull(c[2]), c[3]};
            if (c.size() >= 2) oldStored[c[0]] = c[1];
        }
    }

    std::atomic<size_t> next{0}, done{0}, built{0};
    std::atomic<bool> failed{false};
    std::mutex logMu;
    std::vector<Job*> wasCopy;
    // a terminal gets one line that updates, at most ten times a second; anything else a line for
    // every file that is packed anew
    const bool tty = isatty(1);
    std::atomic<int64_t> lastShown{0};
    auto showFile = [&](const Job& j) {
        size_t at = std::min(done.load() + 1, list.size());
        std::string kind = packedKind(j.logical);
        if (kind == "wav" && soundClass(j.logical, wavFormat(head(j.src, 256)).first) == SoundClass::Music) kind = "music";
        std::string name = j.logical.size() > 50 ? "..." + j.logical.substr(j.logical.size() - 47) : j.logical;
        if (tty) {
            int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
            int64_t was = lastShown.load();
            if (now - was < 100 || !lastShown.compare_exchange_strong(was, now)) return;
        }
        std::lock_guard<std::mutex> lk(logMu);
        std::printf(tty ? "\r\033[Kassetpack: %zu/%zu %s %s" : "assetpack: %zu/%zu %s %s\n", at, list.size(), kind.c_str(), name.c_str());
        std::fflush(stdout);
    };
    auto build = [&](Job& j) {
        {
            fs::path out = dst / j.stored;
            std::error_code e1, e2;
            auto ts = fs::last_write_time(j.src, e1);
            auto td = fs::last_write_time(out, e2);
            bool fresh = !e1 && !e2 && td >= ts;
            int state = fresh && !j.convert ? packedState(head(out)) : 0;
            // an image copied as it was is redone when it could be webp (unless the cache says
            // it cannot), a webp copy when webp is off or its packer is another version
            if (state == 3 || (state == 1 && !rc.on)) fresh = false;
            // a game that reads the rle streams of its packed frames: a copy made before (or without) its notes is
            // redone when the source has a frame that needs one
            if (state == 1 && rc.rleNotes && head(out, 4) == kWebpAnnMagic && annNeedsRleNotes(slurp(j.src.string())))
                fresh = false;
            const bool jpeg = !j.convert && keptAsIs(head(j.src, 0x28));
            // a JPEG an older packer made webp
            if (state == 1 && jpeg) fresh = false;
            // a sound coded otherwise (vorbis before opus, another bitrate or coder version)
            AudioPlan plan;
            if (j.convert) {
                auto* e = ac.snd.find(j.logical);
                plan = audioPlan(j.logical, e ? ac.snd.rate(*e) : wavFormat(head(j.src, 256)).first, ac);
                if (fresh && !audioCurrent(head(out, 256), plan)) fresh = false;
            }
            if (state == 2 && rc.on && !jpeg) {
                std::string d = slurp(j.src.string());
                std::string base = cacheBase(d, bloomoo::assetpack::recodeCacheVersion(bloomoo::assetpack::imageKind(d), rc.rleNotes));
                std::error_code e5;
                if (rc.cache.empty() || !fs::exists(rc.cache / (base + ".keep"), e5)) fresh = false;
            }
            if (!fresh) {
                showFile(j);
                bool ok;
                if (j.convert) {
                    std::string ogg;
                    std::string wav;
                    if (auto* e = ac.snd.find(j.logical)) ok = ac.snd.wav(*e, wav);
                    else wav = slurp(j.src.string()), ok = true;
                    ok = ok && codeSound(wav, plan, ac, ogg) && spit(out, ogg);
                } else {
                    std::string d = slurp(j.src.string());
                    if (rc.on && bloomoo::assetpack::imageKind(d) != bloomoo::assetpack::Kind::None) d = recodeCached(d, rc);
                    ok = spit(out, d);
                }
                if (!ok) {
                    std::lock_guard<std::mutex> lk(logMu);
                    std::fprintf(stderr, "assetpack: failed on %s\n", j.logical.c_str());
                    failed = true;
                }
                built++;
                j.rebuilt = true;
            }
            if (web) {
                auto o = oldHash.find(j.stored);
                std::error_code e3, e4;
                auto tout = fs::last_write_time(out, e3);
                auto sz = fs::file_size(out, e4);
                if (fresh && o != oldHash.end() && !e3 && !e4 && tout <= indexTime && o->second.first == sz)
                    j.hash = o->second.second;
                else
                    j.hash = contentHash(slurp(out.string()));
                if (!zcache.empty()) writePiece(zcache, j.hash, out);
            }
        }
    };
    auto worker = [&] {
        for (;;) {
            size_t i = next++;
            if (i >= list.size()) return;
            Job& j = list[i];
            if (!j.shareStored.empty()) {
                j.stored = j.shareStored;
                j.hash = j.shareHash;
                ++done;
                continue;
            }
            // kept as another path's copy last time: looked at once that path is done
            auto os = oldStored.find(j.logical);
            if (os != oldStored.end() && os->second != j.stored && os->second.rfind(prefix, 0) == 0) {
                std::lock_guard<std::mutex> lk(logMu);
                wasCopy.push_back(&j);
            } else {
                build(j);
            }
            size_t d = ++done;
            if (d % 500 == 0 || d == list.size()) {
                std::lock_guard<std::mutex> lk(logMu);
                std::printf(tty ? "\r\033[Kassetpack: %zu/%zu" : "assetpack: %zu/%zu\n", d, list.size());
                if (tty && d == list.size()) std::printf("\n");
                std::fflush(stdout);
            }
        }
    };
    if (jobs < 1) jobs = 1;
    std::vector<std::thread> pool;
    for (int i = 0; i < jobs; i++) pool.emplace_back(worker);
    for (auto& t : pool) t.join();
    if (failed) return 1;

    // files that came out the same (an animation copied into two scenes, a sound under two
    // names): stored once, the other paths name that copy in index.txt. vfs, the web's bundles
    // and packs, the server and the service worker all go by the stored path and its hash
    size_t copies = 0;
    {
        std::map<std::string, Job*> byStored;
        for (auto& j : list)
            if (j.stored == j.own()) byStored[j.stored] = &j;
        // still a copy when neither file changed since (the source not newer than the stored one)
        for (Job* j : wasCopy) {
            auto k = byStored.find(oldStored[j->logical]);
            std::error_code e1, e2;
            bool keep = k != byStored.end() && !k->second->rebuilt && k->second->stored == k->second->own();
            if (keep) {
                auto ts = fs::last_write_time(j->src, e1);
                auto tk = fs::last_write_time(dst / k->first, e2);
                keep = !e1 && !e2 && ts <= tk;
            }
            if (keep) {
                j->stored = k->first;
                j->hash = k->second->hash;
            } else {
                build(*j);
            }
        }
        if (failed) return 1;
        std::map<uintmax_t, std::vector<Job*>> bySize;
        std::error_code ec;
        for (auto& j : list)
            if (j.stored == j.own()) bySize[fs::file_size(dst / j.stored, ec)].push_back(&j);
        std::map<std::string, Job*> moved;  // a stored path -> the file it is a copy of now
        for (auto& [size, js] : bySize) {
            if (js.size() < 2) continue;
            std::map<std::string, Job*> first;
            for (Job* j : js) {
                std::string h = j->hash.empty() ? contentHash(slurp((dst / j->stored).string())) : j->hash;
                auto [it, fresh] = first.insert({h, j});
                if (fresh) continue;
                moved[j->stored] = it->second;
                fs::remove(dst / j->stored, ec);
                j->stored = it->second->stored;
                j->hash = it->second->hash;
            }
        }
        for (auto& j : list) {
            auto m = moved.find(j.stored);
            if (m != moved.end()) j.stored = m->second->stored, j.hash = m->second->hash;
            if (j.stored != j.own()) copies++;
        }
    }

    shareWithEarlier(dst, game, list, rc, jobs, rc.sharePixels);
    if (!checkSharedSounds(dst, list)) return 1;

    // what became webp: counts and sizes per kind, and the images left as they were
    {
        struct Tally { size_t files = 0, done = 0, copies = 0; uintmax_t before = 0, after = 0, copied = 0; };
        Tally img, ann, other;
        std::vector<std::string> left;
        size_t jpegs = 0;
        for (auto& j : list) {
            std::string h = head(dst / j.stored);
            int st = j.convert ? 0 : packedState(h);
            bool isImg = h.compare(0, 3, "PIK") == 0 || h.compare(0, 4, kWebpImgMagic) == 0;
            Tally& t = st == 0 ? other : isImg ? img : ann;
            std::error_code e1, e2;
            t.files++;
            t.before += fs::file_size(j.src, e1);
            uintmax_t sz = fs::file_size(dst / j.stored, e2);
            // a copy of another path takes no room of its own
            if (j.stored == j.own()) t.after += sz;
            else t.copies++, t.copied += sz;
            if (st == 1) t.done++;
            else if (st == 2 && keptAsIs(head(dst / j.stored, 0x28))) jpegs++;
            else if (st != 0) left.push_back(j.logical);
        }
        auto mb = [](uintmax_t b) { return (double)b / 1e6; };
        std::printf("assetpack: webp %s: img %zu/%zu %.1f -> %.1f MB, ann %zu/%zu %.1f -> %.1f MB\n",
                    rc.on ? "on" : "off", img.done, img.files, mb(img.before), mb(img.after), ann.done, ann.files,
                    mb(ann.before), mb(ann.after));
        std::printf("assetpack: %zu paths stored as another one's copy: img %zu %.2f MB, ann %zu %.2f MB, other %zu "
                    "%.2f MB\n",
                    copies, img.copies, mb(img.copied), ann.copies, mb(ann.copied), other.copies, mb(other.copied));
        if (jpegs) std::printf("assetpack: %zu JPEG img kept as they are\n", jpegs);
        for (auto& l : left)
            if (rc.on) std::printf("assetpack: left as it was: %s\n", l.c_str());
    }

    // sounds kept once: per category, as an earlier game's file and as another path's of this game
    {
        struct Saved { size_t earlier = 0, own = 0; uintmax_t earlierBytes = 0, ownBytes = 0; };
        std::map<std::string, Saved> saved;
        for (auto& j : list) {
            if (!j.convert || j.stored == j.own()) continue;
            std::error_code e;
            uintmax_t sz = fs::file_size(dst / j.stored, e);
            Saved& c = saved[bloomoo::assetpack::categoryName(soundClass(j.logical, wavFormat(head(j.src, 256)).first))];
            if (j.stored.rfind(prefix, 0) == 0 && !prefix.empty()) c.own++, c.ownBytes += sz;
            else if (prefix.empty()) c.own++, c.ownBytes += sz;
            else c.earlier++, c.earlierBytes += sz;
        }
        for (auto& [cat, c] : saved)
            std::printf("assetpack: %s kept once: %zu as an earlier game's file (%.2f MB saved), %zu as another path's (%.2f MB saved)\n",
                        cat.c_str(), c.earlier, mb(c.earlierBytes), c.own, mb(c.ownBytes));
    }

    // what the sounds became: sizes per class, the stereo files that held one channel twice
    {
        struct Tally { size_t files = 0; uintmax_t before = 0, after = 0; };
        Tally cls[3], all;
        size_t mono = 0, stereo = 0, vorbis = 0, empty = 0;
        for (auto& j : list) {
            if (!j.convert) continue;
            std::error_code e1, e2;
            uintmax_t a = fs::file_size(j.src, e1), b = fs::file_size(dst / j.stored, e2);
            std::string h = head(j.src, 256), o = head(dst / j.stored, 64);
            auto [rate, chans] = wavFormat(h);
            Tally& t = cls[(int)soundClass(j.logical, rate)];
            if (j.stored != j.own()) b = 0;  // another path's copy takes no room of its own
            for (Tally* x : {&t, &all}) x->files++, x->before += a, x->after += b;
            if (a == 0) empty++;
            else if (!bloomoo::audio::isOggOpus(o)) vorbis++;
            else if (chans == 2 && o[37] == 1) mono++;
            else if (chans == 2) stereo++;
        }
        // vorbis (--vorbis) has one quality for all
        auto kb = [&](SoundClass c) { return ac.vorbis ? std::string("q0.5") : std::to_string(opusChoice(c).kbps) + "k"; };
        std::printf("assetpack: audio %s: %zu wav %.1f -> %.1f MB (speech %zu at %s %.1f MB, sfx %zu at %s %.1f MB, "
                    "music %zu at %s %.1f MB), %zu stereo coded mono, %zu kept stereo, %zu left vorbis (no opus rate), %zu empty\n",
                    ac.vorbis ? "vorbis" : "opus", all.files, mb(all.before), mb(all.after), cls[0].files,
                    kb(SoundClass::Speech).c_str(), mb(cls[0].after), cls[1].files, kb(SoundClass::Sfx).c_str(),
                    mb(cls[1].after), cls[2].files, kb(SoundClass::Music).c_str(), mb(cls[2].after), mono, stereo,
                    ac.vorbis ? 0 : vorbis, empty);
    }

    // the exe itself is not copied; its cursors are (LoadCursorA 103 / 104 / 105, 217)
    bool haveCursors = false;
    std::string cursorsAt = prefix + "cursors.dat";
    const std::string cnvAt = prefix + cnvPack;
    for (auto& e : fs::directory_iterator(src)) {
        if (!e.is_regular_file() || lowerStr(e.path().filename().string()) != lowerStr(game.exe)) continue;
        auto cs = loadPeCursors(slurp(e.path().string()));
        if (cs.empty()) break;
        std::string dat = packCursors(cs);
        // the same cursors as an earlier game's: that copy
        for (auto& other : earlierFiles(dst, game))
            if (other.size == dat.size() && fs::path(other.stored).filename() == "cursors.dat" && slurp((dst / other.stored).string()) == dat)
                cursorsAt = other.stored;
        if (slurp((dst / cursorsAt).string()) != dat && !spit(dst / cursorsAt, dat)) {
            std::fprintf(stderr, "assetpack: cannot write cursors.dat\n");
            return 1;
        }
        haveCursors = true;
        break;
    }

    // drop leftovers from older runs (and any wav that slipped in)
    std::set<std::string> keep;
    for (auto& j : list) keep.insert(j.stored);
    if (haveCursors) keep.insert(cursorsAt);
    if (haveScripts) keep.insert(cnvAt);
    keep.insert(prefix + "index.txt");
    if (web) keep.insert(prefix + "manifest.txt");
    std::vector<fs::path> stale;
    for (auto it = fs::recursive_directory_iterator(home); it != fs::recursive_directory_iterator(); ++it) {
        if (!it->is_regular_file()) continue;
        std::string rel = fs::relative(it->path(), dst).generic_string();
        if (web && rel.rfind(prefix + "packs/", 0) == 0) continue;  // writePacks keeps its own folder
        // the other games' folders are theirs
        bool theirs = false;
        for (auto& other : bloomoo::platform::allGames())
            if (other.key != game.key && !other.dataDir.empty() && rel.rfind(other.dataDir + "/", 0) == 0) theirs = true;
        if (!theirs && !keep.count(rel)) stale.push_back(it->path());
    }
    for (auto& p : stale) fs::remove(p, ec);
    // a folder of the game's own that those deletes left empty goes too (an older pack's directX/, so a release
    // carries no empty folder); up to the game's folder, never it or anything outside it, never a folder that was
    // empty already
    for (auto& p : stale) {
        if (fs::exists(fs::symlink_status(p, ec))) continue;
        for (fs::path d = p.parent_path(); d != home; d = d.parent_path()) {
            const fs::path rel = d.lexically_relative(home);
            if (rel.empty() || *rel.begin() == ".." || *rel.begin() == ".") break;
            if (!fs::is_directory(fs::symlink_status(d, ec)) || !fs::is_empty(d, ec) || ec) break;
            if (!fs::remove(d, ec)) break;
        }
    }

    std::ostringstream idx;
    for (auto& j : list) {
        auto sz = fs::file_size(dst / j.stored, ec);
        idx << j.logical << '\t' << j.stored << '\t' << (ec ? 0 : sz);
        if (web) idx << '\t' << j.hash;
        idx << '\n';
    }
    if (haveCursors) {
        auto sz = fs::file_size(dst / cursorsAt, ec);
        idx << "cursors.dat\t" << cursorsAt << '\t' << (ec ? 0 : sz);
        if (web) idx << '\t' << contentHash(slurp((dst / cursorsAt).string()));
        idx << '\n';
    }
    if (haveScripts) {
        auto sz = fs::file_size(dst / cnvAt, ec);
        idx << cnvPack << '\t' << cnvAt << '\t' << (ec ? 0 : sz);
        if (web) idx << '\t' << contentHash(slurp((dst / cnvAt).string()));
        idx << '\n';
    }
    std::string idxs = idx.str();
    if (slurp((home / "index.txt").string()) != idxs) spit(home / "index.txt", idxs);
    if (web && !noPacks && !writeWebParts(src, dst, game, zcache, jobs)) return 1;
    std::printf("assetpack: %zu files, %zu rebuilt, %zu stale removed%s\n", list.size(), (size_t)built,
                stale.size(), web ? " (web)" : "");
    return 0;
}

// a packed game's index.txt for its manifest: every logical path (and the scripts of the game folder the blob took),
// what the game's own folder stores, the stubs' "pixels" lines
struct WebIndex {
    std::vector<std::string> logical;
    std::vector<Job> packed;
    bool haveCursors = false, haveScripts = false;
    std::map<std::string, size_t> all;  // every path with the size the index gives it (the page's Vfs::mount)
    std::string pixelLines;
};
static WebIndex readWebIndex(const fs::path& src, const fs::path& dst, const Game& game) {
    WebIndex w;
    const fs::path home = dst / game.dataDir;
    const std::string prefix = game.dataDir + "/", cnvPack = game.cnvPack();
    std::istringstream ss(slurp((home / "index.txt").string()));
    std::string line;
    while (std::getline(ss, line)) {
        std::vector<std::string> c;
        size_t a = 0, b;
        while ((b = line.find('\t', a)) != std::string::npos) c.push_back(line.substr(a, b - a)), a = b + 1;
        c.push_back(line.substr(a));
        if (c.size() < 3) continue;
        Job j;
        j.logical = c[0];
        j.stored = c[1];
        j.hash = c.size() > 3 ? c[3] : "";
        bool mine = j.stored.rfind(prefix, 0) == 0;
        w.all[lowerStr(j.logical)] = (size_t)std::atoll(c[2].c_str());
        if (j.logical == "cursors.dat") w.haveCursors = true;
        else if (j.logical == cnvPack) w.haveScripts = true;
        else
            w.logical.push_back(j.logical);
        // a stub (shareWithEarlier): the earlier copy its pixels lie in, under the name it gives it. that copy's
        // own path can be another than the stub's (ric's telep_podworko/kurator.ann takes riwc's
        // podworko/kurator.ann), so the page cannot go by the path: a "pixels" line, stub then copy
        if (head(dst / j.stored, 4) == kWebpSharedMagic) {
            std::string ref = webpSharedRef(slurp((dst / j.stored).string()));
            if (!ref.empty()) w.pixelLines += "pixels\t" + lowerStr(j.logical) + "\t" + ref + "\n";
        }
        if (mine) w.packed.push_back(std::move(j));
    }
    for (auto it = fs::recursive_directory_iterator(src); it != fs::recursive_directory_iterator(); ++it) {
        if (!it->is_regular_file()) continue;
        fs::path rel = fs::relative(it->path(), src);
        if (!skipped(rel) && cnvPackable(rel.generic_string())) w.logical.push_back(rel.generic_string());
    }
    std::sort(w.logical.begin(), w.logical.end());
    w.logical.erase(std::unique(w.logical.begin(), w.logical.end()), w.logical.end());
    return w;
}
// the manifest's lines of the game's own scripts (buildManifest) and the stubs' "pixels" lines
static std::string scriptLines(const fs::path& src, const Game& game, const WebIndex& w) {
    // the scripts parsed as the game's own row reads them (risp's loader upper-cases every token: its mixed-case
    // "Ratunek:type = EPISODE" is TYPE only that way); the other games keep the default row, as before
    const bloomoo::engine::GameProfile* rowWas = &bloomoo::engine::game();
    bool ownRow = false;
    if (bloomoo::engine::setGame(game.key)) {
        ownRow = bloomoo::engine::game().textLinesRisp != nullptr;
        if (!ownRow) bloomoo::engine::swapGame(rowWas);
    }
    // the limits on a later line count packed bytes: a file an earlier game stores (shared/) by the index's size as well,
    // not by its wav's in the game folder
    std::string man = buildManifest(src, w.logical, w.haveCursors, w.haveScripts, game.cnvPack(), w.all);
    if (ownRow) bloomoo::engine::swapGame(rowWas);
    return man + w.pixelLines;
}

// the web's manifest.txt and start packs of a game, from its index.txt as it stands by now: only what is
// stored under the game's folder goes into a pack, what lies in shared/ is fetched by its own url
static bool writeWebParts(const fs::path& src, const fs::path& dst, const Game& game, const fs::path& zcache, int jobs) {
    const fs::path home = dst / game.dataDir;
    const std::string cnvPack = game.cnvPack();
    WebIndex w = readWebIndex(src, dst, game);
    const std::vector<Job>& packed = w.packed;
    if (!zcache.empty())
        for (auto& j : packed)
            if (!j.hash.empty() && (j.logical == "cursors.dat" || j.logical == cnvPack)) writePiece(zcache, j.hash, dst / j.stored);
    std::string man = scriptLines(src, game, w);
    if (!writePacks(dst, home, packPlan(man, packed, w.all), packed, zcache, jobs, man)) return false;
    if (slurp((home / "manifest.txt").string()) != man) spit(home / "manifest.txt", man);
    return true;
}

// a manifest's lines as the page reads them (Vfs::mount), for --preload-check
struct PlanLines {
    // kind -> name -> the rest of the line
    std::map<std::string, std::map<std::string, std::vector<std::string>>> by;
    std::vector<std::string> scenes;  // in the manifest's order
    std::set<std::string> sceneSet;
    std::vector<std::string> bootNames;
    std::map<std::string, std::vector<std::string>> pixels;  // a stub -> the copies its pixels lie in
    std::set<std::string> boards;                            // every file an "fnext" line names
    const std::vector<std::string>& of(const std::string& kind, const std::string& name) const {
        static const std::vector<std::string> none;
        auto k = by.find(kind);
        if (k == by.end()) return none;
        auto n = k->second.find(name);
        return n == k->second.end() ? none : n->second;
    }
    const std::map<std::string, std::vector<std::string>>& kind(const std::string& k) const {
        static const std::map<std::string, std::vector<std::string>> none;
        auto it = by.find(k);
        return it == by.end() ? none : it->second;
    }
};
static PlanLines planLines(const std::string& man, const std::map<std::string, size_t>& all) {
    PlanLines p;
    // the index's ~pixels/<game>/<path> by the path, until a "pixels" line says which copy (Vfs::mount)
    for (auto& [k, n] : all) {
        size_t g = k.compare(0, 8, "~pixels/") == 0 ? k.find('/', 8) : std::string::npos;
        if (g != std::string::npos) p.pixels[k.substr(g + 1)].push_back(k);
    }
    bool pixelLines = false;
    std::istringstream ms(man);
    for (std::string line; std::getline(ms, line);) {
        std::vector<std::string> c = tabs(line);
        if (c.size() < 2) continue;
        std::vector<std::string> rest(c.begin() + 2, c.end());
        if (c[0] == "pixels") {
            if (!pixelLines) p.pixels.clear(), pixelLines = true;
            for (auto& r : rest)
                if (std::find(p.pixels[c[1]].begin(), p.pixels[c[1]].end(), r) == p.pixels[c[1]].end()) p.pixels[c[1]].push_back(r);
            continue;
        }
        if (c[0] == "scene") p.scenes.push_back(c[1]), p.sceneSet.insert(c[1]);
        if (c[0] == "application" || c[0] == "episode") p.bootNames.push_back(c[1]);
        if (c[0] == "fnext") p.boards.insert(rest.begin(), rest.end());
        // the scenes', the episodes' and the application's lines under one kind, as Vfs::manifest_ keeps them
        bool entry = c[0] == "scene" || c[0] == "episode" || c[0] == "application";
        auto& to = p.by[entry ? "entry" : c[0]][c[1]];
        // a "template" line each: all of a scene's under its name, "PRE*POST" and whether it made a file there
        if (c[0] == "template" && rest.size() == 3) to.push_back(rest[0] + "*" + rest[1]), to.push_back(rest[2]);
        else to = std::move(rest);
    }
    return p;
}

// what the page has fetched ahead for a scene once it has entered and the line went quiet (Vfs::sceneEntered and
// Runtime::prepared), in the parts it comes in: the start (the boot's files and the scene's line with what its cnv,
// classes and sequences name), its later files (the "rest" line with what the tables in it name, less the boards'
// files), its folder, the boards it names ("fnext"). `cap`, `startCap`: how much a list's tables may add
struct ScenePlan {
    std::set<std::string> start, later, folder, boards;
    bool has(const std::string& f) const { return named(f) || folder.count(f); }
    // by a line that names it: not by the folder alone, which comes last of all
    bool named(const std::string& f) const { return start.count(f) || later.count(f) || boards.count(f); }
};
static ScenePlan scenePlan(const PlanLines& p, const std::string& scene, const std::map<std::string, size_t>& all,
                           const std::map<std::string, std::string>& dirs, const std::set<std::string>& boardFiles, size_t cap,
                           size_t startCap) {
    auto& refs = p.kind("file");
    auto withPixels = [&](const std::vector<std::string>& l, std::set<std::string>& to) {
        for (auto& f : l) {
            to.insert(f);
            auto px = p.pixels.find(f);
            if (px != p.pixels.end()) to.insert(px->second.begin(), px->second.end());
        }
    };
    ScenePlan s;
    for (auto& b : p.bootNames) withPixels(expandScene(p.of("entry", b), refs, all, startCap), s.start);
    withPixels(expandScene(p.of("entry", scene), refs, all, startCap), s.start);
    {
        std::vector<std::string> later;
        for (auto& f : expandNamed(p.of("rest", scene), refs, all, nullptr, cap))
            if (!boardFiles.count(f)) later.push_back(f);
        withPixels(later, s.later);
    }
    std::string folder = ownFolder(dirs, scene);
    if (!folder.empty()) {
        std::vector<std::string> in;
        for (auto it = all.lower_bound(folder); it != all.end() && it->first.compare(0, folder.size(), folder) == 0; ++it)
            in.push_back(it->first);
        withPixels(in, s.folder);
    }
    for (auto& b : p.of("fnext", scene)) withPixels(expandNamed({b}, refs, all, nullptr, cap), s.boards);
    return s;
}

// assetpack --preload-check GAME_DIR DATA_DIR [--game ID] [--manifest FILE] [--reads DIR] [--list]: every scene of the
// game, what its scripts can load against what the page fetches ahead for it.
// what they can load: the manifest's own lines made with no limit (gNoCaps): the scene's line and its later files
// ("rest") with what their tables name, however much. a board or a part the scene picks (a cnv it loads by name, a
// table an "fnext" line names) is counted on its own: what it names must come with it (its "file" line as the page
// follows it at its read, Vfs::sendForRefs) or be in the scene's plan.
// what the page fetches: scenePlan, of the lines as they ship (built here from the scripts, or --manifest's).
// --reads DIR: <SCENE>.<n>.log files of a run of the desktop binary in that scene (BLOOMOO_FILELOG and
// BLOOMOO_TRACE into one file): each file read while the scene was on, looked up the same way.
// 1 when a scene's scripts can load a file its plan does not hold or holds only by the scene's folder (what no script
// names, fetched last), or a run read one the plan does not hold
static int preloadCheck(const fs::path& src, const fs::path& dst, const Game& game, const std::string& manifestFile,
                        const fs::path& reads, bool list) {
    // 77: skipped (ctest)
    if (!fs::exists(dst / game.dataDir / "index.txt") || !fs::exists(src / "dane" / "application.def")) {
        std::printf("preload %s: no packed data in %s or no game in %s, not checked\n", game.key.c_str(), dst.string().c_str(),
                    src.string().c_str());
        return 77;
    }
    WebIndex w = readWebIndex(src, dst, game);
    std::string shipped = manifestFile.empty() ? scriptLines(src, game, w) : slurp(manifestFile);
    gNoCaps = true;
    std::string whole = scriptLines(src, game, w);
    gNoCaps = false;
    PlanLines R = planLines(shipped, w.all), U = planLines(whole, w.all);
    auto size = [&](const std::string& f) {
        auto it = w.all.find(f);
        return it == w.all.end() ? (size_t)0 : it->second;
    };
    auto bytesOf = [&](const std::set<std::string>& s) {
        size_t n = 0;
        for (auto& f : s) n += size(f);
        return n;
    };
    const size_t kAll = (size_t)-1;
    auto dirsR = sceneDirs(R.kind("entry"), R.sceneSet), dirsU = sceneDirs(U.kind("entry"), U.sceneSet);
    auto boardFilesR = boardsFiles(R.boards, R.kind("file"), w.all, kNamedAhead);
    auto boardFilesU = boardsFiles(U.boards, U.kind("file"), w.all, kAll);
    size_t reachN = 0, reachBytes = 0, missN = 0, missBytes = 0, lastN = 0, lastBytes = 0, unitN = 0, unitMissN = 0, unitMissBytes = 0;
    size_t readN = 0, readMiss = 0, readLateN = 0, readOdd = 0;
    std::vector<size_t> ahead;  // per scene: what comes behind its start
    std::map<std::string, bool> templates;  // each template that ends like a file: made one of in some scene
    for (auto& scene : R.scenes) {
        ScenePlan plan = scenePlan(R, scene, w.all, dirsR, boardFilesR, kNamedAhead, 8u << 20);
        ScenePlan can = scenePlan(U, scene, w.all, dirsU, boardFilesU, kAll, kAll);
        // what its scripts can load: no folder (nothing names it), no next scene's boards
        std::set<std::string> reach = can.start;
        reach.insert(can.later.begin(), can.later.end());
        // `last`: fetched, but only with the folder, behind everything else
        std::vector<std::string> miss, last;
        for (auto& f : reach)
            if (w.all.count(f) && !plan.named(f)) (plan.has(f) ? last : miss).push_back(f);
        // its boards and parts: the cnvs its lines hold beside its own, the tables an "fnext" line names, and
        // the ones those name in turn
        std::vector<std::string> units;
        {
            std::set<std::string> seen;
            std::string own;
            for (auto& f : U.of("entry", scene))
                if (extOf(f) == "cnv") {
                    own = f;
                    break;
                }
            auto add = [&](const std::string& f) {
                if (f != own && (extOf(f) == "cnv" || (tableExt(f) && U.boards.count(f))) && seen.insert(f).second) units.push_back(f);
            };
            for (auto& f : U.of("entry", scene)) add(f);
            for (auto& f : U.of("rest", scene)) add(f);
            for (size_t i = 0; i < units.size(); i++)
                for (auto& f : U.of("fnext", std::string(units[i]))) add(f);
        }
        std::vector<std::pair<std::string, std::string>> unitMiss;  // unit, file
        std::set<std::string> unitSeen;
        for (auto& u : units) {
            // what comes with it: what its read sends for (Vfs::sendForRefs: all it names, however much, and what
            // the tables among that name, up to the cap), and so each table among that at its own read
            std::set<std::string> with;
            std::vector<std::string> todo = {u};
            for (size_t i = 0; i < todo.size(); i++) {
                if (!with.insert(todo[i]).second) continue;
                auto px = R.pixels.find(todo[i]);
                if (px != R.pixels.end()) with.insert(px->second.begin(), px->second.end());
                for (auto& f : expandNamed(R.of("file", todo[i]), R.kind("file"), w.all, nullptr, kNamedAhead))
                    if (!with.count(f)) todo.push_back(f);
            }
            for (auto& f : expandNamed({u}, U.kind("file"), w.all, nullptr, kAll)) {
                if (!w.all.count(f)) continue;
                if (unitSeen.insert(f).second && !reach.count(f)) reachN++, reachBytes += size(f);
                if (with.count(f) || plan.named(f)) continue;
                if (plan.has(f)) last.push_back(f);
                else unitMiss.push_back({u, f});
            }
        }
        // the reads of a run in this scene, each against the plan. a board or a part read brings what it names
        // (Vfs::sendForRefs, its exits Vfs::boardRead) and so do the tables among that: with its board. a table of
        // the scene's own read brings its files too, but only then: the first of them is read on the network (`late`)
        std::vector<std::string> readMisses, readLate, readUnnamed;
        size_t readsHere = 0;
        if (!reads.empty() && fs::is_directory(reads)) {
            std::set<std::string> seen, unitSet(units.begin(), units.end());
            for (auto& de : fs::directory_iterator(reads)) {
                std::string n = de.path().filename().string();
                if (n.compare(0, scene.size() + 1, scene + ".") != 0 || de.path().extension() != ".log") continue;
                bool on = false, was = false;
                std::set<std::string> withBoard, withTable;
                std::istringstream ls(slurp(de.path().string()));
                for (std::string l; std::getline(ls, l);) {
                    if (l.rfind("scene ", 0) == 0) {
                        if (was && on) break;
                        on = upperStr(l.substr(6)) == upperStr(scene);
                        was = was || on;
                        continue;
                    }
                    if (!on) continue;
                    bool ahead = plan.has(l), board = unitSet.count(l) || R.boards.count(l) || withBoard.count(l);
                    bool table = !board && withTable.count(l);
                    auto& to = board ? withBoard : withTable;
                    for (auto& f : expandNamed(R.of("file", l), R.kind("file"), w.all, nullptr, kNamedAhead)) to.insert(f);
                    for (auto& b : R.of("fnext", l))
                        for (auto& f : expandNamed({b}, R.kind("file"), w.all, nullptr, kNamedAhead)) withBoard.insert(f);
                    // a script or a table the boot's blob holds is no file of the index
                    if (!w.all.count(l) || !seen.insert(l).second) continue;
                    readsHere++;
                    if (!ahead && !board) (table ? readLate : readMisses).push_back(l);
                    // a read the scripts' names do not lead to here: the plan had it by the folder or a next scene
                    else if (ahead && !reach.count(l) && !unitSeen.count(l)) readUnnamed.push_back(l);
                }
            }
        }
        size_t behind = bytesOf(plan.later) + bytesOf(plan.folder) + bytesOf(plan.boards);
        // a file two parts hold counts once
        {
            std::set<std::string> b = plan.later;
            b.insert(plan.folder.begin(), plan.folder.end());
            b.insert(plan.boards.begin(), plan.boards.end());
            for (auto& f : plan.start) b.erase(f);
            behind = bytesOf(b);
        }
        ahead.push_back(behind);
        std::sort(last.begin(), last.end());
        last.erase(std::unique(last.begin(), last.end()), last.end());
        size_t mb0 = 0, ub0 = 0, lb0 = 0;
        for (auto& f : miss) mb0 += size(f);
        for (auto& f : last) lb0 += size(f);
        lastN += last.size(), lastBytes += lb0;
        for (auto& [u, f] : unitMiss) ub0 += size(f);
        reachN += reach.size(), reachBytes += bytesOf(reach);
        missN += miss.size(), missBytes += mb0;
        unitN += units.size(), unitMissN += unitMiss.size(), unitMissBytes += ub0;
        readN += readsHere, readMiss += readMisses.size(), readOdd += readUnnamed.size(), readLateN += readLate.size();
        {
            auto& t = U.of("template", scene);
            for (size_t i = 0; i + 1 < t.size(); i += 2) templates[t[i]] = templates[t[i]] || t[i + 1] == "1";
        }
        std::printf("preload %s %s: can load %zu files %.1f MB, %zu not fetched ahead (%.2f MB), %zu only with the folder (%.2f MB); "
                    "%zu boards and parts, %zu files not with theirs (%.2f MB); fetched behind its start %.1f MB",
                    game.key.c_str(), scene.c_str(), reach.size(), mb(bytesOf(reach)), miss.size(), mb(mb0), last.size(), mb(lb0),
                    units.size(), unitMiss.size(), mb(ub0), mb(behind));
        if (!reads.empty())
            std::printf("; %zu files read, %zu outside the plan, %zu sent for only at their table's read, %zu no name here leads to",
                        readsHere, readMisses.size(), readLate.size(), readUnnamed.size());
        std::printf("\n");
        if (list) {
            for (auto& f : miss) std::printf("    not ahead %s %zu\n", f.c_str(), size(f));
            for (auto& f : last) std::printf("    with the folder %s %zu\n", f.c_str(), size(f));
            for (auto& [u, f] : unitMiss) std::printf("    not with %s: %s %zu\n", u.c_str(), f.c_str(), size(f));
            for (auto& f : readMisses) std::printf("    read outside %s %zu\n", f.c_str(), size(f));
            for (auto& f : readLate) std::printf("    read late %s %zu\n", f.c_str(), size(f));
            for (auto& f : readUnnamed) std::printf("    read unnamed %s %zu\n", f.c_str(), size(f));
        }
    }
    std::sort(ahead.begin(), ahead.end());
    std::printf("preload %s: %zu scenes, can load %zu files %.1f MB, %zu not fetched ahead (%.2f MB), %zu only with the folder "
                "(%.2f MB), %zu boards and parts with %zu files not with theirs (%.2f MB); fetched behind a scene's start: median "
                "%.1f MB, most %.1f MB",
                game.key.c_str(), R.scenes.size(), reachN, mb(reachBytes), missN, mb(missBytes), lastN, mb(lastBytes), unitN, unitMissN,
                mb(unitMissBytes),
                ahead.empty() ? 0.0 : mb(ahead[ahead.size() / 2]), ahead.empty() ? 0.0 : mb(ahead.back()));
    if (!reads.empty())
        std::printf("; %zu files read, %zu outside the plan, %zu sent for only at their table's read, %zu no name there leads to", readN,
                    readMiss, readLateN, readOdd);
    std::printf("\n");
    for (auto& [t, made] : templates)
        if (!made)
            std::printf("preload %s: unbound %s (a name no word, cell or number of the scripts makes a file of in any scene)\n",
                        game.key.c_str(), t.c_str());
    return missN || lastN || unitMissN || readMiss || readLateN ? 1 : 0;
}

// assetpack --move-shared --dst DIR --games a,b: every file a game's index names under another
// game's folder goes to shared/ (the rest of its path kept), all indexes follow, what was left in
// shared/ from before goes
static int moveShared(const fs::path& dst, const std::string& games) {
    std::vector<const Game*> list;
    std::istringstream gs(games);
    std::string id;
    while (std::getline(gs, id, ','))
        if (const Game* g = bloomoo::platform::findGame(id)) list.push_back(g);
    std::map<const Game*, std::vector<std::vector<std::string>>> rows;
    std::map<std::string, std::string> moved;  // stored -> where it goes
    std::set<std::string> taken;
    // one spelling for each folder of shared/, the first met: two games name one folder Dane and dane, a case-blind
    // disk keeps one of them, and an index naming the other finds nothing on a disk that tells them apart
    std::map<std::string, std::string> folderAs;
    auto spelled = [&](const std::string& to) {
        std::string out;
        size_t a = 0, b;
        while ((b = to.find('/', a)) != std::string::npos) {
            std::string dir = out + to.substr(a, b - a);
            out = folderAs.emplace(lowerStr(dir), dir).first->second + "/";
            a = b + 1;
        }
        return out + to.substr(a);
    };
    uintmax_t bytes = 0;
    std::error_code ec;
    for (const Game* g : list) {
        std::istringstream ss(slurp((dst / g->dataDir / "index.txt").string()));
        std::string line;
        while (std::getline(ss, line)) {
            std::vector<std::string> c;
            size_t a = 0, b;
            while ((b = line.find('\t', a)) != std::string::npos) c.push_back(line.substr(a, b - a)), a = b + 1;
            c.push_back(line.substr(a));
            if (c.size() >= 2 && c[1].rfind(g->dataDir + "/", 0) != 0 && !moved.count(c[1])) {
                std::string rel = c[1].substr(c[1].find('/') + 1), to = "shared/" + rel;
                // two games' files of one path that are not one file
                // (by the name in any case: a case-blind disk has one file for both)
                if (!taken.insert(lowerStr(to)).second) taken.insert(lowerStr(to = "shared/" + contentHash(c[1]) + "/" + rel));
                moved[c[1]] = spelled(to);
            }
            rows[g].push_back(std::move(c));
        }
    }
    // a folder an earlier pack left under another spelling takes this one (a case-blind disk has it under both names
    // and lists the old one)
    std::set<std::string> seen;
    auto spellOnDisk = [&](const std::string& dir) {
        for (size_t b = dir.find('/'); b != std::string::npos; b = dir.find('/', b + 1)) {
            std::string sub = dir.substr(0, b);
            if (!seen.insert(sub).second || !fs::is_directory(dst / sub, ec)) continue;
            std::string name = fs::path(sub).filename().string(), other;
            for (auto& e : fs::directory_iterator((dst / sub).parent_path(), ec)) {
                std::string n = e.path().filename().string();
                if (n == name) {
                    other.clear();
                    break;
                }
                if (lowerStr(n) == lowerStr(name)) other = n;
            }
            if (!other.empty()) fs::rename((dst / sub).parent_path() / other, dst / sub, ec);
        }
    };
    for (auto& [from, to] : moved) {
        spellOnDisk(to);
        fs::create_directories((dst / to).parent_path(), ec);
        bytes += fs::file_size(dst / from, ec);
        fs::rename(dst / from, dst / to, ec);
        if (ec) {
            std::fprintf(stderr, "assetpack: cannot move %s to %s: %s\n", from.c_str(), to.c_str(), ec.message().c_str());
            return 1;
        }
    }
    for (const Game* g : list) {
        std::string out;
        for (auto& c : rows[g]) {
            if (c.size() >= 2)
                if (auto m = moved.find(c[1]); m != moved.end()) c[1] = m->second;
            for (size_t i = 0; i < c.size(); i++) out += (i ? "\t" : "") + c[i];
            out += '\n';
        }
        if (slurp((dst / g->dataDir / "index.txt").string()) != out) spit(dst / g->dataDir / "index.txt", out);
    }
    if (fs::is_directory(dst / "shared", ec)) {
        // by the name in any case: on a case-blind disk a file moved to shared/Dane/.. lands in a shared/dane another
        // game made first, and its listed name is that folder's
        std::vector<fs::path> gone;
        for (auto it = fs::recursive_directory_iterator(dst / "shared"); it != fs::recursive_directory_iterator(); ++it)
            if (it->is_regular_file() && !taken.count(lowerStr(fs::relative(it->path(), dst).generic_string())))
                gone.push_back(it->path());
        for (auto& p : gone) fs::remove(p, ec);
    }
    std::printf("assetpack: %zu files in shared/, %.2f MB\n", moved.size(), mb(bytes));
    return 0;
}

// index.txt of a packed folder: logical path -> stored path
static std::map<std::string, std::string> readIndex(const fs::path& dst) {
    std::map<std::string, std::string> m;
    std::istringstream ss(slurp((dst / "index.txt").string()));
    std::string line;
    while (std::getline(ss, line)) {
        size_t t = line.find('\t');
        if (t == std::string::npos) continue;
        size_t t2 = line.find('\t', t + 1);
        m[line.substr(0, t)] = line.substr(t + 1, t2 == std::string::npos ? std::string::npos : t2 - t - 1);
    }
    return m;
}

// an ann's frames asked for in a shuffled order, each decoded the first time it is wanted,
// its base first (what AnnData::image does)
static std::vector<Bitmap> decodeShuffled(const AnnFile& a, uint32_t seed) {
    size_t n = a.images.size();
    std::vector<Bitmap> out(n);
    std::vector<bool> have(n);
    std::function<const Bitmap&(size_t)> get = [&](size_t i) -> const Bitmap& {
        if (!have[i]) {
            const PackedPixels& p = a.images[i].packed;
            bool based = p.webpBase >= 0 && (size_t)p.webpBase < i;
            out[i] = decodePixels(p, based ? &get((size_t)p.webpBase) : nullptr);
            have[i] = true;
        }
        return out[i];
    };
    std::vector<size_t> order(n);
    for (size_t i = 0; i < n; i++) order[i] = i;
    for (size_t i = n; i > 1; i--) {
        seed = seed * 1664525u + 1013904223u;
        std::swap(order[i - 1], order[seed % i]);
    }
    for (size_t i : order) get(i);
    return out;
}

// assetpack --verify GAME_DIR OUT_DIR: every img and ann of the game (by content) against its
// packed copy (by index.txt, which may name another path's identical copy), decoded both ways:
// same fields, same pixels and alpha in every frame, the packed frames in order and shuffled
static int verify(const fs::path& src, const fs::path& dst, int jobs, const Game& game) {
    std::vector<fs::path> files;
    for (auto it = fs::recursive_directory_iterator(src); it != fs::recursive_directory_iterator(); ++it)
        if (it->is_regular_file() && !skipped(fs::relative(it->path(), src))) files.push_back(it->path());
    auto index = readIndex(dst / game.dataDir);
    std::atomic<size_t> next{0}, images{0}, webp{0}, bad{0}, frames{0}, copies{0}, sounds{0}, soundsBad{0}, stubs{0};
    std::atomic<size_t> key{0}, same{0}, delta{0}, patches{0};
    std::atomic<int> chain{0};
    std::mutex mu;
    auto work = [&] {
        for (size_t i; (i = next++) < files.size();) {
            std::string a = slurp(files[i].string());
            if (lowerExt(files[i]) == ".wav") {
                // a sound: the packed copy decodes to the very sample count, rate and length
                fs::path rel = fs::relative(files[i], src);
                auto st = index.find(rel.generic_string());
                fs::path packed = st != index.end() ? dst / st->second
                                                    : dst / rel.parent_path() / (rel.stem().string() + ".ogg");
                std::string b = slurp(packed.string());
                WavPcm w, d;
                sounds++;
                bool okW = readWav(a, w), okD = !b.empty() && decodeCoded(b, d);
                std::string why;
                if (a.empty() != b.empty()) why = "empty on one side only";
                else if (a.empty()) continue;
                else if (!okW || !okD) why = "cannot be decoded";
                else if (d.rate != w.rate || d.frames() != w.frames())
                    why = std::to_string(w.frames()) + " frames at " + std::to_string(w.rate) + " became " +
                          std::to_string(d.frames()) + " at " + std::to_string(d.rate);
                else {
                    bloomoo::audio::Pcm pw, pd;
                    pw.rate = w.rate, pw.total = w.frames();
                    pd.rate = d.rate, pd.total = d.frames();
                    if (pw.durationMs() != pd.durationMs()) why = "another length in ms";
                }
                if (!why.empty()) {
                    soundsBad++;
                    std::lock_guard<std::mutex> lk(mu);
                    std::printf("verify: %s: %s\n", rel.generic_string().c_str(), why.c_str());
                }
                continue;
            }
            if (bloomoo::assetpack::imageKind(a) == bloomoo::assetpack::Kind::None) continue;
            images++;
            std::string rel = fs::relative(files[i], src).generic_string();
            auto st = index.find(rel);
            std::string stored = st == index.end() ? rel : st->second;
            if (stored != (game.dataDir.empty() ? rel : game.dataDir + "/" + rel)) copies++;
            std::string b = slurp((dst / stored).string());
            // a stub: its own bytes and the earlier copy's pixels, as the vfs joins them
            if (isWebpShared(b)) {
                auto o = index.find(webpSharedRef(b));
                auto j = o == index.end() ? std::nullopt : webpJoinShared(b, slurp((dst / o->second).string()));
                b = j ? *j : std::string();
                stubs++;
            }
            if (packedState(b) == 1) webp++;
            std::string why;
            bool ok = bloomoo::assetpack::sameDecode(a, b, &why);
            auto pb = ok ? loadAnn(b) : std::nullopt;
            if (pb) {
                auto inOrder = decodeAnnImages(*pb);
                auto shuffled = decodeShuffled(*pb, (uint32_t)i);
                for (size_t k = 0; k < inOrder.size() && ok; k++)
                    if (inOrder[k].px != shuffled[k].px || inOrder[k].alpha != shuffled[k].alpha ||
                        inOrder[k].w != shuffled[k].w || inOrder[k].h != shuffled[k].h)
                        ok = false, why = "frame " + std::to_string(k) + " differs when shuffled";
                auto m = bloomoo::assetpack::annModes(b);
                key += m.key, same += m.same, delta += m.delta, patches += m.patches;
                for (int c = chain; m.chain > c && !chain.compare_exchange_weak(c, m.chain);) {
                }
            }
            if (!ok) {
                bad++;
                std::lock_guard<std::mutex> lk(mu);
                std::printf("verify: %s differs: %s\n", rel.c_str(), why.c_str());
                continue;
            }
            if (auto ann = loadAnn(a)) frames += ann->images.size();
            else frames++;
        }
    };
    std::vector<std::thread> pool;
    for (int i = 0; i < std::max(1, jobs); i++) pool.emplace_back(work);
    for (auto& t : pool) t.join();
    std::printf("verify: %zu files, %zu images (%zu webp, %zu of them with an earlier game's pixels, %zu stored as another "
                "path's copy), %zu frames identical (in order and shuffled), %zu differ\n",
                files.size(), (size_t)images, (size_t)webp, (size_t)stubs, (size_t)copies, (size_t)frames, (size_t)bad);
    std::printf("verify: ann frames kept as key %zu, same %zu, delta %zu (%zu patches), longest chain %d\n",
                (size_t)key, (size_t)same, (size_t)delta, (size_t)patches, (int)chain);
    std::printf("verify: %zu sounds, %zu with the wav's sample count and length, %zu differ\n", (size_t)sounds,
                (size_t)(sounds - soundsBad), (size_t)soundsBad);
    return bad || soundsBad ? 1 : 0;
}

// assetpack --decode file.ogg out.wav: a packed sound back to a wav, the way the game decodes
// it (to listen to it next to the original)
static int decodeToWav(const std::string& in, const std::string& out) {
    WavPcm w;
    if (!decodeCoded(slurp(in), w)) {
        std::fprintf(stderr, "assetpack: %s is not a sound\n", in.c_str());
        return 1;
    }
    auto le = [](std::string& s, uint32_t v, int n) {
        for (int i = 0; i < n; i++) s += (char)(v >> (8 * i));
    };
    std::string d = "RIFF";
    uint32_t bytes = (uint32_t)(w.samples.size() * 2);
    le(d, 36 + bytes, 4);
    d += "WAVEfmt ";
    le(d, 16, 4);
    le(d, 1, 2);
    le(d, (uint32_t)w.channels, 2);
    le(d, (uint32_t)w.rate, 4);
    le(d, (uint32_t)(w.rate * w.channels * 2), 4);
    le(d, (uint32_t)(w.channels * 2), 2);
    le(d, 16, 2);
    d += "data";
    le(d, bytes, 4);
    d.append((const char*)w.samples.data(), bytes);
    if (!spit(out, d)) return 1;
    std::printf("%s: %d ch %d Hz, %zu frames (%.3f s)\n", out.c_str(), w.channels, w.rate, w.frames(),
                (double)w.frames() / w.rate);
    return 0;
}

// assetpack --decode-time OUT_DIR [manifest.txt]: one thread, every img and ann of a packed
// folder loaded and decoded as the game does it (all frames in order), and every ann frame
// decoded on its own from nothing (the worst a frame wanted out of turn costs); per file, and
// per scene of the manifest. cpu time, the least of three runs
static int decodeTime(const fs::path& dst, const fs::path& manifest) {
    // this thread's cpu time: what the decoding took, however busy the machine is
    struct clock {
        using duration = std::chrono::nanoseconds;
        static duration now() {
            timespec t;
            clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
            return duration((int64_t)t.tv_sec * 1000000000 + t.tv_nsec);
        }
    };
    auto ms = [](clock::duration d) { return std::chrono::duration<double, std::milli>(d).count(); };
    std::map<std::string, double> took;  // lower case logical -> ms
    std::map<std::string, double> once;  // stored -> ms
    double all = 0, worstAlone = 0, worstInOrder = 0;
    std::string aloneAt, inOrderAt;
    constexpr int kRuns = 3;
    for (auto& [logical, stored] : readIndex(dst)) {
        auto o = once.find(stored);
        if (o != once.end()) {
            took[lowerStr(logical)] = o->second;
            continue;
        }
        std::string d = slurp((dst / stored).string());
        double t = 1e30;
        bool img = isWebpImg(d) || d.compare(0, 3, "PIK") == 0;
        if (!img && loadAnn(d)) {
            std::vector<double> step;
            for (int r = 0; r < kRuns; r++) {
                auto t0 = clock::now();
                auto a = loadAnn(d);
                std::vector<Bitmap> f(a->images.size());
                step.resize(f.size(), 1e30);
                for (size_t i = 0; i < f.size(); i++) {
                    auto t1 = clock::now();
                    const PackedPixels& p = a->images[i].packed;
                    bool based = p.webpBase >= 0 && (size_t)p.webpBase < i;
                    f[i] = decodePixels(p, based ? &f[(size_t)p.webpBase] : nullptr);
                    step[i] = std::min(step[i], ms(clock::now() - t1));
                }
                t = std::min(t, ms(clock::now() - t0));
            }
            auto a = loadAnn(d);
            for (size_t i = 0; i < a->images.size(); i++) {
                if (step[i] > worstInOrder) worstInOrder = step[i], inOrderAt = stored + " frame " + std::to_string(i);
                double one = 1e30;
                for (int r = 0; r < kRuns; r++) {
                    auto t1 = clock::now();
                    auto b = decodeAnnImage(*a, i);
                    one = std::min(one, ms(clock::now() - t1));
                }
                if (one > worstAlone) worstAlone = one, aloneAt = stored + " frame " + std::to_string(i);
            }
        } else if (img && loadImg(d)) {
            for (int r = 0; r < kRuns; r++) {
                auto t0 = clock::now();
                auto m = loadImg(d);
                t = std::min(t, ms(clock::now() - t0));
            }
        } else {
            continue;
        }
        once[stored] = t;
        took[lowerStr(logical)] = t;
        all += t;
    }
    std::printf("decode: %zu files, %.0f ms in all\n", once.size(), all);
    std::printf("decode: worst ann frame in order %.2f ms (%s)\n", worstInOrder, inOrderAt.c_str());
    std::printf("decode: worst ann frame on its own %.2f ms (%s)\n", worstAlone, aloneAt.c_str());
    std::istringstream ms2(slurp(manifest.string()));
    std::string line;
    std::vector<std::pair<double, std::string>> scenes;
    while (std::getline(ms2, line)) {
        std::vector<std::string> c;
        size_t a = 0, b;
        while ((b = line.find('\t', a)) != std::string::npos) c.push_back(line.substr(a, b - a)), a = b + 1;
        c.push_back(line.substr(a));
        if (c.size() < 2 || c[0] != "scene") continue;
        double t = 0;
        for (size_t i = 2; i < c.size(); i++)
            if (auto it = took.find(c[i]); it != took.end()) t += it->second;
        scenes.push_back({t, c[1]});
    }
    if (scenes.empty()) return 0;
    std::sort(scenes.begin(), scenes.end());
    double sum = 0;
    for (auto& s : scenes) sum += s.first;
    std::printf("decode: %zu scenes, mean %.0f ms, median %.0f ms, slowest %s %.0f ms\n", scenes.size(),
                sum / (double)scenes.size(), scenes[scenes.size() / 2].first, scenes.back().second.c_str(),
                scenes.back().first);
    for (size_t i = scenes.size() >= 5 ? scenes.size() - 5 : 0; i < scenes.size(); i++)
        std::printf("decode:   %s %.0f ms\n", scenes[i].second.c_str(), scenes[i].first);
    return 0;
}

// assetpack --match-sounds GAME_DIR EARLIER_DIR[,EARLIER_DIR...] OUT.tsv [--jobs N]: for every wav of
// the game the wav of the others it sounds most like, with the numbers the choice goes by. a report
// only, nothing is packed
static int matchReport(const fs::path& src, const std::string& earlier, const fs::path& out, int jobs);

static const char kUsage[] =
    "usage: assetpack --src GAME_DIR --dst OUT_DIR [--game ID] [--jobs N] [--web [--zcache DIR]]\n"
    "                 [--no-packs | --packs-only] [--no-webp] [--share-pixels] [--webp-effort 0..9] [--webp-cache DIR]\n"
    "                 [--audio-cache DIR] [--vorbis] [--wav-snd wav.snd] [--match-from GAME=DIR]...\n"
    "       assetpack --verify GAME_DIR OUT_DIR [--game ID]\n"
    "       assetpack --match-sounds GAME_DIR EARLIER_DIR[,EARLIER_DIR...] OUT.tsv [--jobs N]\n"
    "       assetpack --preload-check GAME_DIR OUT_DIR [--game ID] [--manifest FILE] [--reads DIR] [--list]\n"
    "       assetpack --move-shared --dst DIR --games a,b\n"
    "       assetpack --wav-snd-check wav.snd WAVS_DIR\n"
    "       assetpack --decode file.ogg out.wav\n"
    "       assetpack --audio-eval GAME_DIR [--every N] [vorbis|opus|opus:KBPS[:HINT]...]\n"
    "       assetpack --decode-time OUT_DIR [manifest.txt]\n"
    "       assetpack --dump file.img|file.ann outprefix\n"
    "       assetpack -h | --help\n";

static const char kHelp[] =
    "\n"
    "packs a game folder for the runner: incremental and parallel; wav to ogg opus, img and ann to\n"
    "lossless webp. it stops when shared sounds differ from what they stand for.\n"
    "\n"
    "  --src DIR            the game folder\n"
    "  --dst DIR            the data folder to fill\n"
    "  --game ID            the game of games.tsv (default rikn)\n"
    "  --jobs N             worker threads (default: the cpu count)\n"
    "  --web                the web layout: packs, deflated pieces\n"
    "  --zcache DIR         where --web keeps each file's deflated piece\n"
    "  --no-packs           leave the start packs for a later --packs-only (--web)\n"
    "  --packs-only         only the manifest and the start packs of an already packed folder (--web)\n"
    "  --no-webp            leave img and ann as they are\n"
    "  --share-pixels       an img or ann whose frames an earlier game's copy has, other fields aside,\n"
    "                       keeps its own fields and takes those frames\n"
    "  --webp-effort N      libwebp's effort, 0 to 9\n"
    "  --webp-cache DIR     encoded frames by source hash and coder version\n"
    "  --audio-cache DIR    encoded sounds by source hash and coder version\n"
    "  --vorbis             code the sounds as vorbis, not opus\n"
    "  --wav-snd FILE       the sound archive, for a game that takes its sounds from it\n"
    "  --match-from G=DIR   an earlier game's folder, its sounds are shared when the same (games.tsv's\n"
    "                       sounds: match by the audio, exact by the format and samples); repeatable\n"
    "\n"
    "other jobs:\n"
    "  --verify             a packed folder against its game folder\n"
    "  --match-sounds       for every wav the other games' wav it sounds most like, as tsv (a report)\n"
    "  --preload-check      every scene: what its scripts can load against what the page fetches ahead for it\n"
    "                       (--manifest: a shipped manifest.txt's plan; --reads: a run's file logs; --list: each file)\n"
    "  --move-shared        files more than one game uses go to DIR/shared\n"
    "  --wav-snd-check      the archive's decoder against the installed wavs, byte for byte\n"
    "  --decode             one packed sound to a wav\n"
    "  --audio-eval         settings tried on the game's wavs (--every N: every Nth)\n"
    "  --decode-time        how long a packed folder takes to decode\n"
    "  --dump               one img or ann as pngs\n"
    "\n"
    "no environment variables; build.sh and buildweb.sh pass RIKN_DIR, RIKWA_DIR and WAVSND on as\n"
    "arguments.\n"
    "\n"
    "examples:\n"
    "  assetpack --src ../RiKN-Patched --game rikn --dst build/mac/data --wav-snd ../RiKN-Original/wavs/wav.snd\n"
    "  assetpack --verify ../RiKN-Patched build/mac/data --game rikn\n";

int main(int argc, char** argv) {
    for (int i = 1; i < argc; i++)
        if (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0) {
            std::fputs(kUsage, stdout);
            std::fputs(kHelp, stdout);
            return 0;
        }
    if (argc >= 6 && std::strcmp(argv[1], "--move-shared") == 0) return moveShared(argv[3], argv[5]);
    if (argc >= 5 && std::strcmp(argv[1], "--match-sounds") == 0) {
        int jobs = (int)std::thread::hardware_concurrency();
        for (int i = 5; i + 1 < argc; i++)
            if (std::strcmp(argv[i], "--jobs") == 0) jobs = std::atoi(argv[++i]);
        return matchReport(argv[2], argv[3], argv[4], jobs);
    }
    if (argc >= 4 && std::strcmp(argv[1], "--dump") == 0) return dump(argv[2], argv[3]);
    if (argc >= 3 && std::strcmp(argv[1], "--decode-time") == 0)
        return decodeTime(argv[2], argc >= 4 ? argv[3] : fs::path(argv[2]) / "manifest.txt");
    if (argc >= 4 && std::strcmp(argv[1], "--verify") == 0) {
        const Game* g = bloomoo::platform::findGame("rikn");
        for (int i = 4; i + 1 < argc; i++)
            if (std::strcmp(argv[i], "--game") == 0) g = bloomoo::platform::findGame(argv[++i]);
        if (!g) {
            std::fprintf(stderr, "assetpack: no such game\n");
            return 2;
        }
        return verify(argv[2], argv[3], (int)std::thread::hardware_concurrency(), *g);
    }
    if (argc >= 4 && std::strcmp(argv[1], "--preload-check") == 0) {
        const Game* g = bloomoo::platform::findGame("rikn");
        std::string manifest, reads;
        bool list = false;
        for (int i = 4; i < argc; i++) {
            if (std::strcmp(argv[i], "--game") == 0 && i + 1 < argc) g = bloomoo::platform::findGame(argv[++i]);
            else if (std::strcmp(argv[i], "--manifest") == 0 && i + 1 < argc) manifest = argv[++i];
            else if (std::strcmp(argv[i], "--reads") == 0 && i + 1 < argc) reads = argv[++i];
            else if (std::strcmp(argv[i], "--list") == 0) list = true;
        }
        if (!g) {
            std::fprintf(stderr, "assetpack: no such game\n");
            return 2;
        }
        return preloadCheck(argv[2], argv[3], *g, manifest, reads, list);
    }
    if (argc >= 4 && std::strcmp(argv[1], "--wav-snd-check") == 0) return wavSndCheck(argv[2], argv[3]);
    if (argc >= 4 && std::strcmp(argv[1], "--decode") == 0) return decodeToWav(argv[2], argv[3]);
    if (argc >= 3 && std::strcmp(argv[1], "--audio-eval") == 0) {
        int every = 1;
        std::vector<std::string> settings;
        for (int i = 3; i < argc; i++) {
            if (std::strcmp(argv[i], "--every") == 0 && i + 1 < argc) every = std::atoi(argv[++i]);
            else settings.push_back(argv[i]);
        }
        return audioEval(argv[2], every, (int)std::thread::hardware_concurrency(), settings);
    }
    std::string src, dst, zcache;
    int jobs = (int)std::thread::hardware_concurrency();
    bool web = false, noPacks = false, packsOnly = false;
    Recoding rc;
    AudioCoding ac;
    const Game* game = bloomoo::platform::findGame("rikn");
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--src" && i + 1 < argc) src = argv[++i];
        else if (a == "--dst" && i + 1 < argc) dst = argv[++i];
        else if (a == "--game" && i + 1 < argc) game = bloomoo::platform::findGame(argv[++i]);
        else if (a == "--jobs" && i + 1 < argc) jobs = std::atoi(argv[++i]);
        else if (a == "--web") web = true;
        else if (a == "--no-packs") noPacks = true;
        else if (a == "--packs-only") packsOnly = true;
        else if (a == "--zcache" && i + 1 < argc) zcache = argv[++i];
        else if (a == "--no-webp") rc.on = false;
        else if (a == "--share-pixels") rc.sharePixels = true;
        else if (a == "--webp-effort" && i + 1 < argc) rc.effort = std::atoi(argv[++i]);
        else if (a == "--webp-cache" && i + 1 < argc) rc.cache = argv[++i];
        else if (a == "--audio-cache" && i + 1 < argc) ac.cache = argv[++i];
        else if (a == "--match-from" && i + 1 < argc) {
            // ID=DIR
            std::string v = argv[++i];
            size_t eq = v.find('=');
            const Game* from = eq == std::string::npos ? nullptr : bloomoo::platform::findGame(v.substr(0, eq));
            if (!from) {
                std::fprintf(stderr, "assetpack: --match-from wants GAME=DIR, not %s\n", v.c_str());
                return 2;
            }
            ac.matchFrom.push_back({from, v.substr(eq + 1)});
        }
        else if (a == "--vorbis") ac.vorbis = true;
        else if (a == "--wav-snd" && i + 1 < argc) ac.wavSnd = argv[++i];
    }
    if (src.empty() || dst.empty() || !game) {
        std::fputs(kUsage, stderr);
        return 2;
    }
    if (packsOnly) return writeWebParts(src, dst, *game, zcache, jobs) ? 0 : 1;
    return pack(src, dst, jobs, web, zcache, rc, ac, *game, noPacks);
}

static std::vector<bloomoo::assetpack::MonoSound> decodeGameWavs(const fs::path& src, const std::string& namePrefix) {
    std::vector<bloomoo::assetpack::MonoSound> out;
    for (auto it = fs::recursive_directory_iterator(src); it != fs::recursive_directory_iterator(); ++it) {
        if (!it->is_regular_file() || lowerExt(it->path()) != ".wav") continue;
        fs::path rel = fs::relative(it->path(), src);
        if (skipped(rel)) continue;
        WavPcm w;
        std::string d = slurp(it->path().string());
        if (d.empty() || !readWav(d, w)) continue;
        auto m = bloomoo::assetpack::monoOf(rel.generic_string(), w);
        m.name = namePrefix + m.name;
        m.loops = bloomoo::assetpack::wavLoopChunks(d);
        out.push_back(std::move(m));
    }
    std::sort(out.begin(), out.end(), [](auto& a, auto& b) { return a.name < b.name; });
    return out;
}

static int matchReport(const fs::path& src, const std::string& earlier, const fs::path& out, int jobs) {
    // one folder: its wavs are named other:<path>; several: <folder name>:<path>
    std::vector<std::string> dirs;
    for (size_t a = 0, b; a <= earlier.size(); a = b + 1) {
        b = earlier.find(',', a);
        if (b == std::string::npos) b = earlier.size();
        if (b > a) dirs.push_back(earlier.substr(a, b - a));
    }
    std::vector<bloomoo::assetpack::MonoSound> theirs;
    for (auto& d : dirs) {
        auto one = decodeGameWavs(d, dirs.size() == 1 ? std::string("other:") : fs::path(d).filename().string() + ":");
        std::move(one.begin(), one.end(), std::back_inserter(theirs));
    }
    auto res = bloomoo::assetpack::matchSounds(decodeGameWavs(src), theirs, std::max(1, jobs));
    std::string t = kMatchHeader;
    size_t yes = 0;
    for (auto& m : res) {
        t += matchRow(m);
        yes += m.accepted;
    }
    spit(out, t);
    std::printf("assetpack: %zu wavs, %zu are the other's sound\n", res.size(), yes);
    return 0;
}
