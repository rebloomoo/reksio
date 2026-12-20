#pragma once
// the desktop's save state slots, what the page keeps in indexeddb bloomoo-states-<game> (web/saves.js semDb): a
// folder of the game's (tilemenu.h desktopStateDir: states-<game>/, a disc's own states-<game>-disc-<tag>/) beside
// its save folder, one zip a slot named by its game and saved time, <game>-state-YYYY-MM-DD_HH-MM-SS.zip (the game's
// key, state.json's game; local time, _2, _3 for a second save in the same second). the slots of
// before, <n>.zip and YYYY-MM-DD_HH-MM-SS.zip, keep their names and load as they did; no file is renamed. the list
// goes by the saved time, not the name. each zip is the engine's own file
// (engine/state/container.h: state.json, state.bin, thumb.webp), the same bytes the page stores and downloads, so
// a slot's zip loads on the page and one of the page's loads here
#include "formats/image.h"
#include "platform/games.h"
#include "platform/savezip.h"

#include <cstddef>
#include <cstdint>
#include <ctime>
#include <string>
#include <vector>

namespace bloomoo::platform::stateslots {

// what a list shows of a slot (state.json's fields and the thumb, as semPut keeps them)
struct Slot {
    int id = 0;          // n of a numbered one, else a number of its name's (the same while it is there)
    std::string name;    // the file's name, "rikn-state-2026-11-18_14-03-22.zip", or one of before: "3.zip"
    std::string path;
    std::string game, scene, release;
    int64_t savedAt = 0;
    size_t size = 0;    // the zip's bytes
    std::string thumb;  // thumb.webp's bytes, "" for none
};

// the slots of a folder, the newest saved first (a tie: the name, higher first); a file that is not a state zip is
// left out
std::vector<Slot> list(const std::string& dir);
// a state's zip into a new slot, after the newest, named by its state.json's game and saved time (freeName); false
// with why when it cannot be written (the folder made first)
bool put(const std::string& dir, const std::string& zip, Slot& out, std::string& why);
// "YYYY-MM-DD_HH-MM-SS" of a unix time, local; and the name a slot of the game (its key, "" rikn) saved then takes
// in dir: "<game>-state-<that>.zip", else "<game>-state-<that>_2.zip", "..._3.zip" (taken: also any of these names
// in taken)
std::string stamp(int64_t unixTime);
std::string freeName(const std::string& dir, const std::string& game, int64_t savedAt, const std::vector<std::string>& taken = {});
// a folder's slots as files for a zip (savezip.h: a game's zip's .bloomoo-states/, all data's), each under its game's
// and saved time's name, freeName's (one of before too: the zip names all the new way; the folder's file keeps its
// own name), the oldest first
std::vector<savezip::File> files(const std::string& dir);
// the folder's slots replaced by these (a zip's, opaque bytes: a plain "<x>.zip" name each, no folder), each under
// the name the zip gives it (a zip of before's bare dated names stay so); what else is in the folder stays. false
// with why and the slots as they were
bool replaceAll(const std::string& dir, const std::vector<savezip::File>& files, std::string& why);
// a slot's zip, false when it is gone
bool zipOf(const Slot& s, std::string& zip);
// the slot's file gone (its own folder only)
bool remove(const Slot& s);
// the state folder of a game whose save folder is the one given (--save): states-<game>/ beside it, as
// desktopStateDir is beside desktopSaveDir. "" the saves' own default: desktopStateDir
std::string dirBeside(const Game& g, const std::string& saveDir);
// a game's tas movies, beside its states folder ("<...>/tas-riu/"), made when missing: where a recording is written
// and where "play tas" opens
std::string tasDir(const Game& g, const std::string& saveDir);

// what a list shows of a state: its scene and when it was saved, as web/saves.js semStateLine has it ("SCENE · date
// time"; the middle dot in cp1250, the launcher's font's letters)
std::string line(const std::string& scene, int64_t savedAt);
// the engine's reason in the box's words (web/saves.js semWhy): its first line, a missing serializer said plainly
std::string whyText(const std::string& engineWhy);
// a state's size as the box says it (web/saves.js semSize): "12 kB", "1.5 MB"
std::string sizeText(size_t n);
// the file name a state's download goes by (web/saves.js stateName): "<game>-state-YYYY-MM-DD_HH-MM-SS.zip", local
// time, the game's key in front as a downloads folder holds every game's
std::string zipName(std::time_t t, const std::string& game);

// the slot's picture as the box shows it: the thumb at kPicW x kPicH (web/saves.js: the img 64 x 48), empty for none
constexpr int kPicW = 64, kPicH = 48;
formats::Bitmap picture(const std::string& thumbWebp);

}
