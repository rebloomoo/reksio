#include "formats/textcoder.h"

#include "objects/behaviour.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace bloomoo::formats {

// CTextFileReader::load 0x100d8b70 (RiKWA, thunk 0x100016b3): CFile flags 9, "rt", so the crt's text
// mode reads it: \r\n comes back as \n and a ctrl-z is the end of the file. a coded file only
// sees this in its line breaks, Bdash.cnv in RiKWA's patched release is plain and needs it
TextFileReader::TextFileReader(std::string data) {
    buf_.reserve(data.size());
    for (size_t i = 0; i < data.size(); i++) {
        if (data[i] == 0x1a) break;
        if (data[i] == '\r' && i + 1 < data.size() && data[i + 1] == '\n') continue;
        buf_ += data[i];
    }
}

// CTextFileReader::getLine 0x100021b2: nothing at all without a buffer (empty file), else
// scans while pos + n < size - 1, so the last byte is never looked at and a line without
// '\n' loses it. reading past the end gives "" and still moves pos on by one
std::string TextFileReader::getLine() {
    if (buf_.empty()) return "";
    long n = 0;
    long size = (long)buf_.size();
    if (pos_ < size - 1) {
        do {
            if (buf_[pos_ + n] == '\n') break;
            n++;
        } while (pos_ + n < size - 1);
    }
    std::string out = n > 0 ? buf_.substr(pos_, n) : std::string();
    // strncpy stops at nul
    size_t z = out.find('\0');
    if (z != std::string::npos) out.resize(z);
    pos_ += n + 1;
    return out;
}

// CTextCoder::getOffset 0x1000226b
int textCoderOffset(int i) {
    int sign = (i % 2 != 0) ? -1 : 1;
    return ((i + 2) / 2) * sign;
}

// CTextCoder::CTextCoder 0x10004264 / 0x100062cb zero key, line and find counters and set
// the done flag, CTextCoder::init 0x100ff260 clears it once the file is open, reads the first
// line and checks "{<C:" then "{<D:". the cycle is atoi (CXString::toNumber 0x10005dad) of
// Mid(Find(':') + 1, Find('>')). a {<D: header also writes a decoded copy (decode 0x10005885)
// unless the caller says not to, that dev feature is left out
TextCoder::TextCoder(std::string data) : reader_(std::move(data)) {
    done_ = false;
    std::string first = reader_.getLine();
    if (first.rfind("{<C:", 0) == 0 || first.rfind("{<D:", 0) == 0) {
        size_t gt = first.find('>');
        size_t colon = first.find(':');
        if ((gt == std::string::npos || gt < colon + 1) && objects::strictMode())
            objects::strictCrash("CTextCoder::init 0x100ff260 (Mid with a negative length)");
        std::string num = gt == std::string::npos || gt < colon + 1 ? first.substr(colon + 1)
                                                                   : first.substr(colon + 1, gt - colon - 1);
        coded_ = true;
        cycle_ = std::atoi(num.c_str());
    } else {
        coded_ = false;
        reader_.reset();
    }
}

// CTextCoder::_eof 0x100072e8
bool TextCoder::eof() const {
    if (coded_) return done_;
    return reader_.eof();
}

// CTextCoder::getLine 0x100ff5a0. one local holds the physical line and then the decoded
// one: when no "<E>" is left (or done is already set) the call returns the physical line it
// just read, or "" when it read none
std::string TextCoder::getLine() {
    std::string out;
    if (!coded_ || (cycle_ == 0 ? cycleZero() : linesRead_ % cycle_ == 0)) {
        findPos_ = 0;
        out = reader_.getLine();
        phys_ = out;
    }
    if (!done_ && coded_) {
        long start = findPos_;
        // CXString::indexOf 0x10006811
        size_t hit = phys_.find("<E>", (size_t)std::max(start, 0L));
        if (hit == std::string::npos) {
            findPos_ = -1;
            done_ = true;
        } else {
            findPos_ = (long)hit;
            out = "";
            // CXString::Mid(start, hit) 0x10005bcd
            for (long i = start; i < (long)hit; i++) {
                out += (char)(phys_[i] - (char)textCoderOffset(key_));
                key_ = (key_ == cycle_ - 1) ? 0 : key_ + 1;
            }
            linesRead_++;
            findPos_ += 3;
        }
    }
    return out;
}

// linesRead % 0 is an integer divide by zero in the dll
bool TextCoder::cycleZero() {
    if (objects::strictMode()) objects::strictCrash("CTextCoder::getLine 0x100ff5a0 (cycle 0)");
    return true;
}

// what the cnv loader does: while (!_eof()) getLine()
std::vector<std::string> readTextLines(const std::string& data) {
    std::vector<std::string> lines;
    TextCoder tc(data);
    while (!tc.eof()) lines.push_back(tc.getLine());
    return lines;
}

// rewrite helper for tests, same per char step as CTextCoder::codeLine 0x10001703
// (char + getOffset(key)) but without its trim and tab handling
std::string encodeText(const std::vector<std::string>& lines, int cycle) {
    std::string out = "{<C:" + std::to_string(cycle) + ">}\r\n";
    int key = 0;
    int col = 0;
    for (const auto& l : lines) {
        for (char c : l) {
            out += (char)(c + (char)textCoderOffset(key));
            key = (key == cycle - 1) ? 0 : key + 1;
        }
        out += "<E>";
        if (++col == cycle) {
            out += "\r\n";
            col = 0;
        }
    }
    out += "\r\n";
    return out;
}

void textCoderCode(const std::string* srcData, int key) {
    (void)key;
    if (!srcData) return;
    TextCoder c(*srcData);
    if (c.isCoded()) return;
    if (objects::strictMode()) objects::strictCrash("CTextCoder::code 0x100ffc80 (CFile(dst, 0xe): a write)");
}

void textCoderDecode(const std::string* srcData) {
    if (!srcData) return;
    TextCoder c(*srcData);
    if (!c.isCoded()) return;
    if (objects::strictMode()) objects::strictCrash("CTextCoder::decode 0x100ffee0 (CFile(dst, 0xe): a write)");
}

}
