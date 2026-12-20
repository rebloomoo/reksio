#include "formats/cnvpack.h"

#include "formats/bundle.h"
#include "formats/textcoder.h"

#include <cctype>
#include <cstring>

namespace bloomoo::formats {

namespace {
void u32(std::string& out, uint32_t v) {
    for (int i = 0; i < 4; i++) out += (char)((v >> (8 * i)) & 0xff);
}

bool get32(std::string_view d, size_t& at, uint32_t& v) {
    if (at + 4 > d.size()) return false;
    v = 0;
    for (int i = 0; i < 4; i++) v |= (uint32_t)(unsigned char)d[at + i] << (8 * i);
    at += 4;
    return true;
}
}

static std::string extOf(std::string_view path) {
    size_t dot = path.rfind('.');
    if (dot == std::string_view::npos || path.find('/', dot) != std::string_view::npos) return "";
    std::string e(path.substr(dot + 1));
    for (char& c : e) c = (char)std::tolower((unsigned char)c);
    return e;
}

bool cnvPackRaw(std::string_view path) {
    std::string e = extOf(path);
    for (const char* x : {"dta", "seq", "wzl", "arr", "loc", "fld", "fnt", "ini", "ine", "bmp", "inf", "txt"})
        if (e == x) return true;
    return false;
}

bool cnvPackable(std::string_view path) {
    std::string e = extOf(path);
    return e == "cnv" || e == "def" || e == "class" || cnvPackRaw(path);
}

// TextFileReader splits on '\n' and never looks at the last byte, so every line followed by
// '\n' comes back as it was, unless its text mode would take something off it
std::optional<std::string> plainText(const std::string& raw) {
    std::vector<std::string> lines = readTextLines(raw);
    std::string out;
    for (auto& l : lines) {
        out += l;
        out += '\n';
    }
    if (readTextLines(out) != lines) return std::nullopt;
    return out;
}

std::string packCnv(const std::vector<CnvPackEntry>& files, const std::string& key) {
    std::string body;
    u32(body, (uint32_t)files.size());
    uint32_t at = 0;
    for (auto& f : files) {
        u32(body, (uint32_t)f.name.size());
        body += f.name;
        u32(body, at);
        u32(body, (uint32_t)f.data.size());
        at += (uint32_t)f.data.size();
    }
    for (auto& f : files) body += f.data;
    std::string k = key.substr(0, kBundleHash);
    k.resize(kBundleHash, '0');
    return kCnvPackMagic + k + deflateWhole(body, 9, true);
}

std::string cnvPackKey(std::string_view blob) {
    size_t m = std::strlen(kCnvPackMagic);
    if (blob.size() < m + kBundleHash || blob.substr(0, m) != kCnvPackMagic) return "";
    return std::string(blob.substr(m, kBundleHash));
}

bool unpackCnv(std::string_view blob, std::vector<CnvPackEntry>& out) {
    out.clear();
    if (cnvPackKey(blob).empty()) return false;
    std::string body;
    if (!inflateRaw(blob.substr(std::strlen(kCnvPackMagic) + kBundleHash), body)) return false;
    std::string_view d(body);
    size_t at = 0;
    uint32_t n;
    if (!get32(d, at, n) || n > d.size()) return false;
    struct Slot {
        uint32_t off, size;
    };
    std::vector<Slot> slots;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t len, off, size;
        if (!get32(d, at, len) || at + len > d.size()) return false;
        std::string name(d.substr(at, len));
        at += len;
        if (!get32(d, at, off) || !get32(d, at, size)) return false;
        out.push_back({std::move(name), {}});
        slots.push_back({off, size});
    }
    for (uint32_t i = 0; i < n; i++) {
        if ((uint64_t)at + slots[i].off + slots[i].size > d.size()) return false;
        out[i].data.assign(d.substr(at + slots[i].off, slots[i].size));
    }
    return true;
}

}
