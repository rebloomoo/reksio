// iso9660 + joliet and microsoft cabinets, read in place (isofs.h). ecma-119 for the tree, the joliet
// escape sequences in a supplementary descriptor, [MS-CAB] for the cabinets. only the little-endian copies
// of the iso fields are read: "Reksio i Kretes w Akcji.iso" has big-endian copies that do not agree
// (7z refuses it there, hdiutil mounts it)
#include "platform/isofs.h"

#include "platform/hostpath.h"
#include "platform/vfs.h"

#include <zlib.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <set>
#if !defined(_WIN32)
#include <unistd.h>
#endif

namespace bloomoo::platform::iso {

namespace {

uint16_t le16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }
uint32_t le32(const uint8_t* p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

struct FileSource : Source {
    FILE* f = nullptr;
    uint64_t n = 0;
    ~FileSource() override {
        if (f) std::fclose(f);
    }
    uint64_t size() const override { return n; }
    // workers read beside the main thread: pread keeps no position, windows' seek and read go under a lock
    bool readAt(uint64_t off, void* to, size_t len) override {
        if (off > n || len > n - off) return false;
        if (len == 0) return true;
#if defined(_WIN32)
        std::lock_guard<std::mutex> l(lock);
        if (_fseeki64(f, (long long)off, SEEK_SET) != 0) return false;
        return std::fread(to, 1, len, f) == len;
#else
        auto* p = (char*)to;
        while (len) {
            const ssize_t r = ::pread(fileno(f), p, len, (off_t)off);
            if (r <= 0) return false;
            p += r, off += (uint64_t)r, len -= (size_t)r;
        }
        return true;
#endif
    }
#if defined(_WIN32)
    std::mutex lock;
#endif
};

struct MemSource : Source {
    std::vector<uint8_t> b;
    uint64_t size() const override { return b.size(); }
    bool readAt(uint64_t off, void* to, size_t len) override {
        if (off > b.size() || len > b.size() - off) return false;
        if (len) std::memcpy(to, b.data() + off, len);
        return true;
    }
};

struct SubSource : Source {
    Source* base;
    uint64_t at, n;
    SubSource(Source* s, uint64_t a, uint64_t len) : base(s), at(a), n(len) {}
    uint64_t size() const override { return n; }
    bool readAt(uint64_t off, void* to, size_t len) override {
        if (off > n || len > n - off) return false;
        return base->readAt(at + off, to, len);
    }
};

// cp1250 0x80..0xff in unicode (python's cp1250 codec), 0 where the code page has nothing
const uint16_t kCp1250High[128] = {
    0x20ac, 0x0000, 0x201a, 0x0000, 0x201e, 0x2026, 0x2020, 0x2021,
    0x0000, 0x2030, 0x0160, 0x2039, 0x015a, 0x0164, 0x017d, 0x0179,
    0x0000, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014,
    0x0000, 0x2122, 0x0161, 0x203a, 0x015b, 0x0165, 0x017e, 0x017a,
    0x00a0, 0x02c7, 0x02d8, 0x0141, 0x00a4, 0x0104, 0x00a6, 0x00a7,
    0x00a8, 0x00a9, 0x015e, 0x00ab, 0x00ac, 0x00ad, 0x00ae, 0x017b,
    0x00b0, 0x00b1, 0x02db, 0x0142, 0x00b4, 0x00b5, 0x00b6, 0x00b7,
    0x00b8, 0x0105, 0x015f, 0x00bb, 0x013d, 0x02dd, 0x013e, 0x017c,
    0x0154, 0x00c1, 0x00c2, 0x0102, 0x00c4, 0x0139, 0x0106, 0x00c7,
    0x010c, 0x00c9, 0x0118, 0x00cb, 0x011a, 0x00cd, 0x00ce, 0x010e,
    0x0110, 0x0143, 0x0147, 0x00d3, 0x00d4, 0x0150, 0x00d6, 0x00d7,
    0x0158, 0x016e, 0x00da, 0x0170, 0x00dc, 0x00dd, 0x0162, 0x00df,
    0x0155, 0x00e1, 0x00e2, 0x0103, 0x00e4, 0x013a, 0x0107, 0x00e7,
    0x010d, 0x00e9, 0x0119, 0x00eb, 0x011b, 0x00ed, 0x00ee, 0x010f,
    0x0111, 0x0144, 0x0148, 0x00f3, 0x00f4, 0x0151, 0x00f6, 0x00f7,
    0x0159, 0x016f, 0x00fa, 0x0171, 0x00fc, 0x00fd, 0x0163, 0x02d9,
};

// a primary-tree name: "NAME.EXT;1" without its version, and a name ending in a lone '.' without it
std::string plainName(const uint8_t* p, int n) {
    std::string s((const char*)p, (size_t)n);
    size_t semi = s.find(';');
    if (semi != std::string::npos) s.resize(semi);
    if (!s.empty() && s.back() == '.') s.pop_back();
    return s;
}

}  // namespace

unsigned char cp1250Of(uint16_t u) {
    if (u < 0x80) return (unsigned char)u;
    for (int i = 0; i < 128; i++)
        if (kCp1250High[i] == u) return (unsigned char)(0x80 + i);
    return 0;
}

bool isWebDisc(const std::string& path) {
#if defined(__EMSCRIPTEN__) && !defined(BLOOMOO_WEB_RAWFS)
    return path.compare(0, 8, "webdisc:") == 0;
#else
    (void)path;
    return false;
#endif
}

std::unique_ptr<Source> openFile(const std::string& path, std::string& why) {
    if (isWebDisc(path)) return openWebDisc(path, why);
    FILE* f = openHostFile(path, "rb");
    if (!f) {
        why = "cannot open " + path;
        return nullptr;
    }
    auto s = std::make_unique<FileSource>();
    s->f = f;
#if defined(_WIN32)
    _fseeki64(f, 0, SEEK_END);
    s->n = (uint64_t)_ftelli64(f);
#else
    fseeko(f, 0, SEEK_END);
    s->n = (uint64_t)ftello(f);
#endif
    return s;
}

std::unique_ptr<Source> memory(std::vector<uint8_t> bytes) {
    auto s = std::make_unique<MemSource>();
    s->b = std::move(bytes);
    return s;
}

std::unique_ptr<Source> sub(Image& img, const Entry& e) {
    if (e.method) {
        std::vector<uint8_t> b;
        if (!img.readAll(e, b)) return nullptr;
        return memory(std::move(b));
    }
    return std::make_unique<SubSource>(&img.source(), e.offset, e.size);
}

// ---- zip ----

namespace {

uint64_t le64(const uint8_t* p) { return (uint64_t)le32(p) | (uint64_t)le32(p + 4) << 32; }

// utf-8 as cp1250 ('?' for what it has not, counted); false when the bytes are no utf-8
bool cp1250OfUtf8(const std::string& s, std::string& out, int& unmapped) {
    out.clear();
    int missing = 0;
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = (unsigned char)s[i];
        size_t n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
        if (!n || i + n > s.size()) return false;
        uint32_t u = n == 1 ? c : (uint32_t)(c & (0x7f >> n));
        for (size_t k = 1; k < n; k++) {
            const unsigned char d = (unsigned char)s[i + k];
            if ((d & 0xc0) != 0x80) return false;
            u = u << 6 | (d & 0x3f);
        }
        i += n;
        const unsigned char b = u < 0x10000 ? cp1250Of((uint16_t)u) : 0;
        if (!b && u) missing++;
        out += b ? (char)b : '?';
    }
    unmapped += missing;
    return true;
}

// one file of the central directory; local: where its local header is
struct ZipItem {
    Entry e;
    uint64_t local = 0;
};

// the end record (zip64's when the plain one has no room for its numbers), then every file of the central directory
bool zipDirectory(Source& src, std::vector<ZipItem>& out, int& unmapped, std::string& why) {
    const uint64_t n = src.size();
    if (n < 22) {
        why = "too short for a zip";
        return false;
    }
    const size_t tailLen = (size_t)std::min<uint64_t>(n, 22 + 65535);
    std::vector<uint8_t> tail(tailLen);
    if (!src.readAt(n - tailLen, tail.data(), tailLen)) {
        why = "the zip does not read";
        return false;
    }
    int64_t eocd = -1;
    for (int64_t i = (int64_t)tailLen - 22; i >= 0; i--)
        if (le32(tail.data() + i) == 0x06054b50 && (size_t)i + 22 + le16(tail.data() + i + 20) <= tailLen) {
            eocd = i;
            break;
        }
    if (eocd < 0) {
        why = "no end record (a zip cut short?)";
        return false;
    }
    const uint8_t* r = tail.data() + eocd;
    if (le16(r + 4) || le16(r + 6)) {
        why = "a zip split over several files";
        return false;
    }
    uint64_t count = le16(r + 10), cdSize = le32(r + 12), cdOff = le32(r + 16);
    if (count == 0xffff || cdSize == 0xffffffff || cdOff == 0xffffffff) {
        // zip64: the locator just before the end record
        const uint64_t at = n - tailLen + (uint64_t)eocd;
        uint8_t loc[20], z[56];
        if (at < 20 || !src.readAt(at - 20, loc, 20) || le32(loc) != 0x07064b50 || !src.readAt(le64(loc + 8), z, 56) ||
            le32(z) != 0x06064b50) {
            why = "a broken zip64 end record";
            return false;
        }
        count = le64(z + 32), cdSize = le64(z + 40), cdOff = le64(z + 48);
    }
    if (cdOff > n || cdSize > n - cdOff || cdSize > (256u << 20)) {
        why = "the zip's directory is out of place";
        return false;
    }
    std::vector<uint8_t> cd((size_t)cdSize);
    if (!src.readAt(cdOff, cd.data(), cd.size())) {
        why = "the zip's directory does not read";
        return false;
    }
    size_t o = 0;
    for (uint64_t k = 0; k < count; k++) {
        if (o + 46 > cd.size() || le32(cd.data() + o) != 0x02014b50) {
            why = "a damaged zip directory";
            return false;
        }
        const uint8_t* c = cd.data() + o;
        const uint16_t flags = le16(c + 8), method = le16(c + 10);
        const size_t nl = le16(c + 28), xl = le16(c + 30), cl = le16(c + 32);
        if (o + 46 + nl + xl + cl > cd.size()) {
            why = "a damaged zip directory";
            return false;
        }
        ZipItem it;
        it.e.method = method;
        it.e.crc = le32(c + 16);
        it.e.packed = le32(c + 20);
        it.e.size = le32(c + 24);
        it.local = le32(c + 42);
        std::string raw((const char*)c + 46, nl), unicode;
        // the extra fields: zip64's sizes and offset, info-zip's unicode path
        for (size_t x = 0; x + 4 <= xl;) {
            const uint8_t* f = c + 46 + nl + x;
            const uint16_t id = le16(f), len = le16(f + 2);
            if (x + 4 + len > xl) break;
            if (id == 0x0001) {
                size_t q = 4;
                auto take = [&](uint64_t& v, uint64_t full) {
                    if (v != full || q + 8 > 4u + len) return;
                    v = le64(f + q);
                    q += 8;
                };
                take(it.e.size, 0xffffffff);
                take(it.e.packed, 0xffffffff);
                take(it.local, 0xffffffff);
            } else if (id == 0x7075 && len > 5 && f[4] == 1) {
                unicode.assign((const char*)f + 9, len - 5);
            }
            x += 4 + len;
        }
        o += 46 + nl + xl + cl;
        std::string name;
        if (!unicode.empty() && cp1250OfUtf8(unicode, name, unmapped)) {
        } else if ((flags & 0x800) && cp1250OfUtf8(raw, name, unmapped)) {
        } else if (!cp1250OfUtf8(raw, name, unmapped)) {
            name = raw;
        }
        for (char& ch : name)
            if (ch == '\\') ch = '/';
        while (name.compare(0, 2, "./") == 0) name.erase(0, 2);
        while (!name.empty() && name[0] == '/') name.erase(0, 1);
        it.e.dir = !name.empty() && name.back() == '/';
        while (!name.empty() && name.back() == '/') name.pop_back();
        // a mac's copy of each file's attributes, and what would leave the image
        if (name.empty() || name == "__MACOSX" || name.compare(0, 9, "__MACOSX/") == 0) continue;
        if (name == ".." || name.compare(0, 3, "../") == 0 || name.find("/../") != std::string::npos ||
            (name.size() >= 3 && name.compare(name.size() - 3, 3, "/..") == 0))
            continue;
        it.e.path = name;
        if (!it.e.dir) {
            if (flags & 1) {
                why = "an encrypted file: " + name;
                return false;
            }
            if (method != 0 && method != 8) {
                why = "a file packed with method " + std::to_string(method) + " (only stored and deflate are read): " + name;
                return false;
            }
            if (method == 0 && it.e.packed != it.e.size) {
                why = "a damaged zip entry: " + name;
                return false;
            }
            if (method == 0) it.e.packed = 0;
        }
        out.push_back(std::move(it));
    }
    return true;
}

// the zip's files as entries, each one's offset where its bytes begin (after its local header), the folders too
bool openZip(Source& src, std::vector<Entry>& out, int& unmapped, std::string& why) {
    std::vector<ZipItem> items;
    if (!zipDirectory(src, items, unmapped, why)) return false;
    // the local headers in the order they lie, read through a window: a header among small files is mostly in it
    std::vector<size_t> order;
    for (size_t i = 0; i < items.size(); i++)
        if (!items[i].e.dir) order.push_back(i);
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return items[a].local < items[b].local; });
    const uint64_t n = src.size();
    std::vector<uint8_t> win;
    uint64_t winAt = 0;
    for (size_t i : order) {
        ZipItem& it = items[i];
        if (it.local > n || n - it.local < 30) {
            why = "the zip ends inside " + it.e.path;
            return false;
        }
        if (it.local < winAt || it.local + 30 > winAt + win.size()) {
            winAt = it.local;
            win.resize((size_t)std::min<uint64_t>(256u << 10, n - it.local));
            if (!src.readAt(winAt, win.data(), win.size())) {
                why = "the zip does not read at " + it.e.path;
                return false;
            }
        }
        const uint8_t* h = win.data() + (it.local - winAt);
        if (le32(h) != 0x04034b50) {
            why = "a damaged zip entry: " + it.e.path;
            return false;
        }
        it.e.offset = it.local + 30 + le16(h + 26) + le16(h + 28);
        if (it.e.offset > n || it.e.stored() > n - it.e.offset) {
            why = "the zip ends inside " + it.e.path;
            return false;
        }
    }
    std::set<std::string> dirs, have;
    for (ZipItem& it : items) {
        for (size_t s = it.e.path.find('/'); s != std::string::npos; s = it.e.path.find('/', s + 1)) dirs.insert(it.e.path.substr(0, s));
        if (it.e.dir) {
            dirs.insert(it.e.path);
            continue;
        }
        out.push_back(std::move(it.e));
    }
    for (const std::string& d : dirs) {
        Entry e;
        e.path = d;
        e.dir = true;
        out.push_back(e);
    }
    return true;
}

}  // namespace

bool zipNames(Source& src, std::vector<std::string>& names, std::string& why) {
    std::vector<ZipItem> items;
    int unmapped = 0;
    if (!zipDirectory(src, items, unmapped, why)) return false;
    names.clear();
    for (const ZipItem& it : items)
        if (!it.e.dir) names.push_back(it.e.path);
    return true;
}

bool unpackEntry(Source& src, const Entry& e, std::vector<uint8_t>& out) {
    out.assign((size_t)e.size, 0);
    if (e.method != 8) return e.method == 0 && src.readAt(e.offset, out.data(), out.size());
    if (e.size == 0) return e.crc == 0;
    z_stream z{};
    if (inflateInit2(&z, -MAX_WBITS) != Z_OK) return false;
    std::vector<uint8_t> in(1u << 20);
    uint64_t at = 0;
    int r = Z_OK;
    z.next_out = out.data();
    z.avail_out = (uInt)out.size();
    while (r == Z_OK) {
        if (z.avail_in == 0) {
            const size_t k = (size_t)std::min<uint64_t>(in.size(), e.packed - at);
            if (k == 0) break;
            if (!src.readAt(e.offset + at, in.data(), k)) break;
            at += k;
            z.next_in = in.data();
            z.avail_in = (uInt)k;
        }
        r = inflate(&z, Z_NO_FLUSH);
        // a file of its size whole: nothing more is taken (an empty one's stream may still be there)
        if (r == Z_BUF_ERROR && z.avail_out == 0) break;
    }
    const bool whole = (r == Z_STREAM_END || (r == Z_BUF_ERROR && z.avail_out == 0)) && z.total_out == e.size;
    inflateEnd(&z);
    if (!whole) return false;
    return (uint32_t)::crc32(0L, out.data(), (uInt)out.size()) == e.crc;
}


// ---- iso9660 ----

Pack packOf(const std::vector<const Entry*>& files) {
    Pack p;
    std::string& h = p.header;
    auto u16 = [&](uint32_t v) { h += (char)(v & 0xff), h += (char)(v >> 8 & 0xff); };
    auto u32 = [&](uint32_t v) { u16(v & 0xffff), u16(v >> 16); };
    auto u64 = [&](uint64_t v) { u32((uint32_t)v), u32((uint32_t)(v >> 32)); };
    // a zip's deflated files as they are packed: the second form, its fields after each name's
    bool packed = false;
    for (const Entry* e : files) packed = packed || e->method;
    size_t headerSize = 8;
    for (const Entry* e : files) headerSize += 2 + e->path.size() + 16 + (packed ? 14 : 0);
    h = packed ? "BDP2" : "BDP1";
    u32((uint32_t)files.size());
    uint64_t at = headerSize;
    for (const Entry* e : files) {
        u16((uint32_t)e->path.size());
        h += e->path;
        u64(at);
        u64(e->size);
        if (packed) {
            u64(e->stored());
            u32(e->crc);
            u16(e->method);
        }
        p.copies.push_back({e->offset, e->stored(), at});
        at += e->stored();
    }
    p.size = at;
    return p;
}

// a pack's index (packOf): its files as entries, their folders too
static bool openPack(Source& src, std::vector<Entry>& out, std::string& why) {
    uint8_t h[8];
    if (!src.readAt(0, h, 8)) return false;
    const uint32_t n = le32(h + 4);
    const bool packed = h[3] == '2';
    const size_t fields = packed ? 30 : 16;
    uint64_t at = 8;
    std::set<std::string> dirs;
    for (uint32_t i = 0; i < n; i++) {
        uint8_t l[2];
        if (!src.readAt(at, l, 2)) break;
        const uint16_t len = le16(l);
        std::string name(len, '\0');
        uint8_t o[30];
        if (!src.readAt(at + 2, name.data(), len) || !src.readAt(at + 2 + len, o, fields)) break;
        at += 2 + len + fields;
        Entry e;
        e.path = name;
        e.offset = (uint64_t)le32(o) | (uint64_t)le32(o + 4) << 32;
        e.size = (uint64_t)le32(o + 8) | (uint64_t)le32(o + 12) << 32;
        if (packed) {
            e.packed = (uint64_t)le32(o + 16) | (uint64_t)le32(o + 20) << 32;
            e.crc = le32(o + 24);
            e.method = le16(o + 28);
            if (e.method != 0 && e.method != 8) {
                why = "a broken pack of a disc's files";
                return false;
            }
        }
        if (e.path.empty() || e.offset > src.size() || e.stored() > src.size() - e.offset) {
            why = "a broken pack of a disc's files";
            return false;
        }
        for (size_t s = e.path.find('/'); s != std::string::npos; s = e.path.find('/', s + 1)) dirs.insert(e.path.substr(0, s));
        out.push_back(std::move(e));
    }
    if (out.size() != n) {
        why = "a pack of a disc's files cut short";
        return false;
    }
    for (const std::string& d : dirs) {
        Entry e;
        e.path = d;
        e.dir = true;
        out.push_back(e);
    }
    return true;
}

bool Image::open(std::unique_ptr<Source> src, std::string& why) {
    src_ = std::move(src);
    entries_.clear();
    zip_ = false;
    unpackedAt_ = UINT64_MAX;
    unpacked_.clear();
    joliet_ = false;
    volumeId_.clear();
    unmapped_ = 0;
    if (!src_) {
        why = "no image";
        return false;
    }
    {
        uint8_t m[4];
        if (src_->size() >= 8 && src_->readAt(0, m, 4) && (!std::memcmp(m, "BDP1", 4) || !std::memcmp(m, "BDP2", 4))) {
            volumeId_ = "pack";
            joliet_ = true;
            return openPack(*src_, entries_, why);
        }
        if (src_->size() >= 4 && src_->readAt(0, m, 4) && m[0] == 'P' && m[1] == 'K' && ((m[2] == 3 && m[3] == 4) || (m[2] == 5 && m[3] == 6))) {
            volumeId_ = "zip";
            zip_ = true;
            return openZip(*src_, entries_, unmapped_, why);
        }
    }
    // the volume descriptor set from sector 16 (2048 bytes a sector before any block size is known)
    uint8_t pvd[2048], svd[2048];
    bool havePvd = false, haveJoliet = false, udf = false;
    for (int s = 16; s < 16 + 64; s++) {
        uint8_t d[2048];
        if (!src_->readAt((uint64_t)s * 2048, d, sizeof d)) break;
        if (std::memcmp(d + 1, "CD001", 5) != 0) {
            // udf's volume recognition sequence sits in the same sectors with its own ids
            if (!std::memcmp(d + 1, "BEA01", 5) || !std::memcmp(d + 1, "NSR02", 5) || !std::memcmp(d + 1, "NSR03", 5) ||
                !std::memcmp(d + 1, "TEA01", 5)) {
                udf = true;
                continue;
            }
            break;
        }
        if (d[0] == 255) break;
        if (d[0] == 1 && !havePvd) {
            std::memcpy(pvd, d, sizeof d);
            havePvd = true;
        } else if (d[0] == 2 && !haveJoliet && d[88] == '%' && d[89] == '/' && (d[90] == '@' || d[90] == 'C' || d[90] == 'E')) {
            std::memcpy(svd, d, sizeof d);
            haveJoliet = true;
        }
    }
    if (!havePvd && !haveJoliet) {
        why = udf ? "the image is udf only (no iso9660 tree)" : "not an iso9660 image";
        return false;
    }
    const uint8_t* vd = haveJoliet ? svd : pvd;
    joliet_ = haveJoliet;
    const uint32_t block = le16(vd + 128);
    if (block != 2048 && block != 1024 && block != 512) {
        why = "logical block size " + std::to_string(block);
        return false;
    }
    auto ucs = [this](const uint8_t* p, int n) {
        std::string s;
        for (int i = 0; i + 1 < n; i += 2) {
            const uint16_t u = (uint16_t)(p[i] << 8 | p[i + 1]);
            unsigned char c = cp1250Of(u);
            if (!c && u) {
                c = '?';
                unmapped_++;
            }
            if (c) s += (char)c;
        }
        return s;
    };
    if (joliet_) {
        volumeId_ = ucs(vd + 40, 32);
    } else {
        volumeId_.assign((const char*)vd + 40, 32);
    }
    while (!volumeId_.empty() && volumeId_.back() == ' ') volumeId_.pop_back();

    struct Dir {
        uint32_t extent, size;
        std::string prefix;
        int depth;
    };
    const uint8_t* root = vd + 156;
    std::vector<Dir> todo{{le32(root + 2), le32(root + 10), std::string(), 0}};
    std::set<uint32_t> seen;
    while (!todo.empty()) {
        Dir d = todo.back();
        todo.pop_back();
        if (!seen.insert(d.extent).second) {
            why = "the directory tree loops (" + d.prefix + ")";
            return false;
        }
        if (d.depth > 64) {
            why = "the directory tree is too deep (" + d.prefix + ")";
            return false;
        }
        if (d.size > (64u << 20)) {
            why = "a directory of " + std::to_string(d.size) + " bytes (" + d.prefix + ")";
            return false;
        }
        std::vector<uint8_t> b(d.size);
        if (!src_->readAt((uint64_t)d.extent * block, b.data(), b.size())) {
            why = "the image ends inside the directory " + d.prefix;
            return false;
        }
        std::vector<Dir> subs;
        size_t pos = 0;
        while (pos < b.size()) {
            const uint8_t len = b[pos];
            if (len == 0) {
                // records never cross a sector: the rest of this one is padding
                pos = (pos / 2048 + 1) * 2048;
                continue;
            }
            if (len < 34 || pos + len > b.size()) {
                why = "a broken directory record in " + d.prefix;
                return false;
            }
            const uint8_t* r = b.data() + pos;
            pos += len;
            const uint8_t flags = r[25];
            const int nameLen = r[32];
            if (33 + nameLen > len) {
                why = "a broken directory record in " + d.prefix;
                return false;
            }
            const uint8_t* name = r + 33;
            // the directory itself and its parent
            if (nameLen == 1 && (name[0] == 0 || name[0] == 1)) continue;
            // an associated file (a mac resource fork and the like) is not a file of the tree
            if (flags & 0x04) continue;
            std::string n = joliet_ ? ucs(name, nameLen) : plainName(name, nameLen);
            if (joliet_) {
                size_t semi = n.find(';');
                if (semi != std::string::npos) n.resize(semi);
            }
            const std::string path = d.prefix.empty() ? n : d.prefix + "/" + n;
            if (flags & 0x80) {
                why = "a file in more than one extent: " + path;
                return false;
            }
            if (r[26] || r[27]) {
                why = "an interleaved file: " + path;
                return false;
            }
            const uint32_t extent = le32(r + 2) + r[1];
            const uint32_t size = le32(r + 10);
            Entry e;
            e.path = path;
            e.offset = (uint64_t)extent * block;
            e.size = size;
            e.dir = (flags & 0x02) != 0;
            if (!e.dir && (e.offset > src_->size() || e.size > src_->size() - e.offset)) {
                why = "the image ends inside " + path;
                return false;
            }
            entries_.push_back(e);
            if (e.dir) subs.push_back({le32(r + 2), size, path, d.depth + 1});
        }
        // the tree in its own order: a directory's subdirectories after its files, first one first
        for (auto it = subs.rbegin(); it != subs.rend(); ++it) todo.push_back(*it);
    }
    return true;
}

const Entry* Image::find(const std::string& path) const {
    const std::string key = Vfs::normalize(path);
    for (const Entry& e : entries_)
        if (Vfs::normalize(e.path) == key) return &e;
    return nullptr;
}

int64_t Image::read(const Entry& e, uint64_t off, void* to, size_t n) {
    if (off >= e.size) return 0;
    const uint64_t left = e.size - off;
    if (n > left) n = (size_t)left;
    if (e.method) {
        std::lock_guard<std::mutex> l(unpackLock_);
        if (unpackedAt_ != e.offset) {
            unpackedAt_ = UINT64_MAX;
            if (!unpackEntry(*src_, e, unpacked_)) return -1;
            unpackedAt_ = e.offset;
        }
        std::memcpy(to, unpacked_.data() + off, n);
        return (int64_t)n;
    }
    if (!src_->readAt(e.offset + off, to, n)) return -1;
    return (int64_t)n;
}

bool Image::readAll(const Entry& e, std::vector<uint8_t>& out) {
    if (e.method) {
        {
            std::lock_guard<std::mutex> l(unpackLock_);
            if (unpackedAt_ == e.offset) {
                out = unpacked_;
                return true;
            }
        }
        return unpackEntry(*src_, e, out);
    }
    out.resize((size_t)e.size);
    return read(e, 0, out.data(), out.size()) == (int64_t)e.size;
}

// ---- cabinets ----

namespace {

// [MS-CAB] 2.6: 32-bit words xored, the tail bytes as one word with the first byte highest
uint32_t cabSum(const uint8_t* p, size_t n, uint32_t sum) {
    size_t i = 0;
    for (; i + 4 <= n; i += 4) sum ^= le32(p + i);
    uint32_t ul = 0;
    switch (n & 3) {
    case 3: ul |= (uint32_t)p[i++] << 16; [[fallthrough]];
    case 2: ul |= (uint32_t)p[i++] << 8; [[fallthrough]];
    case 1: ul |= p[i];
    default: break;
    }
    return sum ^ ul;
}

bool readStr(Source& s, uint64_t& at, std::string& out) {
    out.clear();
    for (int i = 0; i < 1024; i++) {
        uint8_t c;
        if (!s.readAt(at++, &c, 1)) return false;
        if (!c) return true;
        out += (char)c;
    }
    return false;
}

}  // namespace

bool Cab::open(std::unique_ptr<Source> src, std::string& why) {
    src_ = std::move(src);
    files_.clear();
    folders_.clear();
    if (!src_) {
        why = "no cabinet";
        return false;
    }
    uint8_t h[36];
    if (!src_->readAt(0, h, sizeof h)) {
        why = "too short for a cabinet";
        return false;
    }
    if (!std::memcmp(h, "ISc(", 4)) {
        why = "an installshield cabinet (not read)";
        return false;
    }
    if (std::memcmp(h, "MSCF", 4) != 0) {
        why = "not a cabinet";
        return false;
    }
    if (h[25] != 1 || h[24] != 3) {
        why = "cabinet version " + std::to_string(h[25]) + "." + std::to_string(h[24]);
        return false;
    }
    if (le32(h + 8) > src_->size()) {
        why = "the cabinet is cut short";
        return false;
    }
    const uint32_t filesAt = le32(h + 16);
    const uint16_t nFolders = le16(h + 26), nFiles = le16(h + 28);
    flags_ = le16(h + 30);
    if (flags_ & 3) {
        why = "a cabinet split over several files (not read)";
        return false;
    }
    uint64_t at = 36;
    uint8_t folderReserve = 0;
    dataReserve_ = 0;
    if (flags_ & 4) {
        uint8_t r[4];
        if (!src_->readAt(at, r, 4)) {
            why = "the cabinet is cut short";
            return false;
        }
        at += 4 + le16(r);
        folderReserve = r[2];
        dataReserve_ = r[3];
    }
    for (int i = 0; i < nFolders; i++) {
        uint8_t f[8];
        if (!src_->readAt(at, f, 8)) {
            why = "the cabinet is cut short";
            return false;
        }
        at += 8 + folderReserve;
        folders_.push_back({le32(f), le16(f + 4), le16(f + 6)});
    }
    at = filesAt;
    for (int i = 0; i < nFiles; i++) {
        uint8_t f[16];
        if (!src_->readAt(at, f, 16)) {
            why = "the cabinet is cut short";
            return false;
        }
        at += 16;
        File x;
        x.size = le32(f);
        x.offsetInFolder = le32(f + 4);
        x.folder = le16(f + 8);
        x.attribs = le16(f + 14);
        if (!readStr(*src_, at, x.name)) {
            why = "a broken file name in the cabinet";
            return false;
        }
        for (char& c : x.name)
            if (c == '\\') c = '/';
        if (x.folder >= 0xfffd) {
            why = "a file continued from or into another cabinet: " + x.name;
            return false;
        }
        if (x.folder >= folders_.size()) {
            why = "a file of no folder: " + x.name;
            return false;
        }
        files_.push_back(std::move(x));
    }
    return true;
}

// every block of the folder in order, sink(bytes, n) for each; checksums checked
template <class Sink>
bool Cab::unpack(int folder, Sink&& sink, std::string& why) {
    if (folder < 0 || folder >= (int)folders_.size()) {
        why = "no such folder";
        return false;
    }
    const Folder& fo = folders_[folder];
    const int method = fo.compress & 0x0f;
    if (method == 2 || method == 3) {
        why = method == 2 ? "a quantum folder (not read)" : "an lzx folder (not read)";
        return false;
    }
    if (method != 0 && method != 1) {
        why = "compression type " + std::to_string(method);
        return false;
    }
    z_stream z{};
    if (method == 1 && inflateInit2(&z, -MAX_WBITS) != Z_OK) {
        why = "zlib";
        return false;
    }
    struct End { z_stream* z; bool on; ~End() { if (on) inflateEnd(z); } } end{&z, method == 1};
    // mszip: each block a deflate stream of its own, its dictionary the last 32 kb unpacked before it
    std::vector<uint8_t> window;
    std::vector<uint8_t> in, out(32768 + 1);
    uint64_t at = fo.firstData;
    for (int i = 0; i < fo.blocks; i++) {
        uint8_t h[8];
        if (!src_->readAt(at, h, 8)) {
            why = "the cabinet is cut short at block " + std::to_string(i);
            return false;
        }
        const uint32_t sum = le32(h);
        const uint16_t packed = le16(h + 4), unpacked = le16(h + 6);
        in.resize((size_t)dataReserve_ + packed);
        if (!src_->readAt(at + 8, in.data(), in.size())) {
            why = "the cabinet is cut short at block " + std::to_string(i);
            return false;
        }
        at += 8 + in.size();
        const uint8_t* data = in.data() + dataReserve_;
        if (sum) {
            uint32_t s = cabSum(in.data(), in.size(), 0);
            s = cabSum(h + 4, 4, s);
            if (s != sum) {
                why = "block " + std::to_string(i) + " of folder " + std::to_string(folder) + ": bad checksum";
                return false;
            }
        }
        if (unpacked > 32768) {
            why = "block " + std::to_string(i) + " unpacks to " + std::to_string(unpacked) + " bytes";
            return false;
        }
        if (method == 0) {
            if (packed != unpacked) {
                why = "a stored block whose sizes differ";
                return false;
            }
            sink(data, (size_t)packed);
            continue;
        }
        if (packed < 2 || data[0] != 'C' || data[1] != 'K') {
            why = "block " + std::to_string(i) + " is not mszip";
            return false;
        }
        if (inflateReset(&z) != Z_OK) {
            why = "zlib";
            return false;
        }
        if (!window.empty() && inflateSetDictionary(&z, window.data(), (uInt)window.size()) != Z_OK) {
            why = "zlib dictionary";
            return false;
        }
        z.next_in = const_cast<uint8_t*>(data + 2);
        z.avail_in = packed - 2;
        z.next_out = out.data();
        z.avail_out = (uInt)out.size();
        const int r = inflate(&z, Z_FINISH);
        const size_t got = out.size() - z.avail_out;
        if (r != Z_STREAM_END || got != unpacked) {
            why = "block " + std::to_string(i) + " of folder " + std::to_string(folder) + " does not unpack (" +
                  std::to_string(got) + " of " + std::to_string(unpacked) + ")";
            return false;
        }
        sink(out.data(), got);
        window.insert(window.end(), out.data(), out.data() + got);
        if (window.size() > 32768) window.erase(window.begin(), window.end() - 32768);
    }
    return true;
}

bool Cab::verifyFolder(int folder, uint64_t& unpacked, std::string& why) {
    unpacked = 0;
    return unpack(folder, [&](const uint8_t*, size_t n) { unpacked += n; }, why);
}

bool Cab::extract(const File& f, std::vector<uint8_t>& out, std::string& why) {
    out.clear();
    out.reserve(f.size);
    uint64_t pos = 0;
    const uint64_t from = f.offsetInFolder, to = from + f.size;
    bool ok = unpack(
        f.folder,
        [&](const uint8_t* p, size_t n) {
            const uint64_t a = pos, b = pos + n;
            pos = b;
            const uint64_t lo = a > from ? a : from, hi = b < to ? b : to;
            if (lo < hi) out.insert(out.end(), p + (lo - a), p + (hi - a));
        },
        why);
    if (!ok) return false;
    if (out.size() != f.size) {
        why = f.name + ": the folder ends before the file does";
        return false;
    }
    return true;
}

}  // namespace bloomoo::platform::iso
