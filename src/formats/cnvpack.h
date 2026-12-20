#pragma once
// <game>_cnv.bin: every script text (.cnv .def .class, all under the {<C:n>} cipher) already
// decoded, in one deflated file. assetpack writes it, the vfs reads it once and serves the
// plain text, so the line reader sees an uncoded file and skips the cipher.
//   "BCZ1", 16 char key (assetpack's cache key: the sources and kCnvPackVersion), then one raw
//   deflate stream of:
//     u32 count; per file: u32 name length, name (path as in index.txt), u32 offset, u32 size;
//     the files' data, offsets counted from the start of the data
// numbers are little endian.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace bloomoo::formats {

constexpr const char* kCnvPackMagic = "BCZ1";
// bump when the decoded form or the layout changes (old blobs are then rebuilt)
constexpr int kCnvPackVersion = 2;

// files that go in the blob, by extension (any case): the scripts (.cnv .def .class), held decoded, and the game's
// other small files (.dta .seq .wzl .arr .loc .fld .fnt .ini .ine .bmp .inf .txt), held byte for byte
bool cnvPackable(std::string_view path);
bool cnvPackRaw(std::string_view path);

// the lines readTextLines gives for `raw`, as uncoded text that reads back to the very same
// lines; nothing when no such text exists (a decoded line holding '\n' or a nul, or a first
// line that would look like a cipher header)
std::optional<std::string> plainText(const std::string& raw);

struct CnvPackEntry {
    std::string name, data;
};
std::string packCnv(const std::vector<CnvPackEntry>& files, const std::string& key);
// the key a blob was written with, "" when it is not one
std::string cnvPackKey(std::string_view blob);
// false on a broken blob
bool unpackCnv(std::string_view blob, std::vector<CnvPackEntry>& out);

}
