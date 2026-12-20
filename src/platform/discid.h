// which game a disc or a game folder holds, and on which engine build.
// the game comes from the data: the scene set of dane/application.def against each port's. the engine build
// from the engine dll's pe header and export names, no code read. the owner's rule: whatever has
// ann files, loose or inside a cabinet, goes to the engine picker, the best port for it in yellow and preselected;
// nothing runs by itself. no ann file at all: not supported
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace bloomoo::platform::iso {
class Image;
struct Entry;
struct Source;
}

namespace bloomoo::platform::discid {

// a game folder or an image: its files ('/' between parts, any case) and their bytes
struct Tree {
    std::vector<std::string> files;
    std::vector<uint64_t> sizes;  // each file's
    std::function<std::optional<std::string>(const std::string&)> read;
    // a file read in place (a cabinet listed without reading it whole)
    std::function<std::unique_ptr<iso::Source>(const std::string&)> open;
};
Tree ofFolder(const std::string& dir);
Tree ofImage(iso::Image& img);

// what the pe header and the export directory say
struct Build {
    std::string dll;          // the file's name as it is
    uint32_t stamp = 0;       // TimeDateStamp
    uint32_t functions = 0;   // NumberOfFunctions
    uint32_t names = 0;       // NumberOfNames
    uint64_t nameSet = 0;     // fnv-1a 64 of the sorted export names joined by '\n'
};
// a dll's bytes; nullopt when it is no pe image
std::optional<Build> buildOf(const std::string& dll, const std::string& bytes);
// "PIKLIB8 2004-05-11" (the link day, utc)
std::string buildText(const Build& b);

enum class Verdict {
    Pick,         // ann files are there: the owner picks the port to run it on, `best` first
    Unsupported,  // no ann file anywhere: no engine of ours reads it
};

struct Result {
    std::string root;      // the folder dane/ lies in ("" the top)
    std::string app;       // the application object's name ("GAME", "UFO", "Piraci")
    std::vector<std::string> scenes;  // upper case
    std::string game;      // the best port by the scenes, "" when none is near
    double score = 0, next = 0;  // its jaccard, the second best's
    std::optional<Build> build;
    bool portBuild = false;  // build is the port's of `game`
    std::string engine;    // the engine found when it is no dll we fingerprint ("PULSAR (PIgames.exe)", "msi")
    size_t anns = 0;       // ann files found, loose and in cabinets
    size_t cabAnns = 0;    // of them in cabinets
    Verdict verdict = Verdict::Unsupported;
    std::string nearest;   // the port of the game the scenes are nearest to (above 0.3), "" none
    std::string best;      // the port shown in yellow and preselected (bestPort), "" none
    // the data release: fnv-1a 64 of the sorted lower case "path<tab>size" lines of every file under dane/, a
    // copy's litter (.DS_Store, ._*, thumbs.db, desktop.ini) left out (0: none)
    uint64_t dataPrint = 0;
};
Result identify(const Tree& t);

// the ports' scene sets and builds (discid_table.inc, made by tools/discid_table.py from the dumps of
// test_discid.cpp); a game key without a row has none
struct PortRow {
    const char* game;
    const char* dll;
    uint32_t stamp, functions;
    uint64_t nameSet;
    // the port's data (its -Patched folder) and the original release's on the same engine build (its -Original
    // folder; 0 none): the patched dll differs only in the no-cd check and the random seed
    uint64_t dataPrint, dataPrintOriginal;
    std::vector<const char*> scenes;
};
const std::vector<PortRow>& ports();
// the port that suits a result best, by the engine dll's family always: piklib 6x and older risp,
// 7x riu, 8 ric, bloomoo by the nearest link time; without an engine dll the port the scenes are near
std::string bestPort(const Result& r);
// the picker's rows: our engines by name, oldest first by the dll's link time, the three bloomoo
// builds apart:
// "PIKLib 6.1 (RiSP)", "PIKLib 7.1 (RiU)", "PIKLib 8 (RiC)", "BlooMoo 2004-10-27 (RiWC)", "BlooMoo 2006-07-17 (RiKN)",
// "BlooMoo 2007-03-12 (RiKwA)"
struct EngineRow {
    std::string game;   // the port's key
    std::string label;
    uint32_t stamp = 0;  // its dll's TimeDateStamp
};
std::vector<EngineRow> engineRows();

// where a disc's run keeps its saves and states: with the packed game's when the disc is it (the
// port picked is the game's, on the port's engine build, with the port's data, dataPrint: the ufo disc on PIKLib
// 7.1), else in folders of its own beside the packed game's. one switch: AlwaysSeparate gives every disc its own
enum class DiscSaves { ShareExact, AlwaysSeparate };
inline DiscSaves discSaves = DiscSaves::ShareExact;
// "" the packed game's folders, else a tag for "save-<port>-disc-<tag>": the build's stamp and the data print
std::string saveTag(const Result& r, const std::string& port);

// the files of a disc the web keeps of it (the game's files, not the whole image; iso::packOf), at
// their paths on the disc so the pack identifies as the disc does (the same scenes, build and data print): what lies in
// the game's folder (Result::root) but for the folders below it with an installer, a demo or a redistributable in them
// (an .exe, .msi or .cab anywhere inside: DirectX/, Kretes' R_Czaro/ and the other games' demos; dane/ and common/
// always stay, ric 1.0 has a tool's exe in dane/), and of the files in
// the folder itself the .exe only when it is a game's of ours (games.tsv: the cursors are in it), no .cab or .msi
std::vector<const iso::Entry*> keptFiles(const iso::Image& img, const Result& r);
// the web's name for a disc's kept files (discs/<this>/, one folder a disc): the engine build's stamp and the data
// print, "45f53c61-3d4ab6e9b1528f6a" (saveTag's form, whatever the saves share)
std::string keptKey(const Result& r);
// what the launcher's row calls it: the game's title (or the application's name) and its engine's link day, utf-8:
// "Reksio i Kretes w Akcji 2007-03-12"
std::string keptLabel(const Result& r);

}  // namespace bloomoo::platform::discid
