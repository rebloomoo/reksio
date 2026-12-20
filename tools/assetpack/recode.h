#pragma once
// assetpack: img and ann files into their lossless webp copies (formats/webpframes.h)
#include <optional>
#include <string>

namespace bloomoo::assetpack {

enum class Kind { None, Img, Ann };
// by content: what the game's loaders take as an img or an ann
Kind imageKind(const std::string& data);

// bump when the packed bytes change for the same input: cached copies of older ones are redone
constexpr unsigned kImgVersion = 1;
constexpr unsigned kAnnVersion = 2;
inline unsigned recodeVersion(Kind k) { return k == Kind::Ann ? kAnnVersion : kImgVersion; }

// an ann frame kept against an earlier one is at most this many steps from a key frame
constexpr int kMaxChain = 8;

// the webp copy, or nullopt when the file is not a loadable img/ann or would not come back
// exactly. effort is cwebp's -z (0 fast .. 9 smallest); the copy is checked against the
// original before it is given back. `older` is a copy of the same file by an older packer
// (or nullptr): its frame bitstreams that still decode right are taken instead of encoding
// those frames again
// `rleNotes`: the game reads the rle alpha streams of its packed frames (GameProfile::annRleAlpha, risp and riu),
// so the copy gives them again too (BWA3 where the coder alone would not, formats/webpframes.h)
std::optional<std::string> recode(const std::string& orig, int effort = 9, const std::string* older = nullptr,
                                  bool rleNotes = false);
// the webp cache's version of a kind for a game with or without rle notes: an ann for such a game is kept apart
// (another cache name), its older copies still give their bitstreams
inline std::string recodeCacheVersion(Kind k, bool rleNotes) {
    return std::to_string(recodeVersion(k)) + (k == Kind::Ann && rleNotes ? "r" : "");
}

// both decode the same: every field the loaders give, every frame's pixels and alpha.
// `why` says what differed
// `rleStreams`: the rle alpha streams of the frames kept packed too (formats/ann.h annRleAlpha)
bool sameDecode(const std::string& a, const std::string& b, std::string* why = nullptr, bool rleStreams = false);

// how the frames of a packed ann are kept (key, same, delta) and its longest chain
struct AnnModes {
    size_t key = 0, same = 0, delta = 0, patches = 0;
    int chain = 0;
};
AnnModes annModes(const std::string& packed);

}
