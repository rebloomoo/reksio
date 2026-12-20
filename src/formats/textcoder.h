#pragma once
// text files (.cnv .def .seq .class ...) with the optional {<C:n>} cipher.
// mirrors CTextFileReader + CTextCoder from the original dll.
#include <cstdint>
#include <string>
#include <vector>

namespace bloomoo::formats {

// plain line reader (CTextFileReader 0x1000344f, load 0x100016a4), same quirks as getLine:
// splits on '\n', never scans the final byte of the buffer.
class TextFileReader {
public:
    explicit TextFileReader(std::string data);
    // CTextFileReader(CWindow*, char*, int) N 0x100d8c80 / W 0x100d8d00: +0x10 the position 0,
    // +0x14 the length n, +0x18 the buffer (not copied), +0x1c 0; the window is not kept. no
    // reference but the export table (unreachable in RiKN/RiKwA); a negative n reads as at its end
    TextFileReader(const char* buf, int32_t n) : buf_(n > 0 ? std::string(buf, (size_t)n) : std::string()) {}
    // CTextFileReader::eof 0x10003c47
    bool eof() const { return pos_ >= (long)buf_.size(); }
    std::string getLine();
    // CTextFileReader::reset 0x10002aa4
    void reset() { pos_ = 0; }

private:
    std::string buf_;
    long pos_ = 0;
};

// CTextCoder::getOffset 0x1000226b: offset added to plain bytes by the encoder at key index i
int textCoderOffset(int i);

class TextCoder {
public:
    explicit TextCoder(std::string data);
    bool isCoded() const { return coded_; }  // CTextCoder::isCoded 0x10005d5d
    int cycle() const { return cycle_; }
    // CTextCoder::setCycle(int) N 0x100ffa40 / W 0x101002c0: +0x28 = n. no reference but the export
    // table (unreachable in RiKN/RiKwA)
    void setCycle(int n) { cycle_ = n; }
    bool eof() const;
    std::string getLine();

private:
    bool cycleZero();
    TextFileReader reader_;
    bool coded_ = false;
    bool done_ = false;
    int cycle_ = 0;
    int key_ = 0;
    int linesRead_ = 0;
    long findPos_ = 0;
    std::string phys_;
};

// CTextCoder::code(src, dst, key) N 0x100ffc80 / W 0x10100500 and decode(src, dst) N 0x100ffee0 / W 0x10100760
// (statics, port-rikn-2 from the listings): a new CTextCoder of src (mode 0 / 1); opened (+8 0) and not coded (code)
// or coded (decode, vt 0x38 == 1): a new CFile(dst, 0xe), which is a write: refused here (a strict stop), so +8 is
// set and nothing is written; opened it would get, for code, putLine of Format("{<C:%d>}\n", key) and +0x28 = key,
// then while not eof (vt 0x2c) each vt 0x34 line of a length above 0 put (vt 0x50); for decode each vt 0x30 line
// put; then the CFile closed (vt 0x44). the CFile and the coder deleted. srcData null: src does not open.
// unreachable in RiKN/RiKwA: no reference but the export table
void textCoderCode(const std::string* srcData, int key);
void textCoderDecode(const std::string* srcData);

// reads every logical line, the way the cnv loader does
std::vector<std::string> readTextLines(const std::string& data);

// risp's CTextCoder over a CFile (textcoder_risp.cpp, built only where risp is: reached through
// GameProfile::textLinesRisp). getLine gives the line without the "\n" the dll adds
class TextCoderRisp {
public:
    explicit TextCoderRisp(const std::string& data);
    bool isCoded() const { return coded_; }  // CTextCoder::isCoded 0x1005b220 (vt 0x30): +0x3c
    int cycle() const { return cycle_; }
    bool eof() const;
    std::string getLine();
    std::string codeLine();

private:
    std::string fileLine(bool loaderChain);
    std::string buf_;
    size_t pos_ = 0;
    bool eof_ = false;
    std::string stale_;
    bool coded_ = false;
    bool done_ = true;
    int cycle_ = 0;
    int key_ = 0;
    int linesRead_ = 0;
    int findPos_ = 0;
    std::string phys_;
};
std::vector<std::string> readTextLinesRisp(const std::string& data);
void textCoderCodeRisp(const std::string* srcData, int key);
void textCoderDecodeRisp(const std::string* srcData);

// encodes lines back with a given cycle (used by tests and save writers)
std::string encodeText(const std::vector<std::string>& lines, int cycle);

}
