#pragma once
// CCommandLine6: the tokens of the exe's command line and what parse N 0x10018600 / W 0x10018950
// reads from them (W the same code, addresses masked). the exes build it with the char* ctor
// (N 0x10019490, its tokens split by setCommandLine); the window reads window, noframe, delay and
// the resolution (launcher.cpp). the other getters, setters, the default ctor and getFullName,
// getVersion, getDownloadedPIKFile are unreachable in RiKN/RiKwA: no reference but the export
// table (port wave 5)
#include <cstdint>
#include <string>
#include <vector>

namespace bloomoo::engine {

struct CommandLine6 {
    std::vector<std::string> tokens;  // +0 count, +4 the array
    int32_t w = 0, h = 0;             // +8 / +0xc getResolution
    // the bytes +0x10 .. +0x24, by offset - 0x10
    uint8_t b[0x15] = {};
    std::string path;     // +0x28
    int32_t delay = 0;    // +0x38
    uint8_t noFrame = 0;  // +0x3c
    std::string packDir;  // +0x40
    std::string packFile; // +0x50
    std::string player;   // +0x60
    std::string game;     // +0x70
    std::string s80;      // +0x80, made empty, read by nothing
    std::string server;   // +0x90
    std::string product;  // +0xa0
    // riu's +0x34: the text after "entry" (CCommandLine6::getStartEntry, read by preinitializeApplication 0x1000c210)
    std::string entry;

    // CCommandLine6() N 0x10016260 / W 0x100162f0: +0 .. +0xc 0, the CXStrings empty; the bytes
    // +0x10 .. +0x24, +0x38 and +0x3c left as new gave them (a getter of one of them reads
    // garbage: strict stops, the default build gives 0)
    CommandLine6();
    // CCommandLine6(char*) N 0x10019490: the defaults (800 x 600, +0x10 .. +0x12 and +0x15 1, the
    // others 0 but +0x1c and +0x1f, +0x90 "http://aidemmedia.pl"), the tokens, parse
    explicit CommandLine6(const std::vector<std::string>& tokens);

    // findToken N 0x100181c0: a token equal to "-name" or "/name", case kept
    bool findToken(const std::string& name) const;
    // getNextToken N 0x100182f0: the token after the first "-name", "/name" or "name", "" when
    // that is the last or there is none
    std::string getNextToken(const std::string& name) const;
    // getParameter N 0x10019070: "" unless findToken, then getNextToken
    std::string getParameter(const std::string& name) const;
    // parse N 0x10018600
    void parse();

    int getNoArgs() const { return (int)tokens.size(); }  // N 0x100163d0: +0
    void setAsWindow(bool v) { set(0x13, v); }             // N 0x100163e0: +0x13
    void runInWindow(bool v) { set(0x13, v); }             // N 0x10016570: +0x13
    void setAsShowDbg(bool v) { set(0x20, v); }            // N 0x100163f0: +0x20
    void setAsHdd(bool v) { set(0x10, v); }                // N 0x10018fd0: +0x10
    void setPath(const std::string& p) { path = p; }       // N 0x10016400: +0x28
    std::string getPath() const { return path; }           // N 0x10016500: +0x28
    // N 0x10018f20: 0, no field read; riwc's 0x10019790 reads +0x10 (hddRead)
    bool isHdd() const { return hddRead ? get(0x10) : false; }
    bool isMusicEnabled() const { return get(0x11); }      // N 0x10018f30
    bool isSoundEnabled() const { return get(0x12); }      // N 0x10018f40
    bool isWindowMode() const { return get(0x13); }        // N 0x10018f50
    bool isRunWithParams() const { return get(0x14); }     // N 0x10018f60
    bool isGFXEnabled() const { return get(0x15); }        // N 0x10018f70: +0x15, which "nogfx" sets
    bool isServer() const { return get(0x16); }            // N 0x10018f80
    bool isClient() const { return get(0x17); }            // N 0x10018f90
    bool isToCode() const { return get(0x18); }            // N 0x10018fa0
    bool isToDecode() const { return get(0x19); }          // N 0x10018fb0
    bool isToRemove() const { return get(0x1a); }          // N 0x10018fc0
    bool isPageFlippingEnabled() const { return get(0x1b); }  // N 0x10016490
    bool isVMem() const { return get(0x1c); }              // N 0x100164a0
    bool isCheatMode() const { return get(0x1d); }         // N 0x100164b0
    bool is2Bin() const { return get(0x1e); }              // N 0x100164c0
    bool isForceCNV() const { return get(0x1f); }          // N 0x100164d0
    bool isDebugMode() const { return get(0x20); }         // N 0x100164e0
    bool isCreateBigFile() const { return get(0x21); }     // N 0x100164f0
    bool isLogEnabled() const { return get(0x22); }        // N 0x10016530
    bool isForceNew() const { return get(0x23); }          // N 0x10016480
    bool isOmitDir() const { return get(0x24); }           // N 0x10016590
    // N 0x10016540: 0 < +0x38 (signed); N 0x10016550: +0x38
    bool isSecondaryDisplayEnabled() const { return 0 < getDelay(); }
    int32_t getDelay() const;
    bool isNoFrame() const;                                // N 0x10016580: +0x3c
    // N 0x10016560 / 0x100165a0: 0 < the length of +0x70 / +0x40
    bool isGame() const { return !game.empty(); }
    bool isToPack() const { return !packDir.empty(); }
    std::string getPackDir() const { return packDir; }     // N 0x100165b0
    std::string getPackFile() const { return packFile; }   // N 0x100165e0
    std::string getPlayer() const { return player; }       // N 0x10016610
    std::string getServer() const { return server; }       // N 0x10016640
    std::string getProductName() const { return product; } // N 0x10016670
    // N 0x10018f00: (+8, +0xc)
    void getResolution(int32_t& cx, int32_t& cy) const { cx = w, cy = h; }
    // N 0x10019180: getParameter("fullname"), every " " replaced by "_"
    std::string getFullName() const;
    // N 0x10019290 / 0x10019390: "" unless findToken, then getNextToken of "version" / "pikfile"
    std::string getVersion() const;
    std::string getDownloadedPIKFile() const;

    // riwc's isHdd reads its flag (cmdline_riwc.cpp sets it)
    bool hddRead = false;

private:
    // riwc's and ric's CCommandLine6(char*) and parse: riwc 0x100188b0 / 0x10018cf0, ric 0x100189e0 / 0x10018dc0
    friend struct RiwcRicCommandLine;
    // riu's CCommandLine6(char*) 0x100152a0 and parse 0x100154c0, risp's 0x10014250 / 0x10014390 (cmdline_riu_risp.cpp)
    friend struct RiuCommandLine;
    bool initB[0x15] = {};
    bool initDelay = false, initNoFrame = false;
    void set(int off, bool v) {
        b[off - 0x10] = v ? 1 : 0;
        initB[off - 0x10] = true;
    }
    bool get(int off) const;
};

// riwc's and ric's CCommandLine6(char*) and parse (the flags and res, no path: ric's own; riwc adds "path",
// cmdline_riwc.cpp)
void commandLineRiwcRic(CommandLine6& cl, const std::string& text);
// the strtok split of riwc's, ric's and riu's ctors (cmdline.cpp)
std::vector<std::string> commandTokensRiwcRicRiu(const std::string& text);
// riu's (cmdline_riu_risp.cpp)
void commandLineRiu(CommandLine6& cl, const std::string& text);
// riu's CCommandLine6(int, char**) 0x100153b0 (cmdline_riu_risp.cpp): the tokens as given. unreachable in riu: no reference
// but the export table (the exe builds it from the command line text, 0x100152a0)
void commandLineRiuArgv(CommandLine6& cl, const std::vector<std::string>& argv);
// risp's CCommandLine6(char*) 0x10014250 / (int, char**) 0x100142f0 and parse 0x10014390 (cmdline_riu_risp.cpp)
void commandLineRisp(CommandLine6& cl, const std::string& text);
void commandLineRispArgv(CommandLine6& cl, const std::vector<std::string>& argv);

}
