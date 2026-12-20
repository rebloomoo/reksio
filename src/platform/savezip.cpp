#include "platform/savezip.h"

#include "platform/hostpath.h"
#include "platform/stateslots.h"

#include <zlib.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <set>

namespace fs = std::filesystem;

namespace bloomoo::platform::savezip {

const char* const kMark = ".bloomoo-game";
const char* const kPlay = ".bloomoo-play";
const char* const kStates = ".bloomoo-states";
const char* const kManifest = "bloomoo-data.json";
static const char* const kSettings = "settings.ini";
static const char* const kStats = "stats.ini";
static const char* const kAll = "all";

uint32_t crc32(const std::string& b) {
    return (uint32_t)::crc32(0L, (const Bytef*)b.data(), (uInt)b.size());
}

// raw deflate, zlib's default level as the browser's deflate-raw has it; "" when it fails
static std::string deflateRaw(const std::string& in) {
    z_stream z{};
    if (deflateInit2(&z, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY) != Z_OK) return {};
    std::string out(deflateBound(&z, (uLong)in.size()), '\0');
    z.next_in = (Bytef*)in.data();
    z.avail_in = (uInt)in.size();
    z.next_out = (Bytef*)out.data();
    z.avail_out = (uInt)out.size();
    int r = deflate(&z, Z_FINISH);
    size_t n = out.size() - z.avail_out;
    deflateEnd(&z);
    if (r != Z_STREAM_END) return {};
    out.resize(n);
    return out;
}

// at most size bytes out; false on anything broken or more than it says
static bool inflateRaw(const std::string& in, size_t size, std::string& out) {
    z_stream z{};
    if (inflateInit2(&z, -15) != Z_OK) return false;
    out.assign(size + 1, '\0');
    z.next_in = (Bytef*)in.data();
    z.avail_in = (uInt)in.size();
    z.next_out = (Bytef*)out.data();
    z.avail_out = (uInt)out.size();
    int r = inflate(&z, Z_FINISH);
    size_t n = out.size() - z.avail_out;
    inflateEnd(&z);
    if (r != Z_STREAM_END || n != size) return false;
    out.resize(n);
    return true;
}

static void dosTime(std::time_t t, uint16_t& time, uint16_t& date) {
    std::tm tm{};
    bool ok = t > 0;
#ifdef _WIN32
    ok = ok && localtime_s(&tm, &t) == 0;
#else
    ok = ok && localtime_r(&t, &tm);
#endif
    if (!ok || tm.tm_year + 1900 < 1980) {
        tm = {};
        tm.tm_year = 80, tm.tm_mon = 0, tm.tm_mday = 1;
    }
    time = (uint16_t)((tm.tm_hour << 11) | (tm.tm_min << 5) | (tm.tm_sec >> 1));
    date = (uint16_t)(((tm.tm_year + 1900 - 1980) << 9) | ((tm.tm_mon + 1) << 5) | tm.tm_mday);
}

static void u16(std::string& o, uint32_t x) {
    o += (char)(x & 0xff);
    o += (char)((x >> 8) & 0xff);
}
static void u32(std::string& o, uint32_t x) {
    u16(o, x & 0xffff);
    u16(o, x >> 16);
}

std::string writeZip(const std::vector<Entry>& entries, bool deflate) {
    struct F {
        const Entry* e;
        std::string z;
        bool stored;
        uint32_t crc, offset;
        uint16_t time, date;
    };
    std::vector<F> list;
    for (auto& e : entries) {
        F f{&e, {}, true, crc32(e.data), 0, 0, 0};
        if (deflate && !e.data.empty()) f.z = deflateRaw(e.data);
        f.stored = f.z.empty() || f.z.size() >= e.data.size();
        dosTime(e.date, f.time, f.date);
        list.push_back(std::move(f));
    }
    std::string out;
    for (auto& f : list) {
        const std::string& body = f.stored ? f.e->data : f.z;
        f.offset = (uint32_t)out.size();
        u32(out, 0x04034b50), u16(out, 20), u16(out, 0x0800), u16(out, f.stored ? 0 : 8), u16(out, f.time), u16(out, f.date);
        u32(out, f.crc), u32(out, (uint32_t)body.size()), u32(out, (uint32_t)f.e->data.size()), u16(out, (uint32_t)f.e->name.size()), u16(out, 0);
        out += f.e->name;
        out += body;
    }
    uint32_t cd = (uint32_t)out.size();
    for (auto& f : list) {
        const std::string& body = f.stored ? f.e->data : f.z;
        // made by unix (3), plain rw-r--r-- files
        u32(out, 0x02014b50), u16(out, 0x031e), u16(out, 20), u16(out, 0x0800), u16(out, f.stored ? 0 : 8), u16(out, f.time), u16(out, f.date);
        u32(out, f.crc), u32(out, (uint32_t)body.size()), u32(out, (uint32_t)f.e->data.size()), u16(out, (uint32_t)f.e->name.size()), u16(out, 0), u16(out, 0);
        u16(out, 0), u16(out, 0), u32(out, 0x81a4u << 16), u32(out, f.offset);
        out += f.e->name;
    }
    uint32_t cdSize = (uint32_t)out.size() - cd;
    u32(out, 0x06054b50), u16(out, 0), u16(out, 0), u16(out, (uint32_t)list.size()), u16(out, (uint32_t)list.size()), u32(out, cdSize), u32(out, cd), u16(out, 0);
    return out;
}

static uint32_t g16(const std::string& b, size_t o) { return (uint8_t)b[o] | ((uint8_t)b[o + 1] << 8); }
static uint32_t g32(const std::string& b, size_t o) { return g16(b, o) | (g16(b, o + 2) << 16); }

bool readZip(const std::string& buf, std::vector<Entry>& out, std::string& why) {
    out.clear();
    auto bad = [&](const std::string& w) {
        why = "not a usable zip file (" + w + ")";
        out.clear();
        return false;
    };
    size_t n = buf.size();
    const size_t maxOne = kMaxFile, maxAll = std::max(kMaxTotal, maxOne + kMaxFile);
    if (n < 22) return bad("too short");
    long eocd = -1;
    for (long i = (long)n - 22; i >= std::max(0L, (long)n - 22 - 65535); i--)
        if (g32(buf, (size_t)i) == 0x06054b50 && (size_t)i + 22 + g16(buf, (size_t)i + 20) <= n) {
            eocd = i;
            break;
        }
    if (eocd < 0) return bad("no end record, cut short?");
    size_t e = (size_t)eocd;
    uint32_t count = g16(buf, e + 10), cdSize = g32(buf, e + 12), cdOff = g32(buf, e + 16);
    if (g16(buf, e + 4) || g16(buf, e + 6)) return bad("split archive");
    if (count == 0xffff || cdSize == 0xffffffff || cdOff == 0xffffffff) return bad("zip64");
    if (count > kMaxEntries) return bad("too many files");
    if ((uint64_t)cdOff + cdSize > e) return bad("directory out of place");
    struct Raw {
        std::string name;
        uint32_t method, crc, size;
        size_t start, csize;
    };
    std::vector<Raw> list;
    uint64_t o = cdOff, total = 0, end = (uint64_t)cdOff + cdSize;
    for (uint32_t k = 0; k < count; k++) {
        if (o + 46 > end || g32(buf, o) != 0x02014b50) return bad("damaged directory");
        uint32_t flags = g16(buf, o + 8), method = g16(buf, o + 10), crc = g32(buf, o + 16);
        uint32_t csize = g32(buf, o + 20), size = g32(buf, o + 24);
        uint32_t nl = g16(buf, o + 28), xl = g16(buf, o + 30), cl = g16(buf, o + 32);
        uint32_t lo = g32(buf, o + 42);
        if (o + 46 + nl + xl + cl > end) return bad("damaged directory");
        std::string name = buf.substr(o + 46, nl);
        o += 46 + nl + xl + cl;
        if (flags & 1) return bad("encrypted");
        if (method != 0 && method != 8) return bad("unknown compression");
        if (size > maxOne || csize > maxOne) return bad("a file is too big");
        total += size;
        if (total > maxAll) return bad("too big");
        if (method == 0 && csize != size) return bad("damaged entry");
        if ((uint64_t)lo + 30 > cdOff || g32(buf, lo) != 0x04034b50) return bad("damaged entry");
        uint64_t start = (uint64_t)lo + 30 + g16(buf, lo + 26) + g16(buf, lo + 28);
        if (start + csize > cdOff) return bad("cut short");
        list.push_back({name, method, crc, size, (size_t)start, csize});
    }
    for (auto& r : list) {
        Entry en;
        en.name = r.name;
        en.dir = !r.name.empty() && r.name.back() == '/';
        std::string body = buf.substr(r.start, r.csize);
        bool ok = true;
        if (r.method == 0) en.data = std::move(body);
        else ok = inflateRaw(body, r.size, en.data);
        if (!ok || en.data.size() != r.size || crc32(en.data) != r.crc) return bad("damaged data in " + r.name);
        out.push_back(std::move(en));
    }
    return true;
}

std::string safePath(const std::string& name) {
    std::string p = name;
    std::replace(p.begin(), p.end(), '\\', '/');
    if (!p.empty() && p[0] == '/') return {};
    if (p.size() >= 2 && std::isalpha((unsigned char)p[0]) && p[1] == ':') return {};
    for (unsigned char c : p)
        if (c < 0x20) return {};
    std::vector<std::string> parts;
    size_t i = 0;
    while (i <= p.size()) {
        size_t j = p.find('/', i);
        if (j == std::string::npos) j = p.size();
        std::string s = p.substr(i, j - i);
        if (!s.empty() && s != ".") parts.push_back(s);
        i = j + 1;
    }
    if (parts.empty()) return {};
    std::string out;
    for (auto& s : parts) {
        if (s == ".." || s.find(':') != std::string::npos) return {};
        if (!out.empty()) out += '/';
        out += s;
    }
    return out;
}

bool junk(const std::string& path) {
    std::string base = path.substr(path.rfind('/') == std::string::npos ? 0 : path.rfind('/') + 1);
    return path == "__MACOSX" || path.rfind("__MACOSX/", 0) == 0 || base == ".DS_Store" || base.rfind("._", 0) == 0 || base == "Thumbs.db";
}

static std::string lower(std::string s) {
    for (auto& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}
static std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n\f\v"), b = s.find_last_not_of(" \t\r\n\f\v");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}
static bool alnum(const std::string& s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return std::isalnum((unsigned char)c); });
}

std::string zipGame(const std::string& fileName) {
    std::string l = lower(fileName);
    size_t d = l.find("-save");
    if (d == std::string::npos || d + 5 >= l.size() || (l[d + 5] != '-' && l[d + 5] != '.')) return {};
    std::string g = l.substr(0, d);
    // the first "-save" decides, as the web's /^([a-z0-9]+)-save[-.]/
    return alnum(g) && std::all_of(g.begin(), g.end(), [](char c) { return c < 0x80; }) ? g : std::string();
}

std::string zipName(std::time_t t, const std::string& game) { return (game.empty() ? "rikn" : game) + "-save-" + stateslots::stamp((int64_t)t) + ".zip"; }
std::string dataName(std::time_t t) { return "reksio-save-" + stateslots::stamp((int64_t)t) + ".zip"; }

static const Entry* named(const std::vector<Entry>& e, const std::string& n) {
    for (auto& x : e)
        if (safePath(x.name) == n) return &x;
    return nullptr;
}
bool isStateZip(const std::vector<Entry>& e) { return named(e, "state.json") && (named(e, "memory.bin") || named(e, "state.bin")); }
bool isDataZip(const std::vector<Entry>& e) { return named(e, kManifest) != nullptr; }
// an old rikn zip (the web's save box of 2026-10-29, b17d0c14: rikn's save folder zipped whole, before the mark of
// a36793b9), known by rikn's own files: its scripts write $COMMON\SAVE\GLOBAL_INFO.DTA (clssave.class), copy
// $COMMON\SAVE\SLOT_DEF.DTA to $COMMON\SAVE\SLOT<name>.DTA (menusloty.cnv) and keep their ini variables in Nemo.ini
// (bloomoo.ini INI=Nemo.ini). one of those is there, and nothing another game alone writes: another exe's ini at the
// top (rex5.ini, wehikul.ini, czarodzieje.ini, ufo.ini, template.ini) or rikwa's common/save_bd/
bool isOldRiknZip(const std::vector<Entry>& e) {
    if (named(e, kMark) || isStateZip(e) || isDataZip(e)) return false;
    std::vector<File> files;
    std::string why;
    if (!saveFiles(e, files, why)) return false;
    bool rikn = false;
    for (auto& f : files) {
        const std::string p = lower(f.path);
        for (const char* other : {"rex5.ini", "wehikul.ini", "czarodzieje.ini", "ufo.ini", "template.ini"})
            if (p == other) return false;
        if (p.rfind("common/save_bd/", 0) == 0) return false;
        const bool slot = p.rfind("common/save/slot", 0) == 0 && p.size() > 20 && p.compare(p.size() - 4, 4, ".dta") == 0 &&
                          p.find('/', 12) == std::string::npos;
        if (p == "nemo.ini" || p == "common/save/global_info.dta" || slot) rikn = true;
    }
    return rikn;
}

bool isGameZip(const std::vector<Entry>& e) {
    if (isStateZip(e) || isDataZip(e)) return false;
    if (!named(e, kMark)) return isOldRiknZip(e);
    std::vector<File> files;
    std::string why;
    return saveFiles(e, files, why);
}
std::string markedGame(const std::vector<Entry>& e) {
    if (const Entry* m = named(e, kMark)) return trim(m->data);
    return isOldRiknZip(e) ? "rikn" : std::string();
}

bool zipIsFor(const std::vector<Entry>& e, const std::string& fileName, const std::string& game) {
    if (const Entry* m = named(e, kMark)) return trim(m->data) == game;
    std::string said = zipGame(fileName);
    return !said.empty() ? said == game : game == "rikn";
}

static bool noTwice(const std::vector<File>& out, std::string& why) {
    std::set<std::string> seen;
    for (auto& f : out)
        if (!seen.insert(lower(f.path)).second) {
            why = "not a save: \"" + f.path + "\" twice";
            return false;
        }
    return true;
}

bool saveFiles(const std::vector<Entry>& e, std::vector<File>& out, std::string& why) {
    out.clear();
    for (auto& x : e) {
        std::string p = safePath(x.name);
        if (p.empty()) {
            why = "not a save: unsafe path \"" + x.name + "\"";
            out.clear();
            return false;
        }
        if (x.dir || junk(p) || p == kMark || notASave(p)) continue;
        out.push_back({p, x.data, x.date});
    }
    if (!out.empty()) {
        std::string top = out[0].path.substr(0, out[0].path.find('/'));
        size_t d = lower(top).find("-save");
        bool named = d != std::string::npos && d > 0 && alnum(top.substr(0, d));
        if (named && std::all_of(out.begin(), out.end(), [&](const File& f) { return f.path.rfind(top + "/", 0) == 0; }))
            for (auto& f : out) f.path = f.path.substr(top.size() + 1);
    }
    if (out.empty()) {
        why = "no save files in this zip";
        return false;
    }
    if (!noTwice(out, why)) {
        out.clear();
        return false;
    }
    return true;
}

bool notASave(const std::string& path) {
    return path == kPlay || path == kStates || path.rfind(std::string(kStates) + "/", 0) == 0;
}

// a slot's name in a zip: "<x>.zip", no folder, no dot first
static bool stateName(const std::string& n) {
    return n.size() > 4 && n.compare(n.size() - 4, 4, ".zip") == 0 && n.find('/') == std::string::npos && n[0] != '.';
}

GameStates statesOf(const std::vector<Entry>& e, const std::string& prefix) {
    GameStates out;
    const std::string dir = prefix + kStates, head = dir + "/";
    for (auto& x : e) {
        const std::string p = safePath(x.name);
        if (p == dir) out.has = out.has || x.dir;
        else if (p.rfind(head, 0) == 0 && !x.dir) {
            const std::string n = p.substr(head.size());
            if (stateName(n)) out.files.push_back({n, x.data, x.date});
        }
    }
    // a slot is there: its folder is
    if (!out.files.empty()) out.has = true;
    return out;
}

static void putStates(std::vector<Entry>& e, const std::string& prefix, const std::vector<File>& files, std::time_t now) {
    e.push_back({prefix + kStates + "/", std::string(), now, true});
    for (auto& f : files) e.push_back({prefix + kStates + "/" + f.path, f.data, f.date, false});
}

std::string playText(const GamePlay& p) {
    return "played=" + std::to_string(p.seconds) + "\nlastPlayed=" + std::to_string(p.last) + "\n";
}

GamePlay playOf(const std::vector<Entry>& e) {
    GamePlay out;
    const Entry* f = named(e, kPlay);
    if (!f || f->data.size() > 4096) return out;
    bool seconds = false, last = false;
    size_t i = 0;
    while (i < f->data.size()) {
        size_t j = f->data.find('\n', i);
        if (j == std::string::npos) j = f->data.size();
        std::string l = trim(f->data.substr(i, j - i));
        i = j + 1;
        const size_t eq = l.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = trim(l.substr(0, eq)), v = trim(l.substr(eq + 1));
        if (v.empty() || v.size() > 18 || !std::all_of(v.begin(), v.end(), [](char c) { return c >= '0' && c <= '9'; })) return GamePlay{};
        if (k == "played") out.seconds = std::stoll(v), seconds = true;
        else if (k == "lastPlayed") out.last = std::stoll(v), last = true;
    }
    out.has = seconds && last;
    if (!out.has) out = GamePlay{};
    return out;
}

std::string packGame(const std::vector<File>& files, const std::string& game, std::time_t now, const GamePlay& play,
                     const GameStates* states) {
    std::vector<Entry> e;
    // (a play record or states an older build left in the folder are no saves)
    for (auto& f : files)
        if (!notASave(f.path)) e.push_back({f.path, f.data, f.date, false});
    e.push_back({kMark, game, now, false});
    if (play.has) e.push_back({kPlay, playText(play), now, false});
    if (states) putStates(e, "", states->files, now);
    return writeZip(e);
}

// --- the manifest: a small json reader for what it holds (an object of strings, numbers, true, false, null and
// arrays of them)
namespace {
struct JsonIn {
    const std::string& s;
    size_t i = 0;
    int depth = 0;
    void ws() {
        while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) i++;
    }
    bool str(std::string& out) {
        if (i >= s.size() || s[i] != '"') return false;
        i++;
        while (i < s.size() && s[i] != '"') {
            char c = s[i++];
            if ((unsigned char)c < 0x20) return false;
            if (c == '\\') {
                if (i >= s.size()) return false;
                char x = s[i++];
                if (x == 'n') c = '\n';
                else if (x == 't') c = '\t';
                else if (x == 'r') c = '\r';
                else if (x == 'b') c = '\b';
                else if (x == 'f') c = '\f';
                else if (x == '"' || x == '\\' || x == '/') c = x;
                else if (x == 'u') {
                    // only the plain ascii ones: the manifest's names are ascii
                    if (i + 4 > s.size()) return false;
                    unsigned v = (unsigned)std::strtoul(s.substr(i, 4).c_str(), nullptr, 16);
                    i += 4;
                    if (v >= 0x80) return false;
                    c = (char)v;
                } else return false;
            }
            out += c;
        }
        if (i >= s.size()) return false;
        i++;
        return true;
    }
    bool value(Json& v) {
        if (++depth > 16) return false;
        ws();
        if (i >= s.size()) return false;
        char c = s[i];
        bool ok = true;
        if (c == '"') v.kind = Json::Str, ok = str(v.str);
        else if (c == '{') {
            v.kind = Json::Obj;
            i++;
            ws();
            if (i < s.size() && s[i] == '}') i++;
            else
                for (;;) {
                    ws();
                    std::string k;
                    if (!str(k)) return false;
                    ws();
                    if (i >= s.size() || s[i++] != ':') return false;
                    Json x;
                    if (!value(x)) return false;
                    v.obj[k] = std::move(x);
                    ws();
                    if (i < s.size() && s[i] == ',') { i++; continue; }
                    if (i < s.size() && s[i] == '}') { i++; break; }
                    return false;
                }
        } else if (c == '[') {
            v.kind = Json::Arr;
            i++;
            ws();
            if (i < s.size() && s[i] == ']') i++;
            else
                for (;;) {
                    Json x;
                    if (!value(x)) return false;
                    v.arr.push_back(std::move(x));
                    ws();
                    if (i < s.size() && s[i] == ',') { i++; continue; }
                    if (i < s.size() && s[i] == ']') { i++; break; }
                    return false;
                }
        } else if (s.compare(i, 4, "true") == 0) v.kind = Json::Bool, v.num = 1, i += 4;
        else if (s.compare(i, 5, "false") == 0) v.kind = Json::Bool, i += 5;
        else if (s.compare(i, 4, "null") == 0) i += 4;
        else if (c == '-' || std::isdigit((unsigned char)c)) {
            char* end = nullptr;
            v.kind = Json::Num;
            v.num = std::strtod(s.c_str() + i, &end);
            if (end == s.c_str() + i) return false;
            i = (size_t)(end - s.c_str());
        } else return false;
        depth--;
        return ok;
    }
};
}

bool parseJson(const std::string& text, Json& out) {
    JsonIn in{text};
    if (!in.value(out)) return false;
    in.ws();
    return in.i == text.size();
}

// a settings file of the zip: key=value lines of plain text
static bool iniText(const std::string& t) {
    for (unsigned char c : t)
        if (c == 0 || (c < 0x20 && c != '\n' && c != '\r' && c != '\t')) return false;
    return true;
}

static bool readDataZip(const std::vector<Entry>& e, const std::vector<std::string>& known, Data& out, std::string& why) {
    auto bad = [&](const std::string& w) {
        why = "not a usable data zip (" + w + ")";
        return false;
    };
    Json m;
    JsonIn in{named(e, kManifest)->data};
    if (!in.value(m) || m.kind != Json::Obj) return bad("its manifest is no json");
    in.ws();
    if (in.i != in.s.size()) return bad("its manifest is no json");
    auto f = m.obj.find("format"), v = m.obj.find("version"), g = m.obj.find("games");
    if (f == m.obj.end() || f->second.kind != Json::Str || f->second.str != "bloomoo-data") return bad("its manifest is not bloomoo's");
    if (v == m.obj.end() || v->second.kind != Json::Num) return bad("its manifest has no version");
    if (v->second.num > kDataVersion) return bad("made by a newer version");
    if (v->second.num != kDataVersion) return bad("unknown version");
    if (g == m.obj.end() || g->second.kind != Json::Arr) return bad("its manifest lists no games");
    std::set<std::string> games, discs;
    for (auto& x : g->second.arr) {
        if (x.kind != Json::Str || !alnum(x.str) || lower(x.str) != x.str) return bad("a game's name in the manifest");
        if (!games.insert(x.str).second) return bad("a game twice in the manifest");
    }
    // the discs' own folders, when there are any
    if (auto ds = m.obj.find("discs"); ds != m.obj.end()) {
        if (ds->second.kind != Json::Arr) return bad("its manifest's discs");
        for (auto& x : ds->second.arr) {
            std::string dg, tag;
            if (x.kind != Json::Str || !discFolder(x.str, dg, tag)) return bad("a disc's name in the manifest");
            if (!discs.insert(x.str).second) return bad("a disc twice in the manifest");
        }
    }
    const Entry* mark = named(e, kMark);
    if (mark && trim(mark->data) != kAll) return bad("its mark");
    std::map<std::string, std::vector<File>> files, discFiles, stateFiles;
    for (auto& g2 : games) files[g2];
    for (auto& d2 : discs) discFiles[d2];
    bool settings = false, stats = false;
    for (auto& x : e) {
        std::string p = safePath(x.name);
        if (p.empty()) return bad("unsafe path \"" + x.name + "\"");
        // a folder's states (its own entry: the slots replaced, by none too)
        if (p.rfind("saves/", 0) == 0) {
            const std::string rest = p.substr(6);
            const size_t sl = rest.find('/');
            if (sl != std::string::npos) {
                const std::string key = rest.substr(0, sl), sub = rest.substr(sl + 1);
                if (sub == kStates || sub.rfind(std::string(kStates) + "/", 0) == 0) {
                    if (!games.count(key) && !discs.count(key)) return bad("states of " + key + ", which the manifest does not list");
                    auto& list = stateFiles[key];
                    if (!x.dir && sub != kStates) {
                        const std::string n = sub.substr(std::string(kStates).size() + 1);
                        if (!stateName(n)) return bad("\"" + p + "\" is no state's name");
                        list.push_back({n, x.data, x.date});
                    }
                    continue;
                }
            }
        }
        if (x.dir || junk(p)) continue;
        if (p == kMark || p == kManifest) continue;
        if (p == kSettings || p == kStats) {
            if (!iniText(x.data)) return bad(p + " is not text");
            (p == kSettings ? out.settings : out.stats) = x.data;
            (p == kSettings ? settings : stats) = true;
            continue;
        }
        if (p.rfind("saves/", 0) != 0) return bad("\"" + p + "\" is not part of it");
        std::string rest = p.substr(6);
        size_t sl = rest.find('/');
        if (sl == std::string::npos) return bad("\"" + p + "\" is in no game's folder");
        std::string game = rest.substr(0, sl);
        if (discs.count(game)) {
            discFiles[game].push_back({rest.substr(sl + 1), x.data, x.date});
            continue;
        }
        if (!games.count(game)) return bad("saves of " + game + ", which the manifest does not list");
        files[game].push_back({rest.substr(sl + 1), x.data, x.date});
    }
    if (!settings) return bad("no settings.ini");
    if (!stats) return bad("no stats.ini");
    for (auto& [game, list] : files)
        if (!noTwice(list, why)) return false;
    for (auto& [disc, list] : discFiles)
        if (!noTwice(list, why)) return false;
    out.hasSettings = true;
    for (auto& [key, list] : stateFiles) {
        std::string dg, tag;
        const std::string g = discFolder(key, dg, tag) ? dg : key;
        if (std::find(known.begin(), known.end(), g) != known.end()) out.states[key] = std::move(list);
    }
    for (auto& [game, list] : files)
        if (std::find(known.begin(), known.end(), game) != known.end()) out.games[game] = std::move(list);
    for (auto& [disc, list] : discFiles) {
        std::string dg, tag;
        discFolder(disc, dg, tag);
        if (std::find(known.begin(), known.end(), dg) != known.end()) out.discs[disc] = std::move(list);
    }
    return true;
}

bool readGame(const std::string& buf, const std::string& fileName, const std::string& game, std::vector<File>& out, std::string& why,
              GamePlay* play, GameStates* states) {
    out.clear();
    if (play) *play = GamePlay{};
    if (states) *states = GameStates{};
    if (buf.size() > kMaxTotal) {
        why = "That file is too big to be a save.";
        return false;
    }
    std::vector<Entry> e;
    if (!readZip(buf, e, why)) return false;
    if (isStateZip(e)) {
        why = "that is a state: hold \"Load state\" to load it.";
        return false;
    }
    if (isDataZip(e)) {
        if (!kGameLoadTakesAllData) {
            why = "that is an all-data save: load it with \"load all data\" in the settings.";
            return false;
        }
        Data d;
        if (!readDataZip(e, {game}, d, why)) return false;
        auto it = d.games.find(game);
        if (it == d.games.end() || it->second.empty()) {
            why = "that zip has no saves of this game.";
            return false;
        }
        out = std::move(it->second);
        if (states)
            if (auto st = d.states.find(game); st != d.states.end()) *states = {true, std::move(st->second)};
        return true;
    }
    if (!zipIsFor(e, fileName, game)) {
        why = "that is a save of another game.";
        return false;
    }
    if (!saveFiles(e, out, why)) return false;
    if (play) *play = playOf(e);
    if (states) *states = statesOf(e, "");
    return true;
}

std::string packData(const std::vector<std::pair<std::string, std::vector<File>>>& games, const std::string& settings,
                     const std::string& stats, std::time_t now, const std::vector<std::pair<std::string, std::vector<File>>>& discs,
                     const std::map<std::string, std::vector<File>>& states) {
    std::string list, discList;
    for (auto& [g, f] : games) list += (list.empty() ? "\"" : ",\"") + g + "\"";
    for (auto& [d, f] : discs) discList += (discList.empty() ? "\"" : ",\"") + d + "\"";
    std::vector<Entry> e;
    e.push_back({kMark, kAll, now, false});
    e.push_back({kManifest, "{\"format\":\"bloomoo-data\",\"version\":" + std::to_string(kDataVersion) + ",\"games\":[" + list + "]" +
                                (discs.empty() ? std::string() : ",\"discs\":[" + discList + "]") + "}",
                 now, false});
    e.push_back({kSettings, settings, now, false});
    e.push_back({kStats, stats, now, false});
    for (auto& [g, files] : games)
        for (auto& f : files)
            if (!notASave(f.path)) e.push_back({"saves/" + g + "/" + f.path, f.data, f.date, false});
    for (auto& [d, files] : discs)
        for (auto& f : files)
            if (!notASave(f.path)) e.push_back({"saves/" + d + "/" + f.path, f.data, f.date, false});
    // each game's and disc's slots in its folder (the listed ones only)
    for (auto& [k, files] : states) {
        const bool listed = std::any_of(games.begin(), games.end(), [&](auto& g) { return g.first == k; }) ||
                            std::any_of(discs.begin(), discs.end(), [&](auto& d) { return d.first == k; });
        if (listed) putStates(e, "saves/" + k + "/", files, now);
    }
    return writeZip(e);
}

bool discFolder(const std::string& name, std::string& game, std::string& tag) {
    const size_t at = name.find("-disc-");
    if (at == std::string::npos) return false;
    game = name.substr(0, at);
    tag = name.substr(at + 6);
    if (!alnum(game) || lower(game) != game || tag.empty()) return false;
    return std::all_of(tag.begin(), tag.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || c == '-'; });
}

bool readData(const std::string& buf, const std::string& fileName, const std::vector<std::string>& known, Data& out, std::string& why) {
    (void)fileName;
    out = Data{};
    if (buf.size() > kMaxTotal) {
        why = "That file is too big.";
        return false;
    }
    std::vector<Entry> e;
    if (!readZip(buf, e, why)) return false;
    // an all data zip, known by its manifest (whatever the file is called: an older bloomoo-data- one too), or a
    // game's own zip: that game's saves only, nothing else of it touched. a state, anything else:
    // refused, nothing written
    if (!isDataZip(e)) {
        if (isStateZip(e) || !isGameZip(e)) {
            why = "that is not an all-data save: its manifest is missing.";
            return false;
        }
        const std::string game = markedGame(e);
        if (std::find(known.begin(), known.end(), game) == known.end()) {
            why = "that is a save of a game this build does not have.";
            return false;
        }
        std::vector<File> files;
        if (!saveFiles(e, files, why)) return false;
        out.games[game] = std::move(files);
        out.only = game;
        out.oldRikn = !named(e, kMark);
        out.play = playOf(e);
        if (GameStates st = statesOf(e, ""); st.has) out.states[game] = std::move(st.files);
        return true;
    }
    Data d;
    if (!readDataZip(e, known, d, why)) return false;
    out = std::move(d);
    return true;
}

std::string shortWhy(const std::string& m) {
    auto has = [&](const char* s) { return m.find(s) != std::string::npos; };
    if (has("not an all-data save")) return "not an all-data save";
    if (has("is an all-data save")) return "an all-data save";
    if (has("another game") || has("does not have")) return "save of another game";
    if (has("no saves of this game")) return "no saves of this game";
    if (has("newer version")) return "made by a newer version";
    if (has("state")) return "a state, not a save";
    if (has("too big")) return "too big for a save";
    if (has("could not write")) return "could not write it";
    if (has("did not store")) return "not stored, try again";
    if (has("could not read")) return "could not read it";
    if (has("data zip")) return "not a data zip";
    return "not a save";
}

void splitSettings(const std::string& text, std::string& settings, std::string& stats) {
    settings.clear(), stats.clear();
    size_t i = 0;
    while (i < text.size()) {
        size_t j = text.find('\n', i);
        if (j == std::string::npos) j = text.size();
        std::string l = text.substr(i, j - i);
        if (!l.empty()) (l.rfind("played.", 0) == 0 || l.rfind("lastPlayed.", 0) == 0 ? stats : settings) += l + "\n";
        i = j + 1;
    }
}

std::vector<File> folderFiles(const std::string& dir) {
    std::vector<File> out;
    std::error_code ec;
    const fs::path top = hostFsPath(dir);
    if (!fs::is_directory(top, ec)) return out;
    for (auto it = fs::recursive_directory_iterator(top, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        File f;
        f.path = hostPathGeneric(fs::relative(it->path(), top, ec));
        if (ec || !readFile(hostPathText(it->path()), f.data, kMaxFile * 4)) continue;
        hostFileDate(hostPathText(it->path()), f.date);
        out.push_back(std::move(f));
    }
    std::sort(out.begin(), out.end(), [](const File& a, const File& b) { return a.path < b.path; });
    return out;
}

bool readFile(const std::string& path, std::string& data, size_t max) {
    data.clear();
    FILE* f = openHostFile(path, "rb");
    if (!f) return false;
    char buf[65536];
    size_t n;
    bool ok = true;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) {
        data.append(buf, n);
        if (data.size() > max) {
            ok = false;
            break;
        }
    }
    ok = ok && !std::ferror(f);
    std::fclose(f);
    return ok;
}

bool writeFile(const std::string& path, const std::string& data) {
    std::string tmp = path + ".tmp";
    FILE* f = openHostFile(tmp, "wb");
    if (!f) return false;
    bool ok = std::fwrite(data.data(), 1, data.size(), f) == data.size();
    ok = std::fclose(f) == 0 && ok;
    std::error_code ec;
    if (ok) fs::rename(hostFsPath(tmp), hostFsPath(path), ec);
    if (!ok || ec) {
        fs::remove(hostFsPath(tmp), ec);
        return false;
    }
    return true;
}

static bool putFolder(const std::string& dir, const std::vector<File>& files) {
    std::error_code ec;
    const fs::path top = hostFsPath(dir);
    fs::create_directories(top, ec);
    if (ec) return false;
    for (auto& e : fs::directory_iterator(top, ec)) {
        fs::remove_all(e.path(), ec);
        if (ec) return false;
    }
    for (auto& f : files) {
        fs::path p = top / hostFsPath(f.path);
        fs::create_directories(p.parent_path(), ec);
        if (ec) return false;
        FILE* o = openHostFile(hostPathText(p), "wb");
        if (!o) return false;
        bool ok = std::fwrite(f.data.data(), 1, f.data.size(), o) == f.data.size();
        if (std::fclose(o) != 0 || !ok) return false;
        if (f.date > 0) {
            fs::file_time_type t = fs::file_time_type::clock::now() -
                                   std::chrono::duration_cast<fs::file_time_type::duration>(std::chrono::seconds(std::time(nullptr) - f.date));
            fs::last_write_time(p, t, ec);
            ec.clear();
        }
    }
    return true;
}

bool replaceFolder(const std::string& dir, const std::vector<File>& files, std::string& why) {
    // nothing changes on disk before the old ones are read; they come back when the new ones cannot be written
    std::vector<File> old = folderFiles(dir);
    if (putFolder(dir, files)) return true;
    putFolder(dir, old);
    why = "could not write the saves";
    return false;
}

}
