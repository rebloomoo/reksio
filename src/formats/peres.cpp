#include "formats/peres.h"

#include <cstring>
#include <vector>

namespace bloomoo::formats {

static uint32_t rd32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t rd16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }

namespace {

struct Pe {
    const uint8_t* d;
    size_t n;
    struct Sec {
        uint32_t va, size, raw;
    };
    std::vector<Sec> secs;
    uint32_t rsrc = 0;  // file offset of the resource directory

    bool in(size_t off, size_t len) const { return off <= n && len <= n - off; }
    int64_t offOf(uint32_t rva) const {
        for (auto& s : secs)
            if (rva >= s.va && rva - s.va < s.size) return (int64_t)(rva - s.va + s.raw);
        return -1;
    }
    bool open() {
        if (!in(0, 0x40) || d[0] != 'M' || d[1] != 'Z') return false;
        uint32_t pe = rd32(d + 0x3c);
        if (!in(pe, 24) || std::memcmp(d + pe, "PE\0\0", 4) != 0) return false;
        int nsec = rd16(d + pe + 6);
        int opt = rd16(d + pe + 20);
        uint32_t o = pe + 24;
        if (!in(o, opt) || opt < 2) return false;
        // the data directories sit at 96 (pe32) or 112 (pe32+), resources are the third
        uint32_t dirs = rd16(d + o) == 0x20b ? 112 : 96;
        if ((uint32_t)opt < dirs + 3 * 8) return false;
        uint32_t rva = rd32(d + o + dirs + 2 * 8);
        uint32_t so = o + opt;
        if (!in(so, (size_t)nsec * 40)) return false;
        for (int i = 0; i < nsec; i++) {
            const uint8_t* s = d + so + i * 40;
            uint32_t vs = rd32(s + 8), va = rd32(s + 12), rs = rd32(s + 16), ra = rd32(s + 20);
            secs.push_back({va, vs > rs ? vs : rs, ra});
        }
        int64_t r = offOf(rva);
        if (rva == 0 || r < 0) return false;
        rsrc = (uint32_t)r;
        return true;
    }
    // id entries of a directory (named ones are skipped, nemo.exe loads everything by id)
    std::vector<std::pair<uint32_t, uint32_t>> entries(uint32_t dir) const {
        std::vector<std::pair<uint32_t, uint32_t>> out;
        if (!in(rsrc + dir, 16)) return out;
        const uint8_t* p = d + rsrc + dir;
        int named = rd16(p + 12), ids = rd16(p + 14);
        if (!in(rsrc + dir + 16, (size_t)(named + ids) * 8)) return out;
        for (int i = named; i < named + ids; i++) out.push_back({rd32(p + 16 + i * 8), rd32(p + 20 + i * 8)});
        return out;
    }
    // type / id -> the first language's data
    std::map<uint32_t, std::string_view> of(uint32_t type) const {
        std::map<uint32_t, std::string_view> out;
        for (auto& [t, to] : entries(0)) {
            if (t != type || !(to & 0x80000000u)) continue;
            for (auto& [id, no] : entries(to & 0x7fffffffu)) {
                if (!(no & 0x80000000u)) continue;
                auto langs = entries(no & 0x7fffffffu);
                if (langs.empty() || (langs[0].second & 0x80000000u) || !in(rsrc + langs[0].second, 16)) continue;
                const uint8_t* e = d + rsrc + langs[0].second;
                long off = offOf(rd32(e));
                uint32_t size = rd32(e + 4);
                if (off < 0 || !in((size_t)off, size)) continue;
                out[id] = std::string_view((const char*)d + off, size);
            }
        }
        return out;
    }
};

}

std::map<uint32_t, std::string_view> peResources(const std::string& image, uint32_t type) {
    Pe pe{(const uint8_t*)image.data(), image.size(), {}};
    if (!pe.open()) return {};
    return pe.of(type);
}

std::optional<std::string_view> peResource(const std::string& image, uint32_t type, uint32_t id) {
    auto all = peResources(image, type);
    auto it = all.find(id);
    if (it == all.end()) return std::nullopt;
    return it->second;
}

}
