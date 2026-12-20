#pragma once
// the web build's bundle format: many data files in one response (the prebuilt
// data/<game>/packs/<scene>.bmz, read by web/bundle.js).
//   "BMB1"
//   per file: u32 name length, name (path under data/), u32 size, 16 hash chars, data
//   end: u32 0, u32 trailer length, trailer (json: {"skipped":[paths the server left out]})
// numbers are little endian.
// compressed: "BMZ1", then the whole stream above as one raw deflate stream (the page's
// DecompressionStream('deflate-raw') reads it, no Content-Encoding needed). the server glues
// it together from pieces made ahead: each file's data deflated on its own and ended with a
// sync flush (byte aligned, not final), or stored blocks when that does not shrink it (ogg),
// the frame headers as stored blocks, a final stored block at the end. the prebuilt packs are
// glued the same way (packBytes): a file's frame and piece is a byte range of its pack
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace bloomoo::formats {

constexpr size_t kBundleHash = 16;

// 64 bit content hash as 16 lowercase hex chars (change detection, not security)
std::string contentHash(std::string_view data);

std::string bundleStart();
// the frame header; the file's bytes follow it
std::string bundleFileHeader(const std::string& name, uint64_t size, const std::string& hash);
std::string bundleEnd(const std::string& trailerJson);

constexpr const char* kBundleZMagic = "BMZ1";
// a file's data as a raw deflate piece that can be glued after others (sync flushed, not
// final); empty when deflating would not save at least 3% (the file then goes stored)
std::string deflatePiece(std::string_view data, int level = 9);
// data as raw deflate stored blocks (byte aligned); `final` closes the stream
std::string storedBlocks(std::string_view data, bool final = false);
// data deflated in one go; with `final` the stream ends here, else it is sync flushed so more
// (stored blocks, other pieces) can follow
std::string deflateWhole(std::string_view data, int level = 9, bool final = true);
// raw inflate, for checks; false on a broken or cut stream (out keeps what came)
bool inflateRaw(std::string_view data, std::string& out);

// `list` and what the tables in it name (the manifest's "file" lines in `refs`), followed
// through the tables found on the way, while the additions stay under `cap` bytes; `tables`
// picks which of the given entries are sure to be read (all when empty). one request then
// brings a scene with what its scripts load right away (vfs.cpp)
std::vector<std::string> expandNamed(std::vector<std::string> list,
                                     const std::map<std::string, std::vector<std::string>>& refs,
                                     const std::map<std::string, size_t>& sizes,
                                     const std::function<bool(const std::string&)>& tables, size_t cap = 8u << 20);
// a manifest entry (scene, episode, application) with what loading it reads for sure names:
// its own cnv (the first one listed), its classes and sequences
std::vector<std::string> expandScene(const std::vector<std::string>& manifest,
                                     const std::map<std::string, std::vector<std::string>>& refs,
                                     const std::map<std::string, size_t>& sizes, size_t cap = 8u << 20);

// what a list's tables name ahead of their read (Vfs::withNamed), up to 24 mb of it (a cutscene of rikn's intro
// names 9 mb: past the 8 mb a start takes, it came with nothing ahead and was read on the network as it played)
constexpr size_t kNamedAhead = 24u << 20;
// what the page fetches ahead for a scene besides its lines (Vfs::sceneEntered; assetpack --preload-check counts
// the same):
// each scene's folder, where its cnv lies (the first cnv of its line that has a folder)
std::map<std::string, std::string> sceneDirs(const std::map<std::string, std::vector<std::string>>& entries,
                                             const std::set<std::string>& scenes);
// a scene's folder with its '/' when the folder is its own; "" without one, or when another scene's folder lies
// below it (the episode's)
std::string ownFolder(const std::map<std::string, std::string>& dirs, const std::string& scene);
// what the boards' tables name (every file an "fnext" line names, each as expandNamed follows it): these come with
// the board's read or as a board's exits, not with a scene's later files
std::set<std::string> boardsFiles(const std::set<std::string>& boards,
                                  const std::map<std::string, std::vector<std::string>>& refs,
                                  const std::map<std::string, size_t>& sizes, size_t cap);

// the start packs, for static hosts: what is read before a first picture, one request each. "_boot"
// holds `boot` (what the game loads before its first scene), a scene's pack the files of its start
// (`scenes`: name -> its start files in the order its request names them) that neither the boot nor
// another scene's start names. so a file is in one pack at most, a pack holds nothing its scene's
// start does not read, and what no pack holds stays a file of its own on the host. a pack of fewer
// than two files is not made (one GET is as good)
struct StartPack {
    std::string name;
    std::vector<std::string> files;
};
std::vector<StartPack> startPacks(const std::vector<std::string>& boot,
                                  const std::map<std::string, std::vector<std::string>>& scenes);
// a pack's bytes: "BMZ1", the frames glued (each header as stored
// blocks, each file's piece or stored blocks), the end frame with `trailerJson` as the final stored
// block. `at` gets each file's offset in the pack and, last, the end frame's: the bytes from a file's
// offset to the next one's inflate on their own to its frame (a range request brings one file, or a run)
struct PackFile {
    std::string name, hash;
    std::string_view data;
    std::string piece;  // deflatePiece(data) made ahead; empty: stored
};
std::string packBytes(const std::vector<PackFile>& files, const std::string& trailerJson, std::vector<size_t>& at);
// a folder whose files are fetched together on a miss (a cutscene's or minigame's): under
// dane/game, below the episode folder
bool choiceFolder(const std::string& dir);

}
