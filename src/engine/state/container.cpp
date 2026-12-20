#include "engine/state/container.h"

#include "platform/savezip.h"
#include "platform/vfs.h"

#include <cstdio>
#include <mutex>
#include <unordered_map>

namespace bloomoo::engine::state {

namespace {
const char kMagic[4] = {'B', 'M', 'S', 'T'};
const char* const kJsonName = "state.json";
const char* const kBinName = "state.bin";
const char* const kThumbName = "thumb.webp";
const char* const kCursorName = "cursor.webp";
const char* const kScreenshotName = "screenshot.webp";
// the page's memory image of before (an older build's save box; web/saves.js isStateZip knows it to refuse it)
const char* const kImageName = "memory.bin";

std::string jsonStr(const std::string& s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') o += '\\', o += (char)c;
        else if (c < 0x20 || c >= 0x7f) {
            // the reader takes plain ascii only: anything else is left out of the list's text
            o += '?';
        } else o += (char)c;
    }
    return o + "\"";
}
}

std::string tagName(uint32_t tag) {
    std::string s;
    for (int i = 0; i < 4; i++) {
        char c = (char)((tag >> (8 * i)) & (i == 3 ? 0x7f : 0xff));
        s += c >= 0x20 && c < 0x7f ? c : '?';
    }
    return s;
}

std::vector<uint8_t> packBin(const std::vector<Section>& sections) {
    Writer w;
    w.raw(kMagic, 4);
    w.u32(kFormat);
    for (auto& s : sections) {
        w.u32(s.tag | (s.optional ? kOptional : 0));
        w.u32(s.version);
        w.u64(s.data.size());
        w.raw(s.data.data(), s.data.size());
    }
    return std::move(w.b);
}

bool parseBin(const std::vector<uint8_t>& bin, std::vector<Section>& out, Refusal& why) {
    out.clear();
    if (bin.size() < 8 || std::memcmp(bin.data(), kMagic, 4) != 0) return why.set(Refusal::Corrupt, "this is not a save state");
    Reader r(bin);
    r.at = 4;
    uint32_t format = r.u32();
    if (format == 0) return why.set(Refusal::Corrupt, "this is not a save state");
    if (format > kFormat)
        return why.set(Refusal::Newer, "this state is of form " + std::to_string(format) + ", newer than this build's " + std::to_string(kFormat));
    while (r.left() > 0) {
        Section s;
        uint32_t tag = r.u32();
        s.optional = (tag & kOptional) != 0;
        s.tag = tag & ~kOptional;
        s.version = r.u32();
        uint64_t n = r.u64();
        if (r.bad || n > r.left()) return why.set(Refusal::Corrupt, "the state is cut short");
        s.data.assign(bin.begin() + (long)r.at, bin.begin() + (long)(r.at + n));
        r.at += (size_t)n;
        out.push_back(std::move(s));
    }
    if (r.bad) return why.set(Refusal::Corrupt, "the state is cut short");
    return true;
}

const Section* File::find(uint32_t tag) const {
    for (auto& s : sections)
        if (s.tag == tag) return &s;
    return nullptr;
}

std::string metaJson(const Meta& m) {
    std::string j = "{";
    j += "\"format\":" + std::to_string(m.format);
    j += ",\"game\":" + jsonStr(m.game);
    j += ",\"build\":" + jsonStr(m.build);
    j += ",\"engineVersion\":" + jsonStr(m.engineVersion);
    j += ",\"savedAt\":" + std::to_string(m.savedAt);
    j += ",\"scene\":" + jsonStr(m.scene);
    j += ",\"gameMs\":" + std::to_string(m.gameMs);
    j += ",\"passCount\":" + std::to_string(m.passCount);
    if (!m.release.empty()) j += ",\"release\":" + jsonStr(m.release);
    if (m.hasMouse) j += ",\"mouseX\":" + std::to_string(m.mouseX) + ",\"mouseY\":" + std::to_string(m.mouseY);
    if (m.hasCursor)
        j += ",\"cursorX\":" + std::to_string(m.cursorX) + ",\"cursorY\":" + std::to_string(m.cursorY) + ",\"cursorHotX\":" + std::to_string(m.cursorHotX) +
             ",\"cursorHotY\":" + std::to_string(m.cursorHotY);
    return j + "}";
}

std::string packZip(const File& f, bool deflate) {
    using platform::savezip::Entry;
    std::vector<Entry> e;
    std::time_t at = (std::time_t)f.meta.savedAt;
    e.push_back({kJsonName, metaJson(f.meta), at, false});
    std::vector<uint8_t> bin = packBin(f.sections);
    e.push_back({kBinName, std::string(bin.begin(), bin.end()), at, false});
    if (!f.thumb.empty()) e.push_back({kThumbName, f.thumb, at, false});
    if (!f.cursor.empty() && f.meta.hasCursor) e.push_back({kCursorName, f.cursor, at, false});
    if (!f.screenshot.empty()) e.push_back({kScreenshotName, f.screenshot, at, false});
    if (f.hasSaves) {
        e.push_back({"saves/", "", at, true});
        for (auto& [path, data] : f.saves) e.push_back({"saves/" + path, data, at, false});
    }
    return platform::savezip::writeZip(e, deflate);
}

bool readZip(const std::string& zip, const std::string& game, File& out, Refusal& why) {
    using namespace platform::savezip;
    out = File();
    std::vector<Entry> entries;
    std::string zipWhy;
    if (!platform::savezip::readZip(zip, entries, zipWhy)) return why.set(Refusal::Corrupt, "this is not a save state: " + zipWhy);
    const Entry *json = nullptr, *bin = nullptr, *thumb = nullptr, *image = nullptr, *cursor = nullptr, *screenshot = nullptr;
    for (auto& e : entries) {
        if (e.name == kJsonName) json = &e;
        else if (e.name == kBinName) bin = &e;
        else if (e.name == kThumbName) thumb = &e;
        else if (e.name == kCursorName) cursor = &e;
        else if (e.name == kScreenshotName) screenshot = &e;
        else if (e.name == kImageName) image = &e;
        else if (e.name.rfind("saves/", 0) == 0) {
            out.hasSaves = true;
            if (!e.dir && e.name.size() > 6) out.saves.push_back({e.name.substr(6), e.data});
        }
    }
    if (!json) return why.set(Refusal::Corrupt, "this is not a save state");
    Json j;
    if (!parseJson(json->data, j) || j.kind != Json::Obj) return why.set(Refusal::Corrupt, "this is not a save state: its state.json does not read");
    auto str = [&](const char* k) {
        auto it = j.obj.find(k);
        return it != j.obj.end() && it->second.kind == Json::Str ? it->second.str : std::string();
    };
    auto num = [&](const char* k) {
        auto it = j.obj.find(k);
        return it != j.obj.end() && it->second.kind == Json::Num ? it->second.num : 0.0;
    };
    // the images of before record no format
    if (j.obj.find("format") == j.obj.end() || (image && !bin))
        return why.set(Refusal::OldImage, "this state is from an older build and cannot be loaded");
    Meta& m = out.meta;
    m.format = (uint32_t)num("format");
    m.game = str("game");
    m.build = str("build");
    m.engineVersion = str("engineVersion");
    m.savedAt = (int64_t)num("savedAt");
    m.scene = str("scene");
    m.gameMs = (uint32_t)num("gameMs");
    m.passCount = (uint64_t)num("passCount");
    m.release = str("release");
    {
        auto x = j.obj.find("mouseX"), y = j.obj.find("mouseY");
        if (x != j.obj.end() && y != j.obj.end() && x->second.kind == Json::Num && y->second.kind == Json::Num) {
            m.hasMouse = true;
            m.mouseX = (int)x->second.num;
            m.mouseY = (int)y->second.num;
        }
    }
    {
        const char* ks[4] = {"cursorX", "cursorY", "cursorHotX", "cursorHotY"};
        int* vs[4] = {&m.cursorX, &m.cursorY, &m.cursorHotX, &m.cursorHotY};
        bool all = cursor != nullptr;
        for (int i = 0; i < 4; i++) {
            auto it = j.obj.find(ks[i]);
            if (it == j.obj.end() || it->second.kind != Json::Num) all = false;
            else *vs[i] = (int)it->second.num;
        }
        m.hasCursor = all;
    }
    if (m.format == 0) return why.set(Refusal::Corrupt, "this is not a save state");
    if (m.format > kFormat)
        return why.set(Refusal::Newer, "this state is of form " + std::to_string(m.format) + ", newer than this build's " + std::to_string(kFormat));
    if (!game.empty() && m.game != game) return why.set(Refusal::OtherGame, "this is a state of another game (" + m.game + ")");
    if (!game.empty() && !checkRelease(m.release, runRelease(), why)) return false;
    if (!bin) return why.set(Refusal::Corrupt, "the state is cut short: no state.bin");
    std::vector<uint8_t> bytes(bin->data.begin(), bin->data.end());
    out.rawSize = bytes.size();
    if (!parseBin(bytes, out.sections, why)) return false;
    if (thumb) out.thumb = thumb->data;
    if (cursor && m.hasCursor) out.cursor = cursor->data;
    if (screenshot) out.screenshot = screenshot->data;
    return true;
}

static std::string& releaseNow() {
    static std::string r;
    return r;
}
void setRunRelease(const std::string& release) { releaseNow() = release; }
const std::string& runRelease() { return releaseNow(); }
std::string releaseOf(const std::string& discTag) { return discTag.empty() ? "packed" : "disc-" + discTag; }

bool checkRelease(const std::string& saved, const std::string& running, Refusal& why) {
    if (saved.empty() || running.empty() || saved == running) return true;
    return why.set(Refusal::OtherRelease, "this state is from another disc or data release and cannot be loaded");
}

uint64_t fnv64(const void* p, size_t n) {
    uint64_t h = 1469598103934665603ull;
    auto* b = static_cast<const unsigned char*>(p);
    for (size_t i = 0; i < n; i++) h = (h ^ b[i]) * 1099511628211ull;
    return h;
}

void FileRef::save(Writer& w) const {
    w.str(path);
    w.u64(size);
    w.u64(fnv);
    w.flag(overlay);
}

FileRef FileRef::load(Reader& r) {
    FileRef f;
    f.path = r.str();
    f.size = r.u64();
    f.fnv = r.u64();
    f.overlay = r.flag();
    return f;
}

namespace {
// the data's files do not change under a mount: their size and hash once a mount and the file's write count, not a read and
// hash of the whole file at every save (a tas ring point every 30 passes saves every animation's file ref, which
// read and hashed each one again: a quarter second a point in a big scene)
struct RefSeen {
    std::string saveDir;
    uint64_t mount = 0, gen = 0, size = 0, fnv = 0;
};
std::mutex& refsLock() {
    static std::mutex m;
    return m;
}
std::unordered_map<std::string, RefSeen>& refsSeen() {
    static std::unordered_map<std::string, RefSeen> m;
    return m;
}
}

FileRef refOf(const std::string& path, bool overlay) {
    FileRef f;
    f.path = platform::Vfs::normalize(path);
    // a file the game wrote into the save folder over the data's (ric's SERVER^SAVE("$COMMON\PAGE.IMG")): the saves
    // are never rolled back, so it is no part of the game data a state is checked against
    platform::Vfs& v = platform::vfs();
    f.overlay = overlay || v.inSaveFolder(f.path);
    // (one of the save folder's is read every time: the game writes those)
    const bool data = !v.inSaveFolder(f.path);
    const uint64_t gen = data ? v.generation(f.path) : 0;
    if (data) {
        std::lock_guard<std::mutex> l(refsLock());
        auto it = refsSeen().find(f.path);
        if (it != refsSeen().end() && it->second.gen == gen && it->second.mount == v.mountCount() && it->second.saveDir == v.saveDir()) {
            f.size = it->second.size;
            f.fnv = it->second.fnv;
            return f;
        }
    }
    if (auto d = v.read(f.path)) {
        f.size = d->size();
        f.fnv = fnv64(d->data(), d->size());
        // (a file not there yet, one the web's page still fetches, is asked again next time)
        if (data) {
            std::lock_guard<std::mutex> l(refsLock());
            refsSeen()[f.path] = RefSeen{v.saveDir(), v.mountCount(), gen, f.size, f.fnv};
        }
    }
    return f;
}

bool sameRef(const FileRef& ref) {
    FileRef now = refOf(ref.path);
    // (one the save folder holds now, written after the save: the same, the saves are not the game data either)
    return ref.overlay || now.overlay || (now.size == ref.size && now.fnv == ref.fnv);
}

}
