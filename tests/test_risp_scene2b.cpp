// the second half of risp's scene group (RiSP-piklib61/PIKLib61.dll):
// the CTextCoder over a CFile, CXString::indexOf / GetToken / Format / toDouble, the cnv element's
// double; the other games' paths unchanged
#include <doctest.h>

#include "engine/game.h"
#include "formats/textcoder.h"
#include "objects/behaviour.h"
#include "script/cnv.h"
#include "script/interp_risp.h"
#include "script/xstring.h"

#include <cstdio>
#include <functional>
#include <sys/wait.h>
#include <unistd.h>

using namespace bloomoo;

namespace {
struct RispScope {
    const engine::GameProfile* was;
    RispScope() : was(engine::swapGame(&engine::rispRow())) {}
    ~RispScope() { engine::swapGame(was); }
};

bool strictStops(const std::function<void()>& fn) {
    std::fflush(nullptr);
    pid_t pid = fork();
    if (pid == 0) {
        std::freopen("/dev/null", "w", stderr);
        std::freopen("/dev/null", "w", stdout);
        objects::strictMode() = true;
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return !(WIFEXITED(st) && WEXITSTATUS(st) == 0);
}

// the cipher the coder takes off: + getOffset(key) per char, the key stepping through the cycle
std::string code(const std::vector<std::vector<std::string>>& phys, int cycle) {
    std::string out = "{<C:" + std::to_string(cycle) + ">}\r\n";
    int key = 0;
    for (auto& line : phys) {
        for (auto& rec : line) {
            for (char c : rec) {
                out += (char)(c + (char)formats::textCoderOffset(key));
                key = key == cycle - 1 ? 0 : key + 1;
            }
            out += "<E>";
        }
        out += "\r\n";
    }
    return out;
}
}

TEST_CASE("risp CXString::indexOf 0x100553c0: a match ending on the last char is never found") {
    CHECK(script::indexOfRisp("ab<E>cd", "<E>", 0) == 2);
    CHECK(script::indexOfRisp("ab<E>", "<E>", 0) == -1);
    CHECK(script::indexOfRisp("ab<E>\n", "<E>", 0) == 2);
    CHECK(script::indexOfRisp("<E>x<E>y", "<E>", 1) == 4);
    CHECK(script::indexOfRisp("<E>x", "<E>", -5) == 0);
    CHECK(script::indexOfRisp("abc", "", 0) == -1);
    CHECK(script::indexOfRisp("abc", "abc", 0) == -1);
}

TEST_CASE("risp CTextCoder over a CFile: a plain file keeps each line's newline, the read past the end repeats the last") {
    // fgets keeps the '\n'; the last line read with its '\n' leaves feof clear, the next read fails and the buffer
    // still holds that line
    auto l = formats::readTextLinesRisp("A=1\r\nB=2\r\n");
    REQUIRE(l.size() == 3);
    CHECK(l[0] == "A=1\n");
    CHECK(l[1] == "B=2\n");
    CHECK(l[2] == "B=2\n");
    // a last line with no newline runs into the end: feof set, nothing more
    l = formats::readTextLinesRisp("A=1\r\nB=2");
    REQUIRE(l.size() == 2);
    CHECK(l[1] == "B=2");
    // an empty file: one failed read, the buffer never written (read as 0)
    l = formats::readTextLinesRisp("");
    REQUIRE(l.size() == 1);
    CHECK(l[0] == "");
    // ctrl-z ends a text mode file, a nul ends the CXString
    l = formats::readTextLinesRisp(std::string("A\0B\nC\x1a" "D\n", 9));
    REQUIRE(l.size() == 2);
    CHECK(l[0] == "A");
    CHECK(l[1] == "C");
}

TEST_CASE("risp CTextCoder: coded records, a short last line ends on the failed find, a full one decodes its first record again") {
    // a last physical line with fewer records than the cycle: the find after its last record fails, done, ""
    auto l = formats::readTextLinesRisp(code({{"OBJECT=A", "A:TYPE=INTEGER"}, {"A:VALUE=5"}}, 2));
    REQUIRE(l.size() == 4);
    CHECK(l[0] == "OBJECT=A");
    CHECK(l[1] == "A:TYPE=INTEGER");
    CHECK(l[2] == "A:VALUE=5");
    CHECK(l[3] == "");
    // a full last line: the next read fails, the buffer still holds that line, its first record decoded with the key
    // where it stands
    l = formats::readTextLinesRisp(code({{"AB", "CD"}}, 2));
    REQUIRE(l.size() == 3);
    CHECK(l[0] == "AB");
    CHECK(l[1] == "CD");
    CHECK(l[2] == "AB");
    l = formats::readTextLinesRisp(code({{"ABC", "DE"}}, 2));
    REQUIRE(l.size() == 3);
    // coded with keys 0 1 0 (offsets +1 -1 +1); after "ABC" + "DE" the key is 1, so read back with -(-1) -(+1) -(-1)
    CHECK(l[2] == std::string{(char)('A' + 2), (char)('B' - 2), (char)('C' + 2)});
    // a last record ending the file with no newline: indexOf never finds it
    l = formats::readTextLinesRisp("{<C:1>}\r\nA<E>");
    REQUIRE(l.size() == 1);
    CHECK(l[0] == "A<E>");
}

TEST_CASE("risp CTextCoder: cycle 0 divides by zero, a '>' before the number is a negative Mid") {
    CHECK(strictStops([] { formats::readTextLinesRisp("{<C:0>}\nA<E>\n"); }));
    CHECK(strictStops([] { formats::readTextLinesRisp("{<C:1}\nA<E>\n"); }));
    // a {<D: file has decode write its copy: a write, refused
    CHECK(strictStops([] { formats::readTextLinesRisp("{<D:1>}\nA<E>\n"); }));
    CHECK_FALSE(strictStops([] { formats::readTextLinesRisp("{<C:1>}\nA<E>\n"); }));
    CHECK(strictStops([] {
        std::string s = "X=1\n";
        formats::textCoderCodeRisp(&s, 3);
    }));
    CHECK_FALSE(strictStops([] {
        std::string s = "X=1\n";
        formats::textCoderDecodeRisp(&s);
        formats::textCoderCodeRisp(nullptr, 3);
    }));
}

TEST_CASE("risp CTextCoder::codeLine 0x1005acb0: cycle lines trimmed, tabs out, each char plus getOffset") {
    formats::TextCoderRisp c("{<C:2>}\n");
    CHECK(c.isCoded());
    CHECK(c.codeLine() == "");
    formats::TextCoderRisp p(" A\tB \nC\n");
    CHECK_FALSE(p.isCoded());
    CHECK(p.codeLine() == "");  // cycle 0: nothing
}

TEST_CASE("risp's cnv: the loader reads through the CFile coder, a DOUBLE's VALUE and a double literal are 0.0") {
    RispScope r;
    auto f = script::parseCnv("OBJECT=D\r\nD:TYPE=double\r\nD:VALUE=2.5\r\n");
    auto* e = f.find("D");
    REQUIRE(e);
    CHECK(e->get("VALUE") == "2.5");
    CHECK(e->getDouble("VALUE") == 0.0);
    // the last line read twice: its property appended again
    CHECK(e->props.size() == 3);
    CHECK(script::resolveRisp("2.5").toDbl() == 0.0);
    CHECK(script::resolveRisp("-1.25").toDbl() == 0.0);
    CHECK(script::resolveRisp("7").toInt() == 7);
}

TEST_CASE("risp CXString::GetToken 0x10054460: strtok, one saved place") {
    CHECK(script::getTokenRisp(",a,,b", ",", true) == "a");
    CHECK(script::getTokenRisp("", ",", false) == "b");
    CHECK(script::getTokenRisp("", ",", false) == "");
    CHECK(script::getTokenRisp("", ",", false) == "");
    CHECK(script::getTokenRisp("x y", " ", true) == "x");
    CHECK(script::getTokenRisp("ignored", " ", false) == "y");
}

TEST_CASE("risp CXString::Format 0x100548b0..0x10054a80: sprintf into 256 bytes") {
    CHECK(script::formatRisp("%s.ann", std::string("a")) == "a.ann");
    CHECK(script::formatRisp("%s%d", std::string("a"), 3) == "a3");
    CHECK(script::formatRisp("%s%d%s", std::string("a"), 3, std::string("b")) == "a3b");
    CHECK(script::formatRisp("%s%d,%d", std::string("a"), 3, 4) == "a3,4");
    CHECK(strictStops([] { script::formatRisp("%s", std::string(300, 'x')); }));
}

TEST_CASE("the other games keep the CTextFileReader coder and atof doubles") {
    auto f = script::parseCnv("OBJECT=D\r\nD:TYPE=DOUBLE\r\nD:VALUE=2.5\r\n");
    auto* e = f.find("D");
    REQUIRE(e);
    CHECK(e->getDouble("VALUE") == 2.5);
    CHECK(e->props.size() == 2);
}
