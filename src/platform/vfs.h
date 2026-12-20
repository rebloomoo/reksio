#pragma once
// virtual file system over the packed data folder.
// paths are logical game paths, case-insensitive, '/' or '\\' separated.
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <map>
#include <set>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "platform/lockcheck.h"

namespace bloomoo::platform {

struct Game;
namespace iso {
class Image;
}

class Vfs {
public:
    // data root: a packed folder with index.txt, a raw game folder (scanned), or a disc image of one (platform/isofs.h:
    // a host file natively, the page's File on the web, "webdisc:<id>/<name>"): its iso9660 tree is the game folder. in a raw folder or an image, the sounds of a wav.snd next to them
    // (rikn's original data) are its wavs as the installer writes them (formats/wavsnd.h)
    // the game's index and manifest are under root/<its data folder>, the paths they name under
    // root (a later game can name a file of an earlier one). no game: the one running
    bool mount(const std::string& root, const Game* game = nullptr);
    // the data mounted now is root's for that game (a game started again in the page's instance keeps it: what it
    // fetched stays)
    bool mountedAs(const std::string& root, const Game& game) const;
    const std::string& root() const { return root_; }
    // writable overlay for saves; reads check it first
    void setSaveDir(const std::string& dir);
    const std::string& saveDir() const { return saveDir_; }

    static std::string normalize(const std::string& path);
    // a file of the data folder itself, past the index (the launcher's)
    static std::optional<std::string> readRaw(const std::string& path);

    bool exists(const std::string& path) const;
    // a CFile::Open: the name through openName (the language folder), then readPlain / writePlain
    std::optional<std::string> read(const std::string& path) const;
    bool write(const std::string& path, const std::string& data);
    // the name as it is (the ini's GetPrivateProfile* / WritePrivateProfileStringA, CopyFileA,
    // the port's own files)
    std::optional<std::string> readPlain(const std::string& path) const;
    // fopen / CopyFileA in a folder that is not there fails and writes nothing: a folder of the
    // game's data or of the save folder is there (the save folder itself is the platform's and
    // always is). makeDirs: MakeSureDirectoryPathExists first (W CMC_Variable_Runner::copyFile)
    bool writePlain(const std::string& path, const std::string& data, bool makeDirs = false);
    // a file as if the game shipped it, its folders made (tests, tools)
    bool put(const std::string& path, const std::string& data) { return writePlain(path, data, true); }
    // MakeSureDirectoryPathExists in the save folder; a folder as if the game shipped it (tests)
    void putDir(const std::string& dir);
    // exists without the file log (a name the dll tries, not one the script asks about)
    bool has(const std::string& path) const;
    // read gives the save folder's file for this name (one the game wrote, over the data's): a save state's file
    // ref of it is the save folder's, which a state never rolls back (engine/state/container.h FileRef::overlay)
    bool inSaveFolder(const std::string& path) const;
    // a logical folder: "" (the root), a folder of the data or of the save folder
    bool dirExists(const std::string& dir) const;
    // CFile::Open's name for a logical path (engine/paths.cpp localFileName); null: the path
    static inline std::string (*openName)(const std::string&) = nullptr;
    // DeleteFileA on the save overlay; the packed data stays read-only
    bool remove(const std::string& path);
    // the count of the last write or remove of this file (the name as read takes it), 0 for one never written. the
    // port's caches of decoded files (engine/resources.h) take what was read at another count as stale: the dll reads
    // the file anew at each load (ric's CANVASOBSERVER^SAVE of $COMMON\ZOOM.IMG before each MAGIC)
    uint64_t generation(const std::string& path) const;
    // the count of every write and remove of the save folder so far (a cache of what it holds is stale when it moved)
    uint64_t writeCount() const;
    // the count of mounts so far (a cache of the data's files is stale after one: a test changes the data between)
    uint64_t mountCount() const { return mounts_; }
    // list logical files directly inside a logical directory
    std::vector<std::string> list(const std::string& dir) const;
    // the logical folders directly inside a logical directory (of the data or the save folder)
    std::vector<std::string> listDirs(const std::string& dir) const;
    size_t fileCount() const { return files_.size(); }

    // the script texts from rikn_cnv.bin (formats/cnvpack.h), decoded ahead by assetpack:
    // read serves them as plain text. loaded once, at mount natively and after the boot files
    // came on the web (it is one of them); a data folder without it reads the coded files
    void loadPacked() const;
    size_t packedCount() const { return packed_.size(); }

    // persist the save overlay (idbfs sync on web, no-op natively)
    void flush();
    // web: no request on the way and nobody waiting for one (true natively)
    bool idle() const;

    // web: files kept in memory once fetched (least recently used go first past the cap)
    // and fetched ahead: the page's bundle loader (web/bundle.js) takes what its cache has and
    // asks for the rest in one request (or, on a host without the api, takes it from the start packs and single
    // files: the page's choice, web/bundle.js); `done` runs on the
    // main thread when all arrived or failed. a read of a file on its way waits for it.
    // natively the files are read on demand and done() runs at once
    // `background`: what a scene's scripts can load later, behind anything urgent (vfs_ahead.cpp); `soon`: a
    // background one read next (the rest of a table just read), before the scene's other later files.
    // `waitFirst`: done() waits for the first that many of `paths` only, the rest come behind them in the
    // same request (a scene's start before what it picks later, Runtime::prepared)
    void prefetch(const std::vector<std::string>& paths, std::function<void()> done, bool background = false,
                  bool soon = false, size_t waitFirst = (size_t)-1);
    // web, main thread: the scene's own files came (Runtime::prepared). what its scripts can load later
    // (the manifest's "rest" line) comes next in the background, then the scenes it can go to ("next")
    // into the page's cache only, never into memory; the goto targets the build could not follow
    // ("unresolved") are said once, in the log and on the overlay. natively nothing
    void sceneEntered(const std::string& scene);
    // the overlay's line about it, "" natively
    std::string aheadNote() const { return aheadNote_; }
    // web, main thread: what the current scene's goto targets the build could not name depend on
    // ("var NAME", "store OBJ KEY", "array OBJ", "field OBJ FIELD"), for the page to read
    const std::vector<std::string>* watches(const std::string& scene) const {
        auto it = watch_.find(scene);
        return it == watch_.end() ? nullptr : &it->second;
    }
    // web: the variables whose value names the board a scene's __INIT__ loads (the manifest's "initboard" lines,
    // formats::initBoardVars); null natively and for a scene without one
    const std::vector<std::string>* initBoards(const std::string& scene) const {
        auto it = initBoards_.find(scene);
        return it == initBoards_.end() ? nullptr : &it->second;
    }
    // web: the files a scene's __INIT__ loads by a variable's value and an end (the manifest's "initload" lines,
    // formats::initLoads: ric's DIALOGS, [G_SDIALOGCHARACTER+"_TLO.IMG"]); null natively and for a scene without one
    const std::vector<std::pair<std::string, std::string>>* initLoads(const std::string& scene) const {
        auto it = initLoads_.find(scene);
        return it == initLoads_.end() ? nullptr : &it->second;
    }
    // web: what a board reads first as it is loaded (the manifest's "boardfirst" line: its _def rows, its entry
    // talk), for the start request's order (formats/startorder.h); null natively and for a board without one
    const std::vector<std::string>* boardFirst(const std::string& board) const {
        auto it = boardFirst_.find(board);
        return it == boardFirst_.end() ? nullptr : &it->second;
    }
    // what was read for them now: each value that names a scene (or an episode: its first scene) is
    // queued as a next scene of the current one, the rest said once; nothing when it is what it was
    void readTargets(const std::string& scene, const std::vector<std::string>& values);
    // web: the boards the next scenes' __INIT__ load by a variable (the "initboard" lines: rikn's ARCADE, the room SSCENE
    // names), read now through `peek` (engine/peek.h) and fetched ahead like a next scene's start, once per board for
    // the current scene (rikn's 01_paryz: ARCADE's room paryz came only at ARCADE's entry, 9 waits of 0.1 to 0.37 s)
    void aheadBoards(const std::string& scene, const std::function<std::vector<std::string>(const std::vector<std::string>&)>& peek);
    // web: a board was read (a cnv loaded by name at run time, the manifest's "fnext" lines): the boards it names
    // (its exits, its cutscenes) are fetched ahead, before anything else still to go ahead; once per board
    void boardRead(const std::string& logical) const;
    // web, from the bundle loader on the main thread: file `idx` of request `id` came, the
    // request is over
    void bundleFile(int id, int idx, std::string data);
    void bundleEnd(int id);
    // files a scene needs before it starts, from the build's manifest.txt (web)
    const std::vector<std::string>* manifest(const std::string& scene) const;
    // what to fetch for a manifest entry: its files and what its cnv and classes name
    // (formats::expandScene); the entry's own list without a manifest
    std::vector<std::string> sceneFetch(const std::string& name, const std::string& fallback) const;
    // sceneFetch's list in two: what loading the scene reads (`start`) and what only names its scripts
    // build at run time reach (the manifest's "built" line: an album's pages, a narration's sounds),
    // fetched behind the start
    void sceneSplit(const std::string& name, const std::vector<std::string>& files, std::vector<std::string>& start,
                    std::vector<std::string>& later) const;
    // the scenes a scene can go to, its own code's gotos first (the manifest's "next" line)
    const std::vector<std::string>* nextScenes(const std::string& scene) const {
        auto it = next_.find(scene);
        return it == next_.end() ? nullptr : &it->second;
    }
    // `list` and what the tables in it name (manifest "file" lines, formats::expandNamed)
    std::vector<std::string> withNamed(std::vector<std::string> list) const;
    // "stored\tbytes" per line for these logical files, what the page counts its text against
    std::string storedSizes(const std::vector<std::string>& logical) const;
    bool cached(const std::string& logical) const;
    // web: out of the files kept in memory, so its next read fetches it again (the checks)
    void forget(const std::string& logical);
    // manifest entries to fetch before boot: the application, episodes and each episode's
    // first scene (kind, name)
    const std::vector<std::pair<std::string, std::string>>& bootEntries() const { return boot_; }
    // web: a read that had to wait on the network reports how long it took (the runtime
    // takes that time back off the game clock, so a late file never shifts game timing)
    std::function<void(uint32_t)> onBlocked;

private:
    std::string root_;
    std::string dataDir_;  // the game's folder under root_, "" for root_ itself
    std::string cnvPack_;  // the name of its blob
    std::string saveDir_;
    // logical (normalized) -> stored relative path
    std::map<std::string, std::string> files_;
    std::map<std::string, std::string> saved_;
    mutable CheckedMutex savedLock_;  // workers read while the game may save
    std::map<std::string, uint64_t> gens_;  // generation: under savedLock_
    uint64_t genCount_ = 0;
    uint64_t mounts_ = 0;
    std::map<std::string, std::vector<std::string>> manifest_;
    std::map<std::string, size_t> sizes_;
    std::map<std::string, std::string> hashes_;  // stored -> content hash, from index.txt
    std::string url(const std::string& stored) const;
    bool waitArriving(const std::string& logical) const;
    void finishRequest();
    std::vector<std::pair<std::string, std::string>> boot_;
    std::map<std::string, std::vector<std::string>> fileRefs_;  // table -> files it names
    mutable std::set<std::string> refsFetched_;  // logical -> stored size, from index.txt
    mutable std::set<std::string> bundled_;  // folders already fetched whole
    mutable std::set<std::string> readOnce_;  // traced reads
    mutable CheckedMutex bundleLock_;
    void fetchFolderOf(const std::string& logical) const;
    void request(const std::vector<std::string>& mine, std::vector<std::string> keys, std::function<void()> done,
                 bool background = false, bool soon = false, const std::vector<std::string>& tail = {});
    std::string requestJson(const std::vector<std::string>& mine, std::vector<std::vector<std::string>>& logical,
                            const std::string& extra) const;
    void toldWait(const std::string& logical, double ms, const char* kind) const;
    // in memory, or a request is bringing it
    bool heldOrComing(const std::string& logical) const;
    // a read waits for `logical`, which the background is bringing: asked for on its own at once
    void urgent(const std::string& logical) const;
    // the manifest's "rest", "next" and "unresolved" lines: scene -> files, scenes, lines
    std::map<std::string, std::vector<std::string>> rest_, next_, unresolved_;
    // the manifest's "fnext" lines: a scene or a board -> the boards it names (vfs_ahead.cpp)
    std::map<std::string, std::vector<std::string>> fnext_;
    mutable std::set<std::string> boardsSent_;
    std::set<std::string> boardsNamed_;  // every file an "fnext" line names (the page's tests: Module.cnvReads)
    std::set<std::string> aheadBoardsSent_;  // the boards aheadBoards queued since the last scene came
    mutable std::vector<std::string> boardsSince_;  // the boards read since the last sceneEntered, in order
    // the tables whose files went ahead since the last sceneEntered (sent again then), and the resend in progress
    mutable std::vector<std::string> tablesSince_;
    mutable bool resending_ = false;
    mutable std::set<std::string> boardFiles_;  // what the boards' tables name (vfs_ahead.cpp), filled on first use
    std::map<std::string, size_t> nofile_;  // scene -> its goto targets that name nothing of the game
    // scene -> how many of its next scenes its own code leads to (the manifest's "far" line; all when none)
    std::map<std::string, size_t> far_;
    std::map<std::string, std::vector<std::string>> sure_;  // the manifest's "sure" lines: scene -> where its __INIT__ goes
    // what a list's tables name, its cnvs left out (each a board: fetched as one later, not as a start file)
    std::vector<std::string> withNamedTables(std::vector<std::string> list) const;
    // an img or ann whose pixels lie in another game's copy (formats/webpframes.h) is read with that copy: the index's
    // "~pixels/<game>/<path>" files by the path they stand for (Vfs::readPlain reads the one the stub names)
    std::map<std::string, std::vector<std::string>> pixelsOf_;
    std::vector<std::string> withPixels(const std::vector<std::string>& list) const;
    std::map<std::string, std::set<std::string>> built_;  // the "built" lines: scene -> files
    std::map<std::string, std::vector<std::string>> builtOrder_;  // and in their line's order
    // the manifest's "watch" lines: scene -> what to read at run time for its other targets (formats/reach.h)
    std::map<std::string, std::vector<std::string>> watch_;
    std::map<std::string, std::vector<std::string>> initBoards_;  // the "initboard" lines: scene -> variables
    // the "initload" lines: scene -> (variable, the file's end)
    std::map<std::string, std::vector<std::pair<std::string, std::string>>> initLoads_;
    std::map<std::string, std::vector<std::string>> boardFirst_;  // the "boardfirst" lines: board cnv -> files
    // every file of a scene's folder (where its cnv lies, with the folders below it), fetched ahead whole after what
    // its scripts name (vfs_ahead.cpp); nothing for a folder another scene's folder lies in
    std::vector<std::string> sceneFolder(const std::string& scene) const;
    mutable std::map<std::string, std::string> sceneDirs_;  // scene -> its folder, filled on first use
    std::set<std::string> runtimeNext_;  // scenes queued for the current one from what was read
    std::set<std::string> toldRead_;     // values read that name no scene, said once
    std::map<std::string, std::string> startOf_;  // episode (upper case) -> its first scene
    std::set<std::string> sceneNames_;   // the manifest's scenes
    std::string lastRead_;
    std::set<std::string> toldUnresolved_;
    std::string aheadNote_;
    // the scene the last sceneEntered was for: a later scene's makes an earlier one's ahead stale
    std::string entered_;
    struct Cache;
    std::shared_ptr<Cache> cache_;
    void scan(const std::string& dir, const std::string& rel);
    // a disc image as the game folder: files_ from its tree, reads through it
    bool mountImage(const std::string& path);
    std::shared_ptr<iso::Image> image_;
    std::map<std::string, size_t> imageAt_;  // stored -> its entry
    // a wav.snd of the raw folder or the image: its entries as files, files_ naming them by kWavSnd + their name
    void addWavSnd();
    struct WavSnd;
    std::shared_ptr<WavSnd> wavSnd_;
    std::optional<std::string> readStored(const std::string& stored, long long size = -1) const;
    std::optional<std::string> readIndexed(const std::string& n) const;
    void sendForRefs(const std::string& n) const;
    // normalized path -> plain text; filled once under packedLock_, read only after
    mutable std::map<std::string, std::string> packed_;
    mutable std::atomic<bool> packedReady_{false};
    mutable CheckedMutex packedLock_;
};

Vfs& vfs();

#ifdef __EMSCRIPTEN_PTHREADS__
// a worker's call for the main thread (the page's loader lives there), run when the main thread is back in its
// event loop. never the system queue: the main thread runs that inside any wait of its own, a malloc lock under
// Cache::put too, and a request run there takes the cache's lock its own frame already holds (ric's warm start hung
// the page at 100% so)
void toMainThread(void (*f)(void*), void* arg);
#endif

}
