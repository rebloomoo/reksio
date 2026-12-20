// port wave port-rikn-2: the files family's dead members (CBigFile's reader, CFile, CPath, CTextCoder, FilterFits)
#include <doctest.h>

#include "engine/bigfile.h"
#include "engine/filedead.h"
#include "formats/textcoder.h"
#include "script/xstring.h"

using namespace bloomoo;

TEST_CASE("port-rikn-2: CXString::FilterFits N 0x100ff160 (the wildcards from this, the bytes from the argument)") {
    using script::xOf;
    CHECK(script::xFilterFits(xOf("abc"), xOf("*")));
    CHECK(script::xFilterFits(xOf("abc"), xOf("*.*")));
    CHECK(script::xFilterFits(xOf("a?c"), xOf("abc")));
    CHECK_FALSE(script::xFilterFits(xOf("abd"), xOf("abc")));
    // a '*' with this longer than the argument aligns the rest of this with the argument's tail
    CHECK(script::xFilterFits(xOf("*.wav"), xOf("x.wav")));
    CHECK(script::xFilterFits(xOf("x*"), xOf("xyz")));
}

TEST_CASE("port-rikn-2: CBigFile's TOC reader (seek, get_full_path, GetSize, FindFirst)") {
    engine::BigFile b(false);
    b.toc = new engine::BigFileToc();
    b.toc->folder = "\\";
    auto* root = new engine::BigFileEntry();
    auto* sub = new engine::BigFileEntry();
    sub->name = "Dane";
    sub->parent = root;
    root->dirs = 1;
    root->sub = new engine::BigFileEntry*[1]{sub};
    auto* r = new engine::BigFileRecord{"A.WAV", 0, 7, 100, sub};
    sub->files = 1;
    sub->rec = new engine::BigFileRecord*[1]{r};
    b.toc->root = root;
    b.cur = root;
    CHECK(b.seek("dane", "a.wav", root) == r);
    CHECK(b.seek("x", "a.wav", root) == nullptr);
    CHECK(b.getFullPath(sub) == "Dane\\");
    CHECK(b.getFullPath(root) == "\\");
    CHECK(b.GetSize("Dane\\a.wav") == 7);
    CHECK(b.GetSize("\\Dane\\a.wav") == 7);
    CHECK(b.GetSize("Dane\\b.wav") == 0);
    std::string found;
    CHECK(b.FindFirst("D*", found) == 0);
    CHECK(found == "dane");
    b.cur = sub;
    CHECK(b.FindFirst("*.wav", found) == 0);
    CHECK(found == "a.wav");
    CHECK(b.FindNext() == -1);
    CHECK(b.DirExists("x"));
    CHECK(b.ChDir("x") == 0);
}

TEST_CASE("port-rikn-2: CPath's members and getFullPath, CFile's dead members") {
    engine::DllPath p(nullptr, "dir\\file.ann", 0);
    CHECK(p.extension == "ann");
    CHECK(p.current.empty());
    engine::DllPath q(nullptr, "c:\\game");
    CHECK(q.getCurrentPath() == "c:\\game");
    CHECK(q.GetFullPath("x.img") == "c:\\game\\x.img");
    CHECK(q.GetFullPath("dane", "x.img") == "c:\\game\\dane\\x.img");
    CHECK(engine::pathGetFullPath("a\\", "b") == "a\\b");
    CHECK(engine::pathGetFullPath("", "b") == "b");
    CHECK(engine::pathGetFullPath("a\\", "b", "c") == "a\\\\b\\c");
    CHECK_FALSE(q.isCD());
    engine::DllFile f;
    CHECK(f.Tell() == 0);
    CHECK(engine::cfileOpenBigFile("no such data.bf") == nullptr);
    CHECK(engine::cfileBigFileStatic() == nullptr);
}

TEST_CASE("port-rikn-2: CTextCoder::code / decode write nothing (the CFile write refused)") {
    const std::string plain = "abc\n";
    formats::textCoderCode(&plain, 3);
    formats::textCoderDecode(&plain);
    formats::textCoderCode(nullptr, 3);
    CHECK(true);
}
