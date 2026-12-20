#include "engine/httpheader.h"

#include "objects/behaviour.h"

namespace bloomoo::engine {

namespace {
// CXString::indexOf 0x10006811 (the CXString vtable's slot 1): a start below 0 taken as 0, the
// first match, else -1
int indexOf(const std::string& s, const std::string& what, int from) {
    if (from < 0) from = 0;
    size_t i = s.find(what, (size_t)from);
    return i == std::string::npos ? -1 : (int)i;
}
}

// "" past the length; else the text's indexOf("\n", +0x14) (vt 4), -1 taken as the length; the
// line is Mid(+0x14, found - 1), which drops the byte before the "\n" (the "\r" of an HTTP line,
// or a real byte of a bare "\n" line); +0x14 = found + 1. a "\n" right at +0x14 is a Mid of a
// negative count (strict stops)
std::string HttpLineReader::nextLine() {
    if (pos >= length) return "";
    int found = indexOf(text.text, "\n", pos);
    if (found == -1) found = length;
    std::string line = script::xMid(text, pos, found - 1).text;
    pos = found + 1;
    return line;
}

HttpHeader::HttpHeader(const char* text, int len) : reader(std::make_unique<HttpLineReader>(text, len)) {
    while (!reader->atEnd()) contentLengthLine(reader->nextLine());
}

// startsWith("Content-Length"): +4 = toNumber(AllTrim(Right(indexOf(":", 0) + 1), ' ')); no ':'
// takes the whole line (Right(0)), whose number is 0
void HttpHeader::contentLengthLine(const std::string& line) {
    if (!script::startsWith(line, "Content-Length")) return;
    int i = indexOf(line, ":", 0) + 1;
    contentLength = script::toNumber(script::allTrim(script::xRight(script::xOf(line), i).text, ' '));
}

HttpQueryOs& refusedHttpQueryOs() {
    struct Refused : HttpQueryOs {
        bool query(uintptr_t, uint32_t, std::vector<uint8_t>*, uint32_t&) override {
            if (objects::strictMode()) objects::strictCrash("HttpQueryInfoA (refused: N 0x100e4b70)");
            return false;
        }
        uint32_t lastError() override { return 0; }
    };
    static Refused r;
    return r;
}

std::vector<uint8_t> httpQueryInfo(uintptr_t request, uint32_t level, bool& has, HttpQueryOs& os) {
    has = false;
    uint32_t len = 0;
    if (os.query(request, level, nullptr, len)) return {};
    while (true) {
        if (os.lastError() == 0x2f76) return {};
        if (os.lastError() != 0x7a) return {};
        std::vector<uint8_t> buf((size_t)len + 1, 0);
        if (os.query(request, level, &buf, len)) {
            has = true;
            return buf;
        }
    }
}

}
