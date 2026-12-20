// disc and folder identification (platform/discid.h) over the game folders and disc images next to the
// repository, read only; a missing one is skipped. BLOOMOO_DISCID_DUMP=<file>: each source's scenes and engine
// build, the input of tools/discid_table.py
#include "doctest.h"

#include "platform/discid.h"
#include "platform/games.h"
#include "platform/isofs.h"
#include "platform/tilemenu.h"
#include "saveroot.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>

namespace d = bloomoo::platform::discid;
namespace iso = bloomoo::platform::iso;
namespace fs = std::filesystem;

namespace {

fs::path top() { return fs::path(BLOOMOO_GAME_DIR).parent_path(); }

struct Src {
    const char* name;  // a folder or an .iso next to the repository
    const char* game;  // the game it is ("" none)
    d::Verdict verdict;
    const char* best;  // the port in yellow on the picker
};
const Src kSrcs[] = {
    {"RiKN-Patched", "rikn", d::Verdict::Pick, "rikn"},
    {"RiKN-Original", "rikn", d::Verdict::Pick, "rikn"},
    {"Reksio i Kapitan Nemo.iso", "rikn", d::Verdict::Pick, "rikn"},
    {"RiKwA-Patched", "rikwa", d::Verdict::Pick, "rikwa"},
    {"RiKwA-Original", "rikwa", d::Verdict::Pick, "rikwa"},
    {"Reksio i Kretes w Akcji.iso", "rikwa", d::Verdict::Pick, "rikwa"},
    {"RiWC-Patched", "riwc", d::Verdict::Pick, "riwc"},
    {"RiWC-Original", "riwc", d::Verdict::Pick, "riwc"},
    {"Reksio i Wehikul Czasu.iso", "riwc", d::Verdict::Pick, "riwc"},
    {"RiC-Patched", "ric", d::Verdict::Pick, "ric"},
    {"RiC-Original", "ric", d::Verdict::Pick, "ric"},
    {"RiC-1_0", "ric", d::Verdict::Pick, "ric"},
    {"Reksio i Czarodzieje (wersja 1.0).iso", "ric", d::Verdict::Pick, "ric"},
    {"RiU-piklib71", "riu", d::Verdict::Pick, "riu"},
    {"Reksio i UFO [piklib71].iso", "riu", d::Verdict::Pick, "riu"},
    {"RiU-piklib8", "riu", d::Verdict::Pick, "ric"},
    {"RiU-Patched", "riu", d::Verdict::Pick, "ric"},
    {"RiSP-piklib61", "risp", d::Verdict::Pick, "risp"},
    {"Reksio i Skarb Pirat\xc3\xb3w [piklib61].iso", "risp", d::Verdict::Pick, "risp"},
    {"RiSP-piklib8", "risp", d::Verdict::Pick, "ric"},
    {"RiSP-Patched", "risp", d::Verdict::Pick, "ric"},
    {"Przedszkole Reksia.iso", "", d::Verdict::Pick, "ric"},
    {"Reksio i Ortografia.iso", "", d::Verdict::Pick, "riu"},
    {"ABC z Reksiem [piklib41].iso", "", d::Verdict::Pick, "risp"},
    {"Licze z Reksiem.iso", "", d::Verdict::Pick, "risp"},
    {"Reksio i przyjaciele.iso", "", d::Verdict::Pick, "risp"},
    {"Reksio i Zwierzeta.iso", "", d::Verdict::Unsupported, ""},
    {"Lamiglowki Reksia.iso", "", d::Verdict::Unsupported, ""},
};

// the source identified; false when it is not here
bool identify(const Src& s, d::Result& r) {
    const fs::path p = top() / fs::path(std::u8string((const char8_t*)s.name));
    if (!fs::exists(p)) return false;
    if (fs::is_directory(p)) {
        r = d::identify(d::ofFolder(p.string()));
        return true;
    }
    std::string why;
    iso::Image img;
    // host paths are utf-8 (platform/hostpath.h): path::string() on windows is in the ansi code page, which
    // openHostFile does not read (the o with an acute of the risp iso's name)
    const std::u8string u8 = p.u8string();
    auto src = iso::openFile(std::string(u8.begin(), u8.end()), why);
    REQUIRE_MESSAGE(src, why);
    REQUIRE_MESSAGE(img.open(std::move(src), why), why);
    r = d::identify(d::ofImage(img));
    return true;
}

const char* verdictName(d::Verdict v) { return v == d::Verdict::Pick ? "pick" : "unsupported"; }

}  // namespace

TEST_CASE("discid: every folder and disc") {
    const char* dump = std::getenv("BLOOMOO_DISCID_DUMP");
    std::FILE* out = dump ? std::fopen(dump, "w") : nullptr;
    int seen = 0;
    for (const Src& s : kSrcs) {
        d::Result r;
        if (!identify(s, r)) continue;
        seen++;
        INFO(s.name);
        if (out) {
            std::fprintf(out, "src\t%s\t%s\t%s\n", s.name, r.app.c_str(), r.root.c_str());
            if (r.build)
                std::fprintf(out, "build\t%s\t%u\t%u\t%u\t%016llx\t%s\n", r.build->dll.c_str(), r.build->stamp, r.build->functions,
                             r.build->names, (unsigned long long)r.build->nameSet, d::buildText(*r.build).c_str());
            std::fprintf(out, "engine\t%s\n", r.engine.c_str());
            std::fprintf(out, "data\t%016llx\n", (unsigned long long)r.dataPrint);
            for (auto& sc : r.scenes) std::fprintf(out, "scene\t%s\n", sc.c_str());
            std::fprintf(out, "verdict\t%s\t%s\t%.2f\t%.2f\t%s\t%zu\t%zu\n", verdictName(r.verdict), r.game.c_str(), r.score, r.next,
                         r.best.c_str(), r.anns, r.cabAnns);
            continue;
        }
        CHECK(r.game == std::string(s.game));
        CHECK(verdictName(r.verdict) == std::string(verdictName(s.verdict)));
        CHECK(r.best == std::string(s.best));
        if (s.verdict == d::Verdict::Pick) CHECK(r.anns > 0);
        if (*s.game) CHECK(r.score >= 0.95);
        CHECK(r.next <= 0.15);
    }
    if (out) std::fclose(out);
    if (!seen) MESSAGE("no game folders or discs next to the repository: skipped");
}

TEST_CASE("discid: the picker's engines") {
    std::string labels;
    for (auto& e : d::engineRows()) labels += e.label + ";";
    CHECK(labels == "PIKLib 6.1 (RiSP);PIKLib 7.1 (RiU);PIKLib 8 (RiC);BlooMoo 2004-10-27 (RiWC);BlooMoo 2006-07-17 (RiKN);"
                    "BlooMoo 2007-03-12 (RiKwA);");
    // oldest to newest by the dll's link time, whatever order the table has
    const auto rows = d::engineRows();
    REQUIRE(rows.size() == d::ports().size());
    for (size_t i = 1; i < rows.size(); i++) CHECK(rows[i - 1].stamp < rows[i].stamp);
    // by the family when the game is not known
    d::Result r;
    r.build = d::Build{"PIKLIB72.dll", 0, 0, 0, 0};
    CHECK(d::bestPort(r) == "riu");
    r.build->dll = "PIKLIB41.dll";
    CHECK(d::bestPort(r) == "risp");
    r.build->dll = "PIKLIB8.dll";
    CHECK(d::bestPort(r) == "ric");
    r.build->dll = "DPIKLib.dll";
    CHECK(d::bestPort(r) == "risp");
    r.build = d::Build{"BlooMooDLL.dll", 1100000000u, 0, 0, 0};  // 2004-11-09: riwc's is 2004-10-27
    CHECK(d::bestPort(r) == "riwc");
    // the family decides, not the game the scenes name; without a dll the scenes do
    r.nearest = "rikwa";
    CHECK(d::bestPort(r) == "riwc");
    r.build.reset();
    CHECK(d::bestPort(r) == "rikwa");
}

TEST_CASE("discid: no pe image") {
    CHECK_FALSE(d::buildOf("x.dll", "MZ"));
    CHECK_FALSE(d::buildOf("x.dll", std::string(4096, 'x')));
}

// a disc's saves (discid.h saveTag): shared with the packed game only when it is that game on its engine build with
// its data; else folders of its own beside the packed game's (tilemenu.h setDiscSaveTag); the switch's other side
// gives every disc its own
TEST_CASE("discid: a disc's save folders") {
    d::Result ufo, nemo, kretes, wehikul;
    const Src u = {"Reksio i UFO [piklib71].iso", "riu", d::Verdict::Pick, "riu"};
    const Src n = {"Reksio i Kapitan Nemo.iso", "rikn", d::Verdict::Pick, "rikn"};
    const Src k = {"Reksio i Kretes w Akcji.iso", "rikwa", d::Verdict::Pick, "rikwa"};
    const Src w = {"Reksio i Wehikul Czasu.iso", "riwc", d::Verdict::Pick, "riwc"};
    if (!identify(u, ufo) || !identify(n, nemo) || !identify(k, kretes) || !identify(w, wehikul)) return;
    CHECK(d::saveTag(ufo, "riu") == "");      // the riu disc is RiU-piklib71 byte for byte: the packed riu's saves
    CHECK(d::saveTag(ufo, "ric") != "");      // on another engine: its own
    // the original release on the original dll (the patched one differs only in the no-cd check and the seed):
    // rikn's data is the patched one's but for the patch's three cheat levels, so the packed rikn's saves
    CHECK(d::saveTag(nemo, "rikn") == "");
    CHECK(d::saveTag(kretes, "rikwa") != "");  // its bdash.cnv is not the patched one's
    CHECK(d::saveTag(wehikul, "riwc") != "");  // the older data release, 70 files differ
    CHECK(d::saveTag(ufo, "ric") != d::saveTag(kretes, "rikwa"));
    d::discSaves = d::DiscSaves::AlwaysSeparate;
    CHECK(d::saveTag(ufo, "riu") != "");
    d::discSaves = d::DiscSaves::ShareExact;
    const std::string tag = d::saveTag(kretes, "rikn");
    bloomoo::platform::setDesktopSaveRoot("/tmp/x");
    bloomoo::platform::setDiscSaveTag("rikn", tag);
    const auto* rikn = bloomoo::platform::findGame("rikn");
    const auto* riu = bloomoo::platform::findGame("riu");
    if (rikn) CHECK(bloomoo::platform::desktopSaveDir(*rikn) == "/tmp/x/save-rikn-disc-" + tag + "/");
    if (rikn) CHECK(bloomoo::platform::desktopStateDir(*rikn) == "/tmp/x/states-rikn-disc-" + tag + "/");
    if (riu) CHECK(bloomoo::platform::desktopSaveDir(*riu) == "/tmp/x/save-riu/");
    bloomoo::platform::setDiscSaveTag("", "");
    if (rikn) CHECK(bloomoo::platform::desktopSaveDir(*rikn) == "/tmp/x/save-rikn/");
    bloomoo::platform::setDesktopSaveRoot(bloomoo::tests::testSaveRoot());
}

namespace {
// a pack (iso::packOf) read through the image it comes from, nothing written: the header, then each file's bytes where
// the pack has them
struct PackOverImage : iso::Source {
    iso::Image& img;
    iso::Pack pack;
    PackOverImage(iso::Image& i, iso::Pack p) : img(i), pack(std::move(p)) {}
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
}  // namespace

// the web keeps a disc's game files as one pack: the pack identifies as the disc (scenes, build,
// data print and so the saves' tag), every kept file reads the same, and what is left out is the installers, demos
// and redistributables (kretes: some 378 mb of its 668)
TEST_CASE("discid: a disc's kept files, packed, identify as the disc") {
    int seen = 0;
    for (const Src& s : kSrcs) {
        const fs::path p = top() / fs::path(std::u8string((const char8_t*)s.name));
        if (p.extension() != ".iso" || !fs::exists(p) || s.verdict != d::Verdict::Pick || !*s.game) continue;
        CAPTURE(s.name);
        std::string why;
        iso::Image img;
        const std::u8string u8 = p.u8string();
        REQUIRE(img.open(iso::openFile(std::string(u8.begin(), u8.end()), why), why));
        const d::Result r = d::identify(d::ofImage(img));
        const auto kept = d::keptFiles(img, r);
        uint64_t keptBytes = 0, all = 0;
        for (auto* e : kept) keptBytes += e->size;
        for (auto& e : img.entries()) all += e.dir ? 0 : e.size;
        MESSAGE(std::string(s.name) << ": " << kept.size() << " files, " << keptBytes / 1048576 << " of " << all / 1048576 << " mb");
        iso::Image packed;
        REQUIRE_MESSAGE(packed.open(std::make_unique<PackOverImage>(img, iso::packOf(kept)), why), why);
        const d::Result q = d::identify(d::ofImage(packed));
        CHECK(q.game == r.game);
        CHECK(q.best == r.best);
        CHECK(q.dataPrint == r.dataPrint);
        REQUIRE(q.build);
        CHECK(q.build->stamp == r.build->stamp);
        CHECK(q.build->nameSet == r.build->nameSet);
        CHECK(d::saveTag(q, r.best) == d::saveTag(r, r.best));
        // every kept file, a piece of each, as on the disc
        size_t n = 0;
        for (const iso::Entry* e : kept) {
            const iso::Entry* f = packed.find(e->path);
            REQUIRE(f);
            CHECK(f->size == e->size);
            if (n++ % 97) continue;
            std::vector<uint8_t> a, b;
            REQUIRE(img.readAll(*e, a));
            REQUIRE(packed.readAll(*f, b));
            CHECK(a == b);
        }
        // nothing of an installer, a demo or a redistributable
        for (const iso::Entry* e : kept) {
            std::string l = e->path;
            for (char& c : l) c = (char)std::tolower((unsigned char)c);
            CHECK(l.find("directx/") == std::string::npos);
            CHECK(l.find(".cab") == std::string::npos);
        }
        if (std::string(s.game) == "rikwa") CHECK(keptBytes < 400ull << 20);
        seen++;
    }
    if (!seen) MESSAGE("no disc images next to the repository: skipped");
}
