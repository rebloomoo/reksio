#pragma once
// the net's HTTP header reader: a line reader over the response text and the parser that takes
// its Content-Length. N and W the same code. unreachable in RiKN/RiKwA: the parser N 0x100e4a60 /
// W 0x100e4ae0, its dtor N 0x100e4b40 / W 0x100e4bc0 and the reader's deleting dtor N 0x100e4920
// have no reference at all; the reader's ctor, atEnd, nextLine and dtor (N 0x1002b360,
// 0x1002b3b0, 0x1002b3d0, 0x1002b390) and the Content-Length line N 0x100e4950 are called only
// from those
#include "script/xstring.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace bloomoo::engine {

struct HttpLineReader {
    // N 0x1002b360 / W 0x1002b6b0: the CXString(text), +0x10 the length given (not the text's),
    // +0x14 0. the dtor N 0x1002b390 frees the text (memory only)
    HttpLineReader(const char* text, int len) : text(script::xOf(text)), length(len) {}
    // N 0x1002b3b0 / W 0x1002b700: +0x10 <= +0x14
    bool atEnd() const { return length <= pos; }
    // N 0x1002b3d0 / W 0x1002b720
    std::string nextLine();

    script::XStr text;  // +0
    int length;         // +0x10
    int pos = 0;        // +0x14
};

struct HttpHeader {
    // N 0x100e4a60 / W 0x100e4ae0: +4 0, +0 a new reader(text, len), then every line to
    // contentLengthLine until atEnd
    HttpHeader(const char* text, int len);
    // N 0x100e4950 / W 0x100e49d0
    void contentLengthLine(const std::string& line);

    std::unique_ptr<HttpLineReader> reader;  // +0, deleted by ~ N 0x100e4b40
    int contentLength = 0;                   // +4
};

// wininet's HttpQueryInfoA and GetLastError as the query helper calls them. query: buf null asks
// for the size only (len written either way); false is the call's failure
struct HttpQueryOs {
    virtual ~HttpQueryOs() = default;
    virtual bool query(uintptr_t request, uint32_t level, std::vector<uint8_t>* buf, uint32_t& len) = 0;
    virtual uint32_t lastError() = 0;
};
// every query refused: strict stops, the guard is a failure with GetLastError 0
HttpQueryOs& refusedHttpQueryOs();

// N 0x100e4b70 / W 0x100e4bf0 (lst): len 0, HttpQueryInfoA(request, level, null, &len, null); a
// success gives null. then while it fails: GetLastError 0x2f76 (ERROR_HTTP_HEADER_NOT_FOUND) or
// anything but 0x7a (ERROR_INSUFFICIENT_BUFFER): null; else new[len + 1] and the query again into
// it (an earlier buffer leaked); a success gives that buffer (has == false: the null). unreachable
// in RiKN/RiKwA: its callers are 0x100e4a60's chain (no reference) and CInternet::GET's row (no
// INTERNET element)
std::vector<uint8_t> httpQueryInfo(uintptr_t request, uint32_t level, bool& has,
                                   HttpQueryOs& os = refusedHttpQueryOs());

}
