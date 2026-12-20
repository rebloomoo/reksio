#pragma once
// a save state's file: a zip (platform/savezip.h's, deflated) of
//   state.json   {format, game, build, engineVersion, savedAt, scene, gameMs, passCount}: what a list shows. a load
//                goes by format and game, never by build
//   state.bin    'BMST', u32 format, then sections: u32 tag, u32 version, u64 length, the bytes
//   thumb.webp   the picture at the save (may be missing)
// a section whose tag has bit 31 set is optional: a reader that does not know it passes over it. an unknown
// required section, a newer format or section version, another game, a file of the game data that changed and a
// cut file all refuse the load, each with its own words
#include "engine/state/bytes.h"

#include <cstdint>
#include <string>
#include <vector>

namespace bloomoo::engine::state {

// 1: the first form
constexpr uint32_t kFormat = 1;
constexpr uint32_t kOptional = 0x80000000u;

// a section's tag from its four letters, in file order
constexpr uint32_t tagOf(const char* s) {
    return (uint32_t)(uint8_t)s[0] | (uint32_t)(uint8_t)s[1] << 8 | (uint32_t)(uint8_t)s[2] << 16 | (uint32_t)(uint8_t)s[3] << 24;
}
// the four letters (the optional bit left out)
std::string tagName(uint32_t tag);

// why a state was not saved or not loaded. the kinds are the harness's exit codes (tools/stateroundtrip.py)
struct Refusal {
    enum Kind {
        None = 0,
        Corrupt,        // not a state, cut short, a section that does not read to its end
        OldImage,       // a memory image of the page that made it (state.json + memory.bin)
        OtherGame,
        Newer,          // a format, section or type version this build does not know yet
        UnknownSection, // a required section this build has no reader for
        DataChanged,    // a part the changed game data cannot take: its file gone, a picture of another size
        GameChanged,    // the state names a scene or object the game no longer has
        NotSerialized,  // something alive has no serializer yet: "not yet serialized: X"
        Busy,           // not now: a load on the way, a dialog
        OtherRelease,   // saved on another disc or data release than the one running (Meta::release)
    };
    Kind kind = None;
    std::string text;
    explicit operator bool() const { return kind != None; }
    // the first refusal stays
    bool set(Kind k, std::string t) {
        if (kind == None) kind = k, text = std::move(t);
        return false;
    }
};

struct Section {
    uint32_t tag = 0;  // without the optional bit
    uint32_t version = 1;
    bool optional = false;
    std::vector<uint8_t> data;
};

std::vector<uint8_t> packBin(const std::vector<Section>& sections);
// the sections in file order; false with why for another magic, a newer format or a cut stream
bool parseBin(const std::vector<uint8_t>& bin, std::vector<Section>& out, Refusal& why);

struct Meta {
    uint32_t format = kFormat;
    std::string game;
    std::string build;          // for information only
    std::string engineVersion;  // for information only
    int64_t savedAt = 0;        // unix seconds
    std::string scene;
    uint32_t gameMs = 0;
    uint64_t passCount = 0;
    // the data the run had: "packed" for the packed game's data (a disc that is that game too,
    // discid.h saveTag ""), "disc-<tag>" for a disc of its own data or build. "" in a state of before: any
    std::string release;
    // where the game's mouse was, in game pixels: a load puts the real pointer there, so the next
    // move goes on from it. outside the sections (the state's game bytes stay what they are); a state of before
    // has none: no warp
    bool hasMouse = false;
    int mouseX = 0, mouseY = 0;
    // the cursor as the game showed it at the save (cursor.webp beside it): its picture's top left on
    // the screen and the point in it the mouse was at. shown while the state loads, in no way part of the state
    bool hasCursor = false;
    int cursorX = 0, cursorY = 0, cursorHotX = 0, cursorHotY = 0;
};

// the running game's release, what a save writes and a load must match (app_main.cpp, as the save folders are
// chosen); "" checks nothing (tools, tests)
void setRunRelease(const std::string& release);
const std::string& runRelease();
// "packed" or "disc-<tag>" for a disc's save tag (discid.h saveTag: "" the packed game's)
std::string releaseOf(const std::string& discTag);
// the refusal of a state saved on another release, false when it loads here (either side "": loads)
bool checkRelease(const std::string& saved, const std::string& running, Refusal& why);

struct File {
    Meta meta;
    std::vector<Section> sections;
    std::string thumb;  // thumb.webp's bytes, "" for none
    std::string cursor;  // cursor.webp's bytes (lossless, its alpha), "" for none
    std::string screenshot;  // screenshot.webp's bytes (the picture without the cursor, lossless), "" for none
    // the save folder at the save (saves/<path>): what the game wrote and reads on (ric's
    // common/*.dta and *.arr, the ini of TOINI), for a tas's start and the checks' round trips. a player's load
    // rolls the save folder back to none of it. hasSaves: the zip has it (a state of before
    // has not: an empty folder at the save has the marker, saves/)
    bool hasSaves = false;
    std::vector<std::pair<std::string, std::string>> saves;
    const Section* find(uint32_t tag) const;
    // state.bin's size before the zip, for reports
    size_t rawSize = 0;
};

std::string metaJson(const Meta& m);
// the zip: state.json, state.bin, thumb.webp, cursor.webp and screenshot.webp when there are ones
// deflate=false: every entry stored (a tas ring point: memory only, taken while the movie plays)
std::string packZip(const File& f, bool deflate = true);
// a zip back into its parts, everything but the sections' contents checked: the zip, the json, the format, the
// stream. game: "" takes any, else another game's state is refused
bool readZip(const std::string& zip, const std::string& game, File& out, Refusal& why);

uint64_t fnv64(const void* p, size_t n);

// a file of the game data a state was saved with: no bytes of it, only what tells a changed file
struct FileRef {
    std::string path;  // the vfs's logical path
    uint64_t size = 0;
    uint64_t fnv = 0;
    // read from the save folder (a file the game wrote itself, refOf tells it by Vfs::inSaveFolder): the saves are
    // never rolled back with a state, so one that changed since is no changed game data
    bool overlay = false;
    void save(Writer& w) const;
    static FileRef load(Reader& r);
};
// the file as the game data has it now (size 0 and fnv 0 for a file that is not there)
FileRef refOf(const std::string& path, bool overlay = false);
// whether the file is the one of the ref. a state loads on changed game data:
// this only tells what is applied as saved and what is left as the start made it
bool sameRef(const FileRef& ref);

}
