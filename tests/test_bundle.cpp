#include <doctest.h>

#include "formats/bundle.h"

#include <algorithm>
#include <string>

using namespace bloomoo::formats;

TEST_CASE("bundle frames are laid out as web/bundle.js reads them") {
    std::string s = bundleStart() + bundleFileHeader("dane/a.ann", 5, "0123456789abcdef") + "hello" + bundleEnd("{}");
    std::string want = std::string("BMB1") + std::string("\x0a\0\0\0", 4) + "dane/a.ann" + std::string("\x05\0\0\0", 4) +
                       "0123456789abcdef" + "hello" + std::string("\0\0\0\0\x02\0\0\0", 8) + "{}";
    CHECK(s == want);
    // a short hash is padded, a long one cut, so frames always carry 16 chars
    CHECK(bundleFileHeader("x", 0, "ab").substr(9) == "ab00000000000000");
    CHECK(bundleFileHeader("x", 0, std::string(20, 'f')).size() == 4 + 1 + 4 + kBundleHash);
    CHECK(bundleFileHeader("x", 0x01020304, "").substr(5, 4) == std::string("\x04\x03\x02\x01", 4));
}

TEST_CASE("expandScene follows what the cnv and classes name, within the cap") {
    std::map<std::string, std::vector<std::string>> refs = {
        {"s/s.cnv", {"s/a.ann", "s/game.cnv"}},
        {"s/game.cnv", {"s/dialogi.dta"}},
        {"s/dialogi.dta", {"s/d1.ann", "s/a.ann"}},
        {"c/x.class", {"c/x.ann"}},
        {"s/other.cnv", {"s/huge.ann"}},  // picked at run time: left to its own read
        {"s/big.cnv", {"s/huge.ann"}},
    };
    std::map<std::string, size_t> sizes = {{"s/a.ann", 10}, {"s/d1.ann", 10}, {"c/x.ann", 10}, {"s/huge.ann", 100u << 20}};
    auto out = expandScene({"s/s.cnv", "c/x.class", "s/other.cnv"}, refs, sizes);
    CHECK(out == std::vector<std::string>{"s/s.cnv", "c/x.class", "s/other.cnv", "s/a.ann", "s/game.cnv", "c/x.ann",
                                          "s/dialogi.dta", "s/d1.ann"});
    // a table naming more than the cap is skipped, the rest still followed
    auto all = expandNamed({"s/big.cnv", "c/x.class"}, refs, sizes, nullptr);
    CHECK(all == std::vector<std::string>{"s/big.cnv", "c/x.class", "c/x.ann"});
}

TEST_CASE("startPacks: a scene's pack holds its start alone, each file in one pack at most") {
    std::map<std::string, std::vector<std::string>> scenes = {
        {"A", {"a/a.cnv", "boot/app.cnv", "a/1.ann", "common/x.ann", "a/2.ann", "a/1.ann"}},
        {"B", {"b/b.cnv", "common/x.ann", "b/1.ann"}},
        {"C", {"c/c.cnv", "common/x.ann"}},     // one file of its own: no pack
        {"START", {"boot/first.cnv", "boot/bkg.img"}},  // all of it in the boot
    };
    auto packs = startPacks({"boot/app.cnv", "boot/cursors.dat", "boot/first.cnv", "boot/bkg.img", "boot/app.cnv"}, scenes);
    REQUIRE(packs.size() == 3);
    // the boot first, in its order, a file once
    CHECK(packs[0].name == "_boot");
    CHECK(packs[0].files == std::vector<std::string>{"boot/app.cnv", "boot/cursors.dat", "boot/first.cnv", "boot/bkg.img"});
    // a scene's own start in the order it reads: not what the boot holds, not what another scene's start names
    CHECK(packs[1].name == "A");
    CHECK(packs[1].files == std::vector<std::string>{"a/a.cnv", "a/1.ann", "a/2.ann"});
    CHECK(packs[2].name == "B");
    CHECK(packs[2].files == std::vector<std::string>{"b/b.cnv", "b/1.ann"});
    std::map<std::string, int> held;
    for (auto& p : packs)
        for (auto& f : p.files) held[f]++;
    for (auto& [f, n] : held) CHECK(n == 1);
    CHECK(!held.count("common/x.ann"));
    CHECK(!held.count("c/c.cnv"));
    // a boot of one file makes no pack either
    CHECK(startPacks({"only"}, {}).empty());
}

TEST_CASE("choiceFolder: cutscene and minigame folders, not the shared ones") {
    CHECK(choiceFolder("dane/game/przygoda/cutscenki/04_nemo"));
    CHECK(choiceFolder("dane/game/przygoda/arcade"));
    CHECK_FALSE(choiceFolder("dane/game"));
    CHECK_FALSE(choiceFolder("dane/game/przygoda"));
    CHECK_FALSE(choiceFolder("wavs"));
    CHECK_FALSE(choiceFolder("common/classes"));
}

TEST_CASE("content hash: 16 hex chars, changes with the content") {
    std::string a = contentHash("");
    CHECK(a.size() == 16);
    CHECK(a.find_first_not_of("0123456789abcdef") == std::string::npos);
    CHECK(contentHash("abc") == contentHash("abc"));
    CHECK(contentHash("abc") != contentHash("abd"));
    CHECK(contentHash(std::string(8, '\0')) != contentHash(std::string(9, '\0')));
    std::string big(100000, 'x');
    std::string big2 = big;
    big2[54321] = 'y';
    CHECK(contentHash(big) != contentHash(big2));
}

TEST_CASE("deflated bundles: glued pieces and stored blocks make one raw deflate stream") {
    std::string text;
    for (int i = 0; i < 3000; i++) text += "the same words again, ";
    std::string noise;
    uint32_t x = 1;
    for (int i = 0; i < 200000; i++) noise += (char)((x = x * 1103515245u + 12345u) >> 24);
    const std::string h = "0123456789abcdef";
    std::string plain = bundleStart() + bundleFileHeader("a.ann", text.size(), h) + text +
                        bundleFileHeader("b.ogg", noise.size(), h) + noise + bundleFileHeader("e.txt", 0, h) +
                        bundleEnd("{}");
    std::string piece = deflatePiece(text);
    REQUIRE(!piece.empty());
    CHECK(piece.size() < text.size() / 10);
    CHECK(deflatePiece(noise).empty());  // does not shrink: goes stored
    CHECK(deflatePiece("").empty());
    // the api's way: stored headers between the pieces, a final stored block at the end
    std::string glued = storedBlocks(bundleStart()) + storedBlocks(bundleFileHeader("a.ann", text.size(), h)) + piece +
                        storedBlocks(bundleFileHeader("b.ogg", noise.size(), h)) + storedBlocks(noise) +
                        storedBlocks(bundleFileHeader("e.txt", 0, h)) + storedBlocks("") +
                        storedBlocks(bundleEnd("{}"), true);
    std::string out;
    CHECK(inflateRaw(glued, out));
    CHECK(out == plain);
    // a pack: the same stream, and each file's bytes of it (its header and piece) inflate by themselves with a
    // final block behind them: what a byte range of the pack brings
    std::vector<size_t> at;
    std::string pack = packBytes({{"a.ann", h, text, piece}, {"b.ogg", h, noise, ""}, {"e.txt", h, "", ""}}, "{}", at);
    CHECK(pack == kBundleZMagic + glued);
    REQUIRE(at.size() == 4);
    const std::string final = storedBlocks("", true);
    auto range = [&](size_t from, size_t to) {
        std::string got;
        CHECK(inflateRaw(pack.substr(at[from], at[to] - at[from]) + final, got));
        return got;
    };
    CHECK(range(0, 1) == bundleFileHeader("a.ann", text.size(), h) + text);
    CHECK(range(1, 2) == bundleFileHeader("b.ogg", noise.size(), h) + noise);
    CHECK(range(2, 3) == bundleFileHeader("e.txt", 0, h));
    CHECK(range(1, 3) == bundleFileHeader("b.ogg", noise.size(), h) + noise + bundleFileHeader("e.txt", 0, h));
    out.clear();
    CHECK(inflateRaw(pack.substr(at[3]), out));
    CHECK(out == bundleEnd("{}"));
    // cut short: an error, with what came before the cut
    out.clear();
    CHECK(!inflateRaw(std::string_view(glued).substr(0, glued.size() / 2), out));
    CHECK(out.size() > text.size());
    CHECK(plain.compare(0, out.size(), out) == 0);
}
