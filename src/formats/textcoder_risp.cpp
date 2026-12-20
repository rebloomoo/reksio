// risp's CTextCoder (RiSP-piklib61/PIKLib61.dll, read with rea ghidra on the p6 server). PIKLib61's coder reads through a CFile (fopen "rt", fgets) where the other dlls have a
// CTextFileReader: a plain line keeps its '\n', the end of the file is feof (set by the read that runs into it, not
// by the one that ends on the last '\n'), and the read after that fails and leaves fgets' buffer as it was, so the
// line before comes out once more. GameProfile::textLinesRisp
#include "formats/textcoder.h"

#include "objects/behaviour.h"
#include "script/xstring.h"

#include <cstdlib>

namespace bloomoo::formats {

namespace {

// CFile(name, 9) 0x1001a2a0 / Open 0x1001a3c0: mode 9 is 'r' and 't', fopen "rt": the crt's text mode reads CR LF
// as LF and a ctrl-z ends the file
std::string textMode(const std::string& data) {
    std::string out;
    out.reserve(data.size());
    for (size_t i = 0; i < data.size(); i++) {
        if (data[i] == 0x1a) break;
        if (data[i] == '\r' && i + 1 < data.size() && data[i + 1] == '\n') continue;
        out += data[i];
    }
    return out;
}

// the C string a CXString(char*) takes: up to the first nul
std::string cstr(const std::string& s) { return std::string(s.c_str()); }

}

TextCoderRisp::TextCoderRisp(const std::string& data) : buf_(textMode(data)) {
    // CTextCoder(CXString, bool) 0x1005a7c0: +0x38 the CFile, +0x3c coded 0, +0x40 cycle 0, +0x44 key 0, +0x48
    // done 1, +0x4c find 0, +0x50 lines 0, +0x54 the physical line. the CFile opened (the port has the data: no
    // error), done 0 and the first line read
    done_ = false;
    std::string first = fileLine(false);
    const bool c = first.rfind("{<C:", 0) == 0;
    if (c || first.rfind("{<D:", 0) == 0) {
        // Mid(Find(':') + 1, Find('>')) 0x10054240: new(to - from + 1) and strncpy of to - from; a '>' before the
        // number (or none) is a negative count, a crash
        size_t gt = first.find('>');
        size_t colon = first.find(':');
        const bool bad = gt == std::string::npos || gt < colon + 1;
        if (bad && objects::strictMode())
            objects::strictCrash("CTextCoder::CTextCoder 0x1005a7c0 (Mid with a negative length)");
        std::string num = bad ? first.substr(colon + 1) : first.substr(colon + 1, gt - colon - 1);
        coded_ = true;
        // CXString::toNumber 0x10054d50: atoi
        cycle_ = std::atoi(num.c_str());
        // CMElementsLoader::load 0x10042df0 passes false: a "{<D:" file also has decode(name, name + "_decoded")
        // 0x1005b0d0 write its decoded copy, a CFile opened for writing: refused here
        if (!c && objects::strictMode()) objects::strictCrash("CTextCoder::decode 0x1005b0d0 (CFile(dst): a write)");
    } else {
        coded_ = false;
        // CFile::Seek(0, 0) 0x1001a700: fseek clears the end flag
        pos_ = 0;
        eof_ = false;
    }
}

// CFile::getLine 0x1001a800: fgets(buf, 0x2800, fp), the buffer not cleared: at most 0x27ff bytes, through the
// '\n'; a read that runs into the end sets the end flag; one with nothing left fails and leaves the buffer, so the
// CXString is the line that buffer held. the loader's reads (load 0x100426b0, getLine 0x10042490, vt 0x28) all come
// through one call chain, one buffer: the last line read there. the ctor's own read is another chain (its buffer
// held nothing this port can know: read as 0)
std::string TextCoderRisp::fileLine(bool loaderChain) {
    if (pos_ >= buf_.size()) {
        eof_ = true;
        return loaderChain ? stale_ : std::string();
    }
    std::string got;
    while (got.size() < 0x27ff) {
        if (pos_ >= buf_.size()) {
            eof_ = true;
            break;
        }
        const char ch = buf_[pos_++];
        got += ch;
        if (ch == '\n') break;
    }
    got = cstr(got);
    if (loaderChain) stale_ = got;
    return got;
}

// CTextCoder::_eof 0x1005aaa0 (vt 0x24): coded, the done byte; else CFile::eof 0x1001a910, the stream's end flag
bool TextCoderRisp::eof() const { return coded_ ? done_ : eof_; }

// CTextCoder::getLine 0x1005aaf0 (vt 0x28), without the "\n" (0x100a15c0) it adds to what it gives (the loader's
// line, script/cnv.cpp loaderLine, adds it). not coded, or every cycle-th line: find 0 and a physical line read
// (+0x54). then, not done: coded, indexOf("<E>", find) (0x100553c0, vt 0x20) into find; -1 sets done (the call
// gives the physical line it read, or ""), else Mid(the old find, the hit), each char less getOffset(key) (vt
// 0x20), the key stepping to 0 after cycle - 1, the lines + 1 and find + 3. still not done: done = CFile::eof
std::string TextCoderRisp::getLine() {
    std::string out;
    bool read = !coded_;
    if (!read) {
        // the lines % cycle: an integer divide by zero in the dll when the cycle is 0
        if (cycle_ == 0) {
            if (objects::strictMode()) objects::strictCrash("CTextCoder::getLine 0x1005aaf0 (cycle 0)");
            read = true;
        } else {
            read = linesRead_ % cycle_ == 0;
        }
    }
    if (read) {
        findPos_ = 0;
        out = fileLine(true);
        phys_ = out;
    }
    if (!done_) {
        if (coded_) {
            const int start = findPos_;
            findPos_ = script::indexOfRisp(phys_, "<E>", start);
            if (findPos_ == -1) {
                done_ = true;
            } else {
                // Mid(start, hit): strncpy, nothing past a nul (the physical line has none)
                std::string rec = phys_.substr((size_t)start, (size_t)(findPos_ - start));
                out.clear();
                for (char ch : rec) {
                    // operator+=(char) 0x10053c40 writes at Length (strlen): a nul adds nothing
                    const char d = (char)(ch - (char)textCoderOffset(key_));
                    if (d != '\0') out += d;
                    key_ = key_ == cycle_ - 1 ? 0 : key_ + 1;
                }
                linesRead_++;
                findPos_ += 3;
            }
        }
        if (!done_) done_ = eof_;
    }
    return out;
}

// CTextCoder::codeLine 0x1005acb0 (vt 0x2c), without its last "\n": not coded and a cycle above 0, cycle times: not at
// the end of the file, a line read (CFile::getLine), AllTrim(' '), its tabs taken out (replace 0x10055250), a last
// '\n' cut; each char plus getOffset(key), the key stepping as getLine's; "<E>" added and the lines + 1. only
// CTextCoder::code 0x1005aef0 calls it, after its CFile(dst) opened for writing: never here
std::string TextCoderRisp::codeLine() {
    std::string out;
    if (coded_ || cycle_ <= 0) return out;
    for (int i = 0; i < cycle_; i++) {
        if (eof_) continue;
        std::string l = fileLine(true);
        size_t a = l.find_first_not_of(' ');
        size_t b = l.find_last_not_of(' ');
        l = a == std::string::npos ? std::string() : l.substr(a, b - a + 1);
        std::string t;
        for (char ch : l)
            if (ch != '\t') t += ch;
        if (!t.empty()) {
            if (t.back() == '\n') t.pop_back();
            for (char ch : t) {
                const char e = (char)(ch + (char)textCoderOffset(key_));
                if (e != '\0') out += e;
                key_ = key_ == cycle_ - 1 ? 0 : key_ + 1;
            }
        }
        out += "<E>";
        linesRead_++;
    }
    return out;
}

// what CMElementsLoader::load 0x100426b0 reads: while (!_eof()) getLine()
std::vector<std::string> readTextLinesRisp(const std::string& data) {
    std::vector<std::string> lines;
    TextCoderRisp tc(data);
    while (!tc.eof()) lines.push_back(tc.getLine());
    return lines;
}

// CTextCoder::code(src, dst, n) 0x1005aef0: a new CTextCoder(src, false) (operator new 0x74); opened and not coded
// (vt 0x30): a new CFile(dst, 0xe) (a write: refused here, a strict stop, so its error is set and nothing more
// happens), setCycle(n); opened it would get Format("{<C:%d>}") (0x100a2818) put, then every codeLine of a length
// above 0 put while the coder is not at its end, and be closed. the CFile and the coder deleted (vt 0). srcData null:
// src does not open. CMElementsLoader::load 0x10042df0 calls it under a command line switch (the CCommandLine6 at the
// window's +0x64 +0x1c)
void textCoderCodeRisp(const std::string* srcData, int key) {
    (void)key;
    if (!srcData) return;
    TextCoderRisp c(*srcData);
    if (c.isCoded()) return;
    if (objects::strictMode()) objects::strictCrash("CTextCoder::code 0x1005aef0 (CFile(dst, 0xe): a write)");
}

// CTextCoder::decode(src, dst) 0x1005b0d0: as code, for a coded src (vt 0x30 == 1): each getLine (vt 0x28) put
void textCoderDecodeRisp(const std::string* srcData) {
    if (!srcData) return;
    TextCoderRisp c(*srcData);
    if (!c.isCoded()) return;
    if (objects::strictMode()) objects::strictCrash("CTextCoder::decode 0x1005b0d0 (CFile(dst, 0xe): a write)");
}

}
