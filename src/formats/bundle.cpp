#include "formats/bundle.h"

#include <algorithm>
#include <cstring>
#include <set>

#include <zlib.h>

namespace bloomoo::formats {

namespace {
uint64_t mix(uint64_t h) {
    h ^= h >> 33;
    h *= 0xff51afd7ed558ccdull;
    h ^= h >> 33;
    h *= 0xc4ceb9fe1a85ec53ull;
    h ^= h >> 33;
    return h;
}

void u32(std::string& out, uint32_t v) {
    for (int i = 0; i < 4; i++) out += (char)((v >> (8 * i)) & 0xff);
}
}

std::string contentHash(std::string_view d) {
    // eight bytes a step, murmur's finalizer at the end
    uint64_t h = 0x9e3779b97f4a7c15ull ^ (d.size() * 0x100000001b3ull);
    size_t i = 0;
    for (; i + 8 <= d.size(); i += 8) {
        uint64_t w;
        std::memcpy(&w, d.data() + i, 8);
        h ^= mix(w + 0x2545f4914f6cdd1dull);
        h = (h << 27 | h >> 37) * 0x9e3779b97f4a7c15ull + 0x52dce729;
    }
    uint64_t tail = 0;
    for (size_t k = 0; i + k < d.size(); k++) tail |= (uint64_t)(unsigned char)d[i + k] << (8 * k);
    h ^= mix(tail + d.size());
    h = mix(h);
    static const char* hex = "0123456789abcdef";
    std::string out(16, '0');
    for (int k = 15; k >= 0; k--, h >>= 4) out[(size_t)k] = hex[h & 15];
    return out;
}

std::string bundleStart() { return "BMB1"; }

std::string bundleFileHeader(const std::string& name, uint64_t size, const std::string& hash) {
    std::string out;
    u32(out, (uint32_t)name.size());
    out += name;
    u32(out, (uint32_t)size);
    std::string h = hash.substr(0, kBundleHash);
    h.resize(kBundleHash, '0');
    out += h;
    return out;
}

std::vector<std::string> expandNamed(std::vector<std::string> list,
                                     const std::map<std::string, std::vector<std::string>>& refs,
                                     const std::map<std::string, size_t>& sizes,
                                     const std::function<bool(const std::string&)>& tables, size_t cap) {
    std::set<std::string> have(list.begin(), list.end());
    size_t extra = 0, given = list.size();
    for (size_t i = 0; i < list.size(); i++) {
        if (tables && i < given && !tables(list[i])) continue;
        auto more = refs.find(list[i]);
        if (more == refs.end()) continue;
        std::vector<std::string> add;
        size_t bytes = 0;
        for (auto& f : more->second)
            if (!have.count(f)) {
                add.push_back(f);
                auto sz = sizes.find(f);
                bytes += sz == sizes.end() ? 0 : sz->second;
            }
        // a table that names a whole game's worth (the cutscene list) is left to its own read
        if (extra + bytes > cap) continue;
        extra += bytes;
        for (auto& f : add) {
            have.insert(f);
            list.push_back(f);
        }
    }
    return list;
}

std::vector<std::string> expandScene(const std::vector<std::string>& manifest,
                                     const std::map<std::string, std::vector<std::string>>& refs,
                                     const std::map<std::string, size_t>& sizes, size_t cap) {
    std::string cnv;
    for (auto& f : manifest)
        if (f.size() > 4 && f.compare(f.size() - 4, 4, ".cnv") == 0) {
            cnv = f;
            break;
        }
    return expandNamed(manifest, refs, sizes, [&](const std::string& f) {
        std::string ext = f.substr(f.rfind('.') + 1);
        return f == cnv || ext == "class" || ext == "seq";
    }, cap);
}

std::map<std::string, std::string> sceneDirs(const std::map<std::string, std::vector<std::string>>& entries,
                                             const std::set<std::string>& scenes) {
    std::map<std::string, std::string> out;
    for (auto& name : scenes) {
        auto it = entries.find(name);
        if (it == entries.end()) continue;
        for (auto& f : it->second)
            if (f.size() > 4 && f.compare(f.size() - 4, 4, ".cnv") == 0 && f.find('/') != std::string::npos) {
                out[name] = f.substr(0, f.rfind('/'));
                break;
            }
    }
    return out;
}

std::string ownFolder(const std::map<std::string, std::string>& dirs, const std::string& scene) {
    auto d = dirs.find(scene);
    if (d == dirs.end()) return "";
    std::string prefix = d->second + "/";
    for (auto& [other, od] : dirs)
        if (od.size() > prefix.size() && od.compare(0, prefix.size(), prefix) == 0) return "";
    return prefix;
}

std::set<std::string> boardsFiles(const std::set<std::string>& boards,
                                  const std::map<std::string, std::vector<std::string>>& refs,
                                  const std::map<std::string, size_t>& sizes, size_t cap) {
    std::set<std::string> out;
    for (auto& b : boards)
        for (auto& f : expandNamed({b}, refs, sizes, nullptr, cap)) out.insert(f);
    return out;
}

std::vector<StartPack> startPacks(const std::vector<std::string>& boot,
                                  const std::map<std::string, std::vector<std::string>>& scenes) {
    std::vector<StartPack> out;
    auto add = [&](const std::string& name, std::vector<std::string> files) {
        if (files.size() >= 2) out.push_back({name, std::move(files)});
    };
    std::set<std::string> inBoot;
    {
        std::vector<std::string> files;
        for (auto& f : boot)
            if (inBoot.insert(f).second) files.push_back(f);
        add("_boot", std::move(files));
    }
    // how many scenes' starts name each file
    std::map<std::string, int> uses;
    for (auto& [name, files] : scenes)
        for (auto& f : std::set<std::string>(files.begin(), files.end())) uses[f]++;
    for (auto& [name, files] : scenes) {
        std::vector<std::string> mine;
        std::set<std::string> seen;
        for (auto& f : files)
            if (!inBoot.count(f) && uses[f] == 1 && seen.insert(f).second) mine.push_back(f);
        add(name, std::move(mine));
    }
    return out;
}

bool choiceFolder(const std::string& dir) {
    // the root holds the music, wavs and common are shared by everything
    return dir.rfind("dane/game/", 0) == 0 && dir.find('/', 10) != std::string::npos;
}

namespace {
std::string deflateRaw(std::string_view data, int level, int flush) {
    z_stream z{};
    if (deflateInit2(&z, level, Z_DEFLATED, -15, 9, Z_DEFAULT_STRATEGY) != Z_OK) return {};
    std::string out(deflateBound(&z, (uLong)data.size()) + 64, '\0');
    z.next_in = (Bytef*)data.data();
    z.avail_in = (uInt)data.size();
    z.next_out = (Bytef*)out.data();
    z.avail_out = (uInt)out.size();
    int r = deflate(&z, flush);
    out.resize(out.size() - z.avail_out);
    deflateEnd(&z);
    return r == Z_OK || r == Z_STREAM_END ? out : std::string();
}
}

std::string deflatePiece(std::string_view data, int level) {
    if (data.empty()) return {};
    std::string z = deflateRaw(data, level, Z_SYNC_FLUSH);
    if (z.empty() || z.size() * 100 > data.size() * 97) return {};
    return z;
}

std::string storedBlocks(std::string_view data, bool final) {
    std::string out;
    size_t i = 0;
    do {
        size_t n = std::min<size_t>(data.size() - i, 65535);
        bool last = final && i + n == data.size();
        out += (char)(last ? 1 : 0);
        out += (char)(n & 0xff);
        out += (char)(n >> 8);
        out += (char)(~n & 0xff);
        out += (char)((~n >> 8) & 0xff);
        out.append(data.data() + i, n);
        i += n;
    } while (i < data.size());
    return out;
}

std::string deflateWhole(std::string_view data, int level, bool final) {
    return deflateRaw(data, level, final ? Z_FINISH : Z_SYNC_FLUSH);
}

bool inflateRaw(std::string_view data, std::string& out) {
    z_stream z{};
    if (inflateInit2(&z, -15) != Z_OK) return false;
    z.next_in = (Bytef*)data.data();
    z.avail_in = (uInt)data.size();
    char buf[65536];
    int r;
    do {
        z.next_out = (Bytef*)buf;
        z.avail_out = sizeof buf;
        r = inflate(&z, Z_NO_FLUSH);
        out.append(buf, sizeof buf - z.avail_out);
    } while (r == Z_OK && (z.avail_in > 0 || z.avail_out == 0));
    inflateEnd(&z);
    return r == Z_STREAM_END;
}

std::string bundleEnd(const std::string& trailerJson) {
    std::string out;
    u32(out, 0);
    u32(out, (uint32_t)trailerJson.size());
    out += trailerJson;
    return out;
}

std::string packBytes(const std::vector<PackFile>& files, const std::string& trailerJson, std::vector<size_t>& at) {
    std::string out = kBundleZMagic + storedBlocks(bundleStart());
    at.clear();
    for (auto& f : files) {
        at.push_back(out.size());
        out += storedBlocks(bundleFileHeader(f.name, f.data.size(), f.hash));
        out += f.piece.empty() ? storedBlocks(f.data) : f.piece;
    }
    at.push_back(out.size());
    out += storedBlocks(bundleEnd(trailerJson), true);
    return out;
}

}
