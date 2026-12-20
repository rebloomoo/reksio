// the disc reader (platform/isofs.h) over the images next to the repository, read only: every one opens with
// its joliet tree, every file lies inside the image, every cabinet on them lists and unpacks with good block
// checksums, and the riu and risp discs are byte for byte the folders the port is made from. a missing image
// is skipped. BLOOMOO_ISOLIST=<dir>: each image's listing ("path<tab>size", files only) is written there, for a
// compare with another reader
#include "doctest.h"

#include "platform/discid.h"
#include "platform/hostpath.h"
#include "platform/isofs.h"
#include "platform/savezip.h"
#include "platform/vfs.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <unistd.h>

namespace iso = bloomoo::platform::iso;
namespace fs = std::filesystem;

namespace {

fs::path discs() { return fs::path(BLOOMOO_GAME_DIR).parent_path(); }

struct Disc {
    const char* file;
    size_t files;  // files in the joliet tree (directories not counted)
};
// counts checked against bsdtar's listing of the same images, kretes against
// hdiutil's read-only mount (bsdtar lists nothing of it: its big-endian fields disagree)
const Disc kDiscs[] = {
    {"ABC z Reksiem [piklib41].iso", 2621},
    {"Lamiglowki Reksia.iso", 17},
    {"Licze z Reksiem.iso", 3347},
    {"Przedszkole Reksia.iso", 3008},
    {"Reksio i Czarodzieje (wersja 1.0).iso", 4477},
    {"Reksio i Kapitan Nemo.iso", 1594},
    {"Reksio i Kretes w Akcji.iso", 1952},
    {"Reksio i Ortografia.iso", 5339},
    {"Reksio i Skarb Pirat\xc3\xb3w [piklib61].iso", 2152},
    {"Reksio i UFO [piklib71].iso", 2771},
    {"Reksio i Wehikul Czasu.iso", 5845},
    {"Reksio i Zwierzeta.iso", 21},
    {"Reksio i przyjaciele.iso", 675},
};

bool openDisc(const char* name, iso::Image& img) {
    const fs::path p = discs() / fs::path(std::u8string((const char8_t*)name));
    if (!fs::exists(p)) return false;
    std::string why;
    // host paths are utf-8 (platform/hostpath.h); path::string() is the ansi code page's on windows
    const std::u8string u8 = p.u8string();
    auto src = iso::openFile(std::string(u8.begin(), u8.end()), why);
    REQUIRE_MESSAGE(src, why);
    INFO(name);
    REQUIRE_MESSAGE(img.open(std::move(src), why), why);
    return true;
}

std::string lower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
    return s;
}

}  // namespace

TEST_CASE("isofs: cp1250 of every ucs-2 the code page has") {
    // every byte but the five cp1250 leaves empty (0x81 0x83 0x88 0x90 0x98) comes from exactly one ucs-2 unit
    int hits[256] = {};
    for (uint32_t u = 1; u < 0x10000; u++) hits[iso::cp1250Of((uint16_t)u)]++;
    for (int c = 1; c < 256; c++) {
        INFO(c);
        CHECK(hits[c] == (c == 0x81 || c == 0x83 || c == 0x88 || c == 0x90 || c == 0x98 ? 0 : 1));
    }
    CHECK(iso::cp1250Of(0x0105) == 0xb9);  // ą
    CHECK(iso::cp1250Of(0x0141) == 0xa3);  // Ł
    CHECK(iso::cp1250Of(0x017c) == 0xbf);  // ż
    CHECK(iso::cp1250Of(0x00f3) == 0xf3);  // ó
    CHECK(iso::cp1250Of(0x20ac) == 0x80);  // €
    CHECK(iso::cp1250Of(0x4e00) == 0);
}

TEST_CASE("isofs: every disc opens, joliet, files inside the image") {
    const char* dump = std::getenv("BLOOMOO_ISOLIST");
    int opened = 0;
    for (const Disc& d : kDiscs) {
        iso::Image img;
        if (!openDisc(d.file, img)) continue;
        opened++;
        INFO(d.file);
        CHECK(img.joliet());
        CHECK(img.unmapped() == 0);
        size_t files = 0;
        for (const iso::Entry& e : img.entries()) {
            if (e.dir) continue;
            files++;
            CHECK(e.offset + e.size <= img.source().size());
        }
        CHECK(files > 0);
        if (d.files) CHECK(files == d.files);
        if (dump) {
            std::ofstream out(fs::path(dump) / (std::string(d.file) + ".txt"), std::ios::binary);
            for (const iso::Entry& e : img.entries())
                if (!e.dir) out << e.path << '\t' << e.size << '\n';
        }
    }
    if (!opened) MESSAGE("no disc images next to the repository: skipped");
}

TEST_CASE("isofs: find any case, read at an offset") {
    iso::Image img;
    if (!openDisc("Reksio i UFO [piklib71].iso", img)) return;
    const iso::Entry* e = nullptr;
    for (const iso::Entry& x : img.entries())
        if (!x.dir && x.size > 100) {
            e = &x;
            break;
        }
    REQUIRE(e);
    std::string up = e->path;
    for (char& c : up)
        if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    CHECK(img.find(up) == e);
    CHECK(img.find(e->path + "x") == nullptr);
    std::vector<uint8_t> all;
    REQUIRE(img.readAll(*e, all));
    uint8_t part[10];
    CHECK(img.read(*e, 50, part, 10) == 10);
    CHECK(std::equal(part, part + 10, all.begin() + 50));
    CHECK(img.read(*e, e->size - 3, part, 10) == 3);
    CHECK(img.read(*e, e->size, part, 10) == 0);
}

// the riu and risp discs against the folders the port reads (plan.md 3.1: byte-identical)
TEST_CASE("isofs: the riu and risp discs are their port folders") {
    const std::pair<const char*, const char*> pairs[] = {{"Reksio i UFO [piklib71].iso", "RiU-piklib71"},
                                                         {"Reksio i Skarb Pirat\xc3\xb3w [piklib61].iso", "RiSP-piklib61"}};
    for (auto& [disc, folder] : pairs) {
        iso::Image img;
        if (!openDisc(disc, img)) continue;
        const fs::path dir = discs() / folder;
        if (!fs::exists(dir)) continue;
        INFO(disc);
        // the folder's files by their lower-case relative path
        std::map<std::string, fs::path> have;
        for (auto& f : fs::recursive_directory_iterator(dir))
            if (f.is_regular_file()) have[lower(fs::relative(f.path(), dir).generic_string())] = f.path();
        size_t same = 0;
        for (const iso::Entry& e : img.entries()) {
            if (e.dir) continue;
            auto it = have.find(lower(e.path));
            if (it == have.end()) continue;
            std::vector<uint8_t> a;
            REQUIRE(img.readAll(e, a));
            std::ifstream in(it->second, std::ios::binary);
            std::vector<uint8_t> b((std::istreambuf_iterator<char>(in)), {});
            INFO(e.path);
            CHECK(a == b);
            same++;
        }
        CHECK(same > 100);
    }
}

TEST_CASE("isofs: every cabinet on the discs lists and unpacks") {
    int cabs = 0;
    for (const Disc& d : kDiscs) {
        iso::Image img;
        if (!openDisc(d.file, img)) continue;
        for (const iso::Entry& e : img.entries()) {
            if (e.dir || e.size < 36 || lower(e.path).size() < 4 || lower(e.path).substr(lower(e.path).size() - 4) != ".cab")
                continue;
            uint8_t magic[4];
            REQUIRE(img.read(e, 0, magic, 4) == 4);
            if (std::memcmp(magic, "MSCF", 4) != 0) continue;
            INFO(d.file << ": " << e.path);
            iso::Cab cab;
            std::string why;
            REQUIRE_MESSAGE(cab.open(iso::sub(img, e), why), why);
            CHECK(!cab.files().empty());
            std::vector<uint64_t> unpacked(cab.folders().size());
            for (size_t f = 0; f < cab.folders().size(); f++) CHECK_MESSAGE(cab.verifyFolder((int)f, unpacked[f], why), why);
            // the files fill their folders as the listing says
            for (const iso::Cab::File& f : cab.files()) CHECK((uint64_t)f.offsetInFolder + f.size <= unpacked[f.folder]);
            cabs++;
        }
    }
    if (cabs) MESSAGE(cabs << " cabinets checked");
}

TEST_CASE("isofs: riz.cab of reksio i zwierzeta") {
    iso::Image img;
    if (!openDisc("Reksio i Zwierzeta.iso", img)) return;
    const iso::Entry* e = img.find("setup/riz.cab");
    REQUIRE(e);
    iso::Cab cab;
    std::string why;
    REQUIRE_MESSAGE(cab.open(iso::sub(img, *e), why), why);
    CHECK(cab.folders().size() == 1);
    CHECK((cab.folders()[0].compress & 0x0f) == 1);
    CHECK(cab.files().size() == 4);
    // one file out of the middle of the folder, its size as listed
    for (const iso::Cab::File& f : cab.files()) {
        if (lower(f.name) != "reg.key" && lower(f.name) != "pgames.exe" && lower(f.name) != "pigames.exe") continue;
        std::vector<uint8_t> out;
        REQUIRE_MESSAGE(cab.extract(f, out, why), why);
        CHECK(out.size() == f.size);
    }
}

TEST_CASE("isofs: refusals") {
    std::string why;
    iso::Image img;
    CHECK_FALSE(img.open(iso::memory(std::vector<uint8_t>(40 * 2048)), why));
    CHECK(why == "not an iso9660 image");
    // a udf volume recognition sequence and no iso9660 descriptor
    std::vector<uint8_t> udf(40 * 2048);
    std::memcpy(&udf[16 * 2048 + 1], "BEA01", 5);
    std::memcpy(&udf[17 * 2048 + 1], "NSR02", 5);
    std::memcpy(&udf[18 * 2048 + 1], "TEA01", 5);
    CHECK_FALSE(img.open(iso::memory(udf), why));
    CHECK(why == "the image is udf only (no iso9660 tree)");
    iso::Cab cab;
    CHECK_FALSE(cab.open(iso::memory({'I', 'S', 'c', '(', 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                                      0, 0, 0, 0, 0, 0, 0, 0, 0}),
                         why));
    CHECK(why == "an installshield cabinet (not read)");

    // the smallest mszip cabinet on a disc, then a byte of its first block changed and the cabinet cut short
    iso::Image disc;
    if (!openDisc("Reksio i UFO [piklib71].iso", disc)) return;
    const iso::Entry* small = nullptr;
    for (const iso::Entry& e : disc.entries()) {
        const std::string l = lower(e.path);
        if (e.dir || l.size() < 4 || l.substr(l.size() - 4) != ".cab") continue;
        uint8_t m[4];
        if (disc.read(e, 0, m, 4) != 4 || std::memcmp(m, "MSCF", 4) != 0) continue;
        if (!small || e.size < small->size) small = &e;
    }
    REQUIRE(small);
    std::vector<uint8_t> bytes;
    REQUIRE(disc.readAll(*small, bytes));
    REQUIRE(cab.open(iso::memory(bytes), why));
    REQUIRE((cab.folders()[0].compress & 0x0f) == 1);
    uint64_t n = 0;
    REQUIRE(cab.verifyFolder(0, n, why));
    std::vector<uint8_t> bad = bytes;
    bad[cab.folders()[0].firstData + 8 + 10] ^= 0x40;
    REQUIRE(cab.open(iso::memory(bad), why));
    CHECK_FALSE(cab.verifyFolder(0, n, why));
    CHECK(why == "block 0 of folder 0: bad checksum");
    std::vector<uint8_t> cut(bytes.begin(), bytes.begin() + 40);
    CHECK_FALSE(cab.open(iso::memory(cut), why));
    CHECK(why == "the cabinet is cut short");
}

// the rikn disc as the data root (platform/vfs.h): its files through the image, wav.snd's sounds as the wavs the
// installer writes, byte for byte the installed ones of RiKN-Patched
TEST_CASE("isofs: the rikn disc mounted, its wav.snd as wavs") {
    const fs::path disc = discs() / "Reksio i Kapitan Nemo.iso";
    const fs::path patched = discs() / "RiKN-Patched";
    if (!fs::exists(disc) || !fs::exists(patched)) return;
    auto& v = bloomoo::platform::vfs();
    REQUIRE(v.mount(disc.string()));
    auto file = [](const fs::path& p) {
        std::ifstream in(p, std::ios::binary);
        return std::string((std::istreambuf_iterator<char>(in)), {});
    };
    // a script the disc and the installed folder have alike
    auto def = v.readPlain("dane/application.def");
    REQUIRE(def);
    CHECK(*def == file(patched / "dane" / "Application.def"));
    const auto wavs = v.list("wavs");
    CHECK(wavs.size() > 3000);
    int checked = 0;
    for (size_t i = 0; i < wavs.size(); i += 97) {
        const std::string name = bloomoo::platform::nameNoCase((patched / "wavs").string(), wavs[i]);
        if (name.empty()) continue;
        INFO(wavs[i]);
        auto w = v.readPlain("wavs/" + wavs[i]);
        REQUIRE(w);
        CHECK(*w == file(patched / "wavs" / name));
        checked++;
    }
    CHECK(checked > 20);
    CHECK(v.exists("WAVS/WAV.SND"));
    CHECK_FALSE(v.exists("wavs/no such sound.wav"));
}

TEST_CASE("isofs: a file that is no image is not mounted") {
    const fs::path p = fs::temp_directory_path() / ("bloomoo-noimage-" + std::to_string(::getpid()) + ".iso");
    std::ofstream(p, std::ios::binary) << std::string(40 * 2048, 'x');
    CHECK_FALSE(bloomoo::platform::vfs().mount(p.string()));
    fs::remove(p);
}

// a zip of a game's folder read as an image (isofs.h): with one folder around the game and without, stored and deflated
// files, identified as the same files in a folder are (discid.h), packed as the web keeps it ("BDP2"), mounted with the
// game's files at their own paths. the files are a few of RiKN-Patched's, copied into the test's own folder
namespace {

namespace sz = bloomoo::platform::savezip;
namespace did = bloomoo::platform::discid;

std::string fileOf(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), {});
}

// application.def, the engine dll, the first few ann and cnv files, each "path" -> bytes
std::vector<std::pair<std::string, std::string>> fewFiles(const fs::path& game) {
    std::vector<std::string> all;
    for (auto& e : fs::recursive_directory_iterator(game))
        if (e.is_regular_file()) all.push_back(fs::relative(e.path(), game).generic_string());
    std::sort(all.begin(), all.end());
    std::vector<std::pair<std::string, std::string>> out;
    int anns = 0, cnvs = 0;
    for (const std::string& f : all) {
        const std::string l = lower(f);
        bool take = l == "dane/application.def" || l == "bloomoodll.dll";
        if (l.size() > 4 && l.compare(l.size() - 4, 4, ".ann") == 0 && anns < 4) take = true, anns++;
        if (l.rfind("dane/", 0) == 0 && l.size() > 4 && l.compare(l.size() - 4, 4, ".cnv") == 0 && cnvs < 6) take = true, cnvs++;
        if (take) out.push_back({f, fileOf(game / f)});
    }
    return out;
}

struct PackSource : iso::Source {
    iso::Image& img;
    iso::Pack pack;
    PackSource(iso::Image& i, iso::Pack p) : img(i), pack(std::move(p)) {}
    uint64_t size() const override { return pack.size; }
    bool readAt(uint64_t off, void* to, size_t n) override {
        if (off > pack.size || n > pack.size - off) return false;
        auto* out = (uint8_t*)to;
        while (n) {
            if (off < pack.header.size()) {
                const size_t k = std::min(n, (size_t)(pack.header.size() - off));
                std::memcpy(out, pack.header.data() + off, k);
                out += k, off += k, n -= k;
                continue;
            }
            auto c = std::upper_bound(pack.copies.begin(), pack.copies.end(), off, [](uint64_t v, const iso::Pack::Copy& x) { return v < x.to; });
            if (c == pack.copies.begin()) return false;
            --c;
            const uint64_t in = off - c->to;
            if (in >= c->size) return false;
            const size_t k = (size_t)std::min<uint64_t>(n, c->size - in);
            if (!img.source().readAt(c->from + in, out, k)) return false;
            out += k, off += k, n -= k;
        }
        return true;
    }
};

void sameResult(const did::Result& a, const did::Result& b) {
    CHECK(a.game == b.game);
    CHECK(a.app == b.app);
    CHECK(a.scenes == b.scenes);
    CHECK(a.best == b.best);
    CHECK(a.nearest == b.nearest);
    CHECK(a.anns == b.anns);
    CHECK(a.verdict == b.verdict);
    CHECK(a.dataPrint == b.dataPrint);
    CHECK(a.portBuild == b.portBuild);
    REQUIRE(a.build.has_value() == b.build.has_value());
    if (a.build) {
        CHECK(a.build->stamp == b.build->stamp);
        CHECK(a.build->nameSet == b.build->nameSet);
    }
}

}  // namespace

TEST_CASE("isofs: a zip of a game's folder, with a folder around it and without") {
    const fs::path game = discs() / "RiKN-Patched";
    if (!fs::exists(game)) return;
    const auto few = fewFiles(game);
    REQUIRE(few.size() >= 10);
    const fs::path t = fs::temp_directory_path() / ("bloomoo-gamezip-" + std::to_string(::getpid()));
    fs::remove_all(t);
    // the same files in a folder of the test's own
    const fs::path folder = t / "folder";
    for (auto& [p, b] : few) {
        fs::create_directories((folder / p).parent_path());
        std::ofstream(folder / p, std::ios::binary) << b;
    }
    const did::Result byFolder = did::identify(did::ofFolder(folder.string()));
    CHECK(byFolder.game == "rikn");
    CHECK(byFolder.root.empty());
    REQUIRE(byFolder.build);
    for (const char* top : {"", "RiKN/"}) {
        for (bool deflate : {true, false}) {
            CAPTURE(top);
            CAPTURE(deflate);
            std::vector<sz::Entry> entries;
            if (*top) entries.push_back({"RiKN/", "", 0, true});
            for (auto& [p, b] : few) entries.push_back({std::string(top) + p, b, 0, false});
            // what a mac's zip adds beside the files
            entries.push_back({std::string("__MACOSX/") + top + "dane/._Application.def", "junk", 0, false});
            const fs::path zip = t / (std::string(*top ? "top" : "flat") + (deflate ? "-deflate" : "-stored") + ".zip");
            std::ofstream(zip, std::ios::binary) << sz::writeZip(entries, deflate);

            std::string why;
            auto src = iso::openFile(zip.string(), why);
            REQUIRE(src);
            std::vector<std::string> names;
            REQUIRE_MESSAGE(iso::zipNames(*src, names, why), why);
            CHECK(names.size() == few.size());
            iso::Image img;
            REQUIRE_MESSAGE(img.open(std::move(src), why), why);
            CHECK(img.zip());
            CHECK(img.find(std::string("__MACOSX/") + top + "dane/._Application.def") == nullptr);
            if (*top) {
                const iso::Entry* d = img.find("RiKN");
                REQUIRE(d);
                CHECK(d->dir);
            }
            bool anyDeflated = false;
            for (auto& [p, b] : few) {
                const iso::Entry* e = img.find(std::string(top) + p);
                REQUIRE(e);
                CHECK(e->size == b.size());
                anyDeflated = anyDeflated || e->method == 8;
                std::vector<uint8_t> got;
                REQUIRE(img.readAll(*e, got));
                CHECK(std::string(got.begin(), got.end()) == b);
                // a piece in the middle, twice (the unpacked file kept)
                if (b.size() > 100) {
                    char piece[40];
                    for (int k = 0; k < 2; k++) {
                        REQUIRE(img.read(*e, b.size() / 2, piece, sizeof piece) == (int64_t)sizeof piece);
                        CHECK(std::string(piece, sizeof piece) == b.substr(b.size() / 2, sizeof piece));
                    }
                }
            }
            CHECK(anyDeflated == deflate);
            // identified as the folder is, the game's folder its root
            const did::Result r = did::identify(did::ofImage(img));
            sameResult(r, byFolder);
            CHECK(r.root == (*top ? "RiKN" : ""));
            CHECK(did::saveTag(r, "rikn") == did::saveTag(byFolder, "rikn"));
            // kept as the web keeps it: the deflated files as they are packed, the pack identified the same
            const auto kept = did::keptFiles(img, r);
            CHECK(kept.size() == few.size());
            const iso::Pack pk = iso::packOf(kept);
            CHECK(pk.header.substr(0, 4) == (deflate ? "BDP2" : "BDP1"));
            iso::Image packed;
            REQUIRE_MESSAGE(packed.open(std::make_unique<PackSource>(img, pk), why), why);
            sameResult(did::identify(did::ofImage(packed)), byFolder);
            for (auto& [p, b] : few) {
                const iso::Entry* e = packed.find(std::string(top) + p);
                REQUIRE(e);
                std::vector<uint8_t> got;
                REQUIRE(packed.readAll(*e, got));
                CHECK(std::string(got.begin(), got.end()) == b);
            }
            // mounted: the game's files at their own paths, the folder around them gone
            auto& v = bloomoo::platform::vfs();
            REQUIRE(v.mount(zip.string()));
            auto def = v.readPlain("dane/application.def");
            REQUIRE(def);
            for (auto& [p, b] : few) {
                auto got = v.readPlain(p);
                REQUIRE_MESSAGE(got, p);
                CHECK(*got == b);
            }
            CHECK_FALSE(v.exists("RiKN/dane/application.def"));
        }
    }
    // the mounted image keeps its zip open (vfs.h image_, the game's data while it runs) until the next mount:
    // the folder mounted instead, or windows refuses to remove the last zip (a sharing violation)
    bloomoo::platform::vfs().mount(folder.string());
    fs::remove_all(t);
}

TEST_CASE("isofs: a zip's refusals") {
    const fs::path t = fs::temp_directory_path() / ("bloomoo-badzip-" + std::to_string(::getpid()));
    fs::create_directories(t);
    auto opens = [&](const std::string& bytes, std::string& why) {
        std::ofstream(t / "z.zip", std::ios::binary | std::ios::trunc) << bytes;
        iso::Image img;
        return img.open(iso::openFile((t / "z.zip").string(), why), why);
    };
    std::string good = sz::writeZip({{"dane/application.def", std::string(5000, 'a'), 0, false}});
    std::string why;
    REQUIRE(opens(good, why));
    // encrypted (its flag), another method: refused by name
    std::string enc = good;
    const size_t cd = enc.rfind(std::string("PK\x01\x02", 4));
    REQUIRE(cd != std::string::npos);
    enc[cd + 8] |= 1;
    CHECK_FALSE(opens(enc, why));
    CHECK(why == "an encrypted file: dane/application.def");
    std::string lzma = good;
    lzma[cd + 10] = 14;
    lzma[cd + 11] = 0;
    CHECK_FALSE(opens(lzma, why));
    CHECK(why.find("method 14") != std::string::npos);
    // cut short: no end record
    CHECK_FALSE(opens(good.substr(0, good.size() - 30), why));
    // a broken deflate stream: the file does not read, the image opens
    std::string broken = good;
    const size_t data = 30 + std::string("dane/application.def").size();
    broken[data + 3] ^= 0x55;
    REQUIRE(opens(broken, why));
    {
        iso::Image img;
        REQUIRE(img.open(iso::openFile((t / "z.zip").string(), why), why));
        std::vector<uint8_t> b;
        CHECK_FALSE(img.readAll(*img.find("dane/application.def"), b));
    }
    fs::remove_all(t);
}
