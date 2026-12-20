#pragma once
// helpers mirroring CXString behaviour (atoi/atof conversions, _fcvt doubles, trims)
#include <string>
#include <vector>

namespace bloomoo::script {

int toNumber(const std::string& s);       // atoi
double toDouble(const std::string& s);    // atof
std::string intToString(int v);           // _itoa base 10
std::string doubleToString(double v);     // CXString::toString(double), 5 decimals via _fcvt
std::string upper(const std::string& s);
std::string lower(const std::string& s);
bool equalsIgnoreCase(const std::string& a, const std::string& b);
int compareBytes(const std::string& a, const std::string& b);  // strcmp sign
std::string allTrim(const std::string& s, char c = ' ');
bool startsWith(const std::string& s, const std::string& p);
bool endsWith(const std::string& s, const std::string& p);
// CXString::Right(i): substring from index i
std::string fromIndex(const std::string& s, int i);
// CXString::Mid(a, b): [a, b)
std::string midRange(const std::string& s, int a, int b);
std::string leftN(const std::string& s, int n);
// CStringTokenizer: split on any delimiter char, empty tokens skipped
std::vector<std::string> tokenize(const std::string& s, const std::string& delims);
// CMC_Variable::isNumber
bool isNumberLiteral(const std::string& s);
// CMC_Double::round, halves away from zero
int roundHalfAway(double v);
int countChar(const std::string& s, char c);
// riwc's and ric's CXString::toString(double) (GameProfile::doubleToString) and CXString::FindLast(char), shared
// by both (xstring.cpp)
std::string doubleToStringRiwcRic(double v);
// riu's CXString::toString(double) 0x100952b0 (xstring_riu.cpp)
std::string doubleToStringRiu(double v);
// xstring_risp.cpp: CXString::toString(double) 0x10055140
std::string doubleToStringRisp(double v);
// xstring_risp.cpp (risp-scene2b): PIKLib61's CXString members the other groups call
// CXString::indexOf(CXString, int) 0x100553c0 (CXString vt 0x20): a negative start counts as 0, and i runs while
// i < Length - sub's Length, so a match ending on the last char is never found (-1)
int indexOfRisp(const std::string& s, const std::string& sub, int start);
// CXString::GetToken(CXString delims, bool first) 0x10054460: strtok over a copy (+0x1c, made again when first),
// the crt's one saved place shared by every caller; null: ""
std::string getTokenRisp(const std::string& text, const std::string& delims, bool first);
// its strtok place: the text of the last "first" call and where the next token starts (npos: none left). a save
// state holds it (xstring_state_risp.cpp)
struct TokenPlaceRisp {
    std::string buf;
    size_t pos = std::string::npos;
};
TokenPlaceRisp& tokenPlaceRisp();
// CXString::Format(char*, CXString[, int[, CXString | int]]) 0x100548b0 / 0x10054940 / 0x100549d0 / 0x10054a80:
// sprintf into a 256 byte stack buffer, then operator=(char*). no reference but the export table (unreachable in risp)
std::string formatRisp(const char* fmt, const std::string& a);
std::string formatRisp(const char* fmt, const std::string& a, int b);
std::string formatRisp(const char* fmt, const std::string& a, int b, const std::string& c);
std::string formatRisp(const char* fmt, const std::string& a, int b, int c);
// CXString::toDouble 0x10043570 (one body with CMProperty::getDoubleValue): FLD 0.0 (0x100725a0), RET
inline double toDoubleRisp(const std::string&) { return 0.0; }
int findLastNoStart(const std::string& s, char ch);

struct Value;

// CXString as the runner's string methods use it: text up to the first NUL, the stored length
// (+4, larger than the text after a padding Left or Mid) and the capacity (+8)
struct XStr {
    std::string text;
    int len = 0;
    int cap = 0x20;
};
// the capacity CXString(char*) 0x1000efd0 gives
int xCapOf(int len);
XStr xOf(const std::string& cstr);
XStr xOf(const Value& v);
// Left 0x100fd0f0, Right 0x100fd3e0, Mid 0x100fd2f0 (start, end), operator+ 0x100fdc10, operator= 0x100fc5c0,
// replace 0x100fe8b0.
// where the dll crashes, overruns the block or reads foreign bytes, strict mode stops and the
// default build clamps
XStr xLeft(const XStr& s, int n);
XStr xRight(const XStr& s, int i);
XStr xMid(const XStr& s, int a, int b);
XStr xConcat(const XStr& a, const XStr& b);
XStr xReplace(const XStr& s, const XStr& from, const XStr& to);
void xAssign(XStr& dst, const XStr& src);
// CXString::operator=(char*) N 0x100fc690 / W 0x100fcee0 (masked the same): a null pointer changes nothing;
// else the length by the strlen loop; below the capacity (+8) the text is copied into the buffer; at the
// capacity or above the buffer is freed, the capacity becomes length + 0x20 and a new length + 0x21 block
// takes the text; +4 = the length either way. the port's std::string assignments stand for it where only
// the text is read (its 134 callers through the stub N 0x10007af9)
void xAssign(XStr& dst, const char* src);
// CXString::operator=(double) N 0x100fc850 / W 0x100fd0a0 (masked the same): _gcvt(v, 9) into a 12 byte stack
// buffer, then strcpy into the block (+0xc) with no capacity test and +4 = the strlen; +8 unchanged. a text past 11
// bytes runs into the security cookie and the check at the return ends the process (a strict stop); a text past
// the block runs over the heap after it (the port keeps the text)
void xAssignDouble(XStr& dst, double v);
// FilterFits(CXString) N 0x100ff160 / W 0x100ff9e0 (port-rikn-2, from the listing): the argument "*" or "*.*" (whole
// compares of its buffer): true; else over the argument's length j, with k 0: this byte [j + k] '?' passes; '*' with
// this +4 longer than the argument sets k = this +4 - the argument's +4, else with this [j + k + 1] a nul ends true;
// any other byte must be the argument's byte j (else false); the walk's end is true. the argument freed
bool xFilterFits(const XStr& pattern, const XStr& arg);
// the bytes past a copy's NUL. CMC_String::getValue and the copy ctor (all four dlls) malloc +8 and strcpy the text,
// so the rest of the block is what the heap's last user of the chunk left (msvcr80 / xp msvcrt malloc is HeapAlloc,
// no fill): nothing in the dll tells it. they are taken as 0, what a chunk holds when the os has just committed it.
// a read inside the block does not crash the dll and goes on; one before the buffer or from +8 on is a strict stop
bool xInBlock(const XStr& s, int i);
// CMC_Variable_Runner::not's reversal of a STRING, its bytes from +4 - 1 down
XStr xReverse(const XStr& s);
// CXString::operator+=(double) N 0x100fccd0 / W 0x100fd550: MOV EAX, ECX; RET 8, nothing appended
// (Difference 8B; unreachable in RiKN/RiKwA, no reference but the export table)
inline XStr& xAppendDouble(XStr& s, double) { return s; }
// operator!=(char*, const CXString&) N 0x100fd710 / W 0x100fdf90: operator=='s code, the strcmp of
// the text and the buffer ending SETZ: true when they are equal (Difference 8D; unreachable)
inline bool xNotEqual(const std::string& c, const XStr& s) { return compareBytes(c, s.text) == 0; }

// port wave port-rikn (xstring.cpp), N / W the same code:
// CXString(int n) N 0x1000ef90 / W 0x1000efd0: +4 1, +8 n, +0xc malloc(n), nothing written (the one byte of
// length is the heap's: padding here)
XStr xSized(int n);
// GetAt N 0x100fc790: the byte at i; -1: the last byte by +4, with +4 0 the byte before the buffer
char xGetAt(const XStr& s, int i);
// lastChar N 0x1000f120 / W 0x1000f160: GetAt(-1)
char xLastChar(const XStr& s);
// IsString N 0x1000f130 / W 0x1000f170: +4 > 0
bool xIsString(const XStr& s);
// IsLower N 0x100fcce0 / IsUpper N 0x100fcd50 (W 0x100fd560 / 0x100fd5d0): every byte to +4 a-z (A-Z) or one of
// the nine cp1250 letters
bool xIsLower(const XStr& s);
bool xIsUpper(const XStr& s);
// FillWith(c, n) N 0x100fd4d0 / W 0x100fdd50: free, malloc(n + 1), n bytes c, a NUL, +4 n, +8 unchanged
void xFillWith(XStr& s, char c, int n);
// Format(fmt, int, int) N 0x100fd820, (fmt, CXString) 0x100fd8a0, (fmt, CXString, int) 0x100fd920, (fmt, CXString,
// int, CXString) 0x100fd9b0, (fmt, CXString, int, int) 0x100fda50 (W 0x100fe0a0 .. 0x100fe2d0): sprintf into a
// 256 byte stack buffer (a CXString argument by value: its buffer, +0xc), operator=(char*), the copies freed
void xFormat(XStr& s, const char* fmt, int a, int b);
void xFormat(XStr& s, const char* fmt, const XStr& a);
void xFormat(XStr& s, const char* fmt, const XStr& a, int b);
void xFormat(XStr& s, const char* fmt, const XStr& a, int b, const XStr& c);
void xFormat(XStr& s, const char* fmt, const XStr& a, int b, int c);
// toPoint N 0x100fdd40 / W 0x100fe5c0: (0, 0), a CStringTokenizer on a copy with ".|, ", two nextToken each atoi
// into +0 / +4 (a missing token: the CXString of a null pointer, "", 0)
void xToPoint(const XStr& s, int& x, int& y);
// toLong(CXString) static N 0x100fe850 / W 0x100ff0d0: atol of the argument (32 bit: atoi), the copy freed
int xToLong(const XStr& s);
// operator+=(CXString&) N 0x100fc8e0: below the capacity strcpy at +4; else +8 the sum + 0x20, a new block, strcpy
// of the old text and strcat of the other's; +4 the sum
void xAppend(XStr& a, const XStr& b);
// W 0x100fd130 (xstring_rikwa.cpp): strcat below the capacity, the text behind a padding NUL is seen
void xAppendRikwa(XStr& a, const XStr& b);
// replaceOnce(from, to, start) N 0x100fea30 = W 0x100ff2b0 (masked the same; W's += is 0x100fd130, xAppend's
// rikwa side): a new CXString(""); from start
// (the bytes before it are dropped) while below +4: a byte equal to from's first, Mid(i, from +4 + i) strcmp from
// equal: += to, += Right(from +4 + i), stop; else += the byte; then operator=(the result), the copies freed
void xReplaceOnce(XStr& s, const XStr& from, const XStr& to, int start);
// removeTag(tag) N 0x100fee00 / W 0x100ff680: a new CXString(""); each byte to +4: a '<' whose Mid(i + 1,
// min(tag +4 + i + 1, +4)) is the tag (strcmp): skipped up to the first '>' from i in the text; else the byte
// appended; then operator=(the result). one caller, on no reached path in RiKN/RiKwA (its row)
void xRemoveTag(XStr& s, const XStr& tag);

}

