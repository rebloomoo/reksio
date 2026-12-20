// riu's CCommandLine6 (PIKLIB71, read with rea ghidra): a CCommandLine (0x1c bytes: the token count +0xc, the array
// +0x10) under it, so the flags sit at +0x24 .. +0x31 and the entry text at +0x34. the port keeps the flags by
// meaning at rikn's offsets (cmdline.h); the getters PIKLIB71 has read them back (isHdd +0x24 0x100160a0,
// isMusicEnabled +0x25, isSoundEnabled +0x26, isWindowMode +0x27, isGFXEnabled +0x28 0x100160e0, isServer +0x29,
// isClient +0x2a, isToCode +0x2c 0x1009f210, isToDecode +0x2d 0x1009f1f0, isToRemove +0x2e 0x10090b60,
// isPageFlippingEnabled +0x2f 0x1000d6f0, isVMem +0x30 0x10002430, isCheatMode +0x31 0x1000d700, getResolution
// +0x1c / +0x20 0x10016080). CCommandLine::FindToken 0x10014d70 and GetNextToken 0x10014f40 are the shared
// findToken / getNextToken ("-" 0x100f2238 and "/" 0x100f2234 put before the name, a byte compare)
// risp's (PIKLib61): CCommandLine is a CXObject (0x28 bytes: the token count +0x18, the array +0x1c), the flags
// +0x30 .. +0x3a and the entry text +0x3c. CCommandLine(char*) 0x10013c40 is the same strtok split (two passes, each
// stopping at an empty token or one equal to the one before), FindToken 0x10013f90 and GetNextToken 0x10014080 the
// same compares ("-" 0x100a134c, "/" 0x100a1348); CCommandLine6(char*) 0x10014250 / (int, char**) 0x100142f0 and parse
// 0x10014390 are riu's without pf, vmem and cheat (no such getter in 6.1)
#include "engine/cmdline.h"
#include "script/xstring.h"

namespace bloomoo::engine {

struct RiuCommandLine {
    static void build(CommandLine6& cl, const std::string& text, bool risp) {
        // CCommandLine(char*) 0x10014980 (risp 0x10013c40)
        cl.tokens = commandTokensRiwcRicRiu(text);
        defaultsAndParse(cl, risp);
    }
    // CCommandLine6(int, char**) 0x100153b0: CCommandLine(int, char**) 0x10014d40 keeps the count (+0xc) and the
    // array (+0x10) as given (no copy, no split); then the same defaults and parse
    static void build(CommandLine6& cl, const std::vector<std::string>& argv, bool risp) {
        cl.tokens = argv;
        defaultsAndParse(cl, risp);
    }
    // risp: CCommandLine6(char*) 0x10014250: 800 x 600 (+0x28 / +0x2c), +0x30 0, +0x31 1, +0x32 1, +0x33 0, +0x34 1,
    // +0x35 .. +0x36 0, +0x37 1, +0x38 .. +0x3a 0, +0x3c "" (the (int, char**) one 0x100142f0 leaves +0x38 unwritten;
    // parse writes it), then parse 0x10014390: nomusic, nosound, window, nogfx, hdd, res, server, client, entry, norlog
    // +0x37 = 0, then code +0x38, decode +0x39, remove +0x3a written with FindToken's answer. none of pf, vmem, cheat
    static void defaultsAndParse(CommandLine6& cl, bool risp) {
        // CCommandLine6(char*) 0x100152a0: 800 x 600, +0x24 0, +0x25 1, +0x26 1, +0x27 0, +0x28 1, +0x29 .. +0x2a 0,
        // +0x2b 1, +0x2c .. +0x2f 0, +0x31 0 (+0x30 not written), +0x34 "", then parse
        cl.w = 800;
        cl.h = 600;
        cl.hddRead = true;
        // parse 0x100154c0, in its order: nomusic +0x25 = 0, nosound +0x26 = 0, window +0x27 = 1, nogfx +0x28 = 0, hdd
        // +0x24 = 1; res: the next token, when not empty its int is +0x1c, and the token after that one, when not
        // empty, +0x20; server +0x29, client +0x2a; entry: the next token into +0x34; norlog +0x2b = 0 (no getter of
        // PIKLIB71 reads +0x2b); then pf +0x2f, code +0x2c, decode +0x2d, remove +0x2e, vmem +0x30 written with
        // findToken's answer, and +0x31 gupizdybel or cheat
        cl.set(0x11, !cl.findToken("nomusic"));
        cl.set(0x12, !cl.findToken("nosound"));
        cl.set(0x13, cl.findToken("window"));
        cl.set(0x15, !cl.findToken("nogfx"));
        cl.set(0x10, cl.findToken("hdd"));
        if (cl.findToken("res")) {
            std::string s = cl.getNextToken("res");
            if (!s.empty()) {
                cl.w = script::toNumber(s);
                s = cl.getNextToken(s);
                if (!s.empty()) cl.h = script::toNumber(s);
            }
        }
        cl.set(0x16, cl.findToken("server"));
        cl.set(0x17, cl.findToken("client"));
        if (cl.findToken("entry")) cl.entry = cl.getNextToken("entry");
        if (!risp) cl.set(0x1b, cl.findToken("pf"));
        cl.set(0x18, cl.findToken("code"));
        cl.set(0x19, cl.findToken("decode"));
        cl.set(0x1a, cl.findToken("remove"));
        if (risp) return;
        cl.set(0x1c, cl.findToken("vmem"));
        cl.set(0x1d, cl.findToken("gupizdybel") || cl.findToken("cheat"));
    }
};

void commandLineRiu(CommandLine6& cl, const std::string& text) { RiuCommandLine::build(cl, text, false); }

void commandLineRiuArgv(CommandLine6& cl, const std::vector<std::string>& argv) { RiuCommandLine::build(cl, argv, false); }

void commandLineRisp(CommandLine6& cl, const std::string& text) { RiuCommandLine::build(cl, text, true); }

void commandLineRispArgv(CommandLine6& cl, const std::vector<std::string>& argv) { RiuCommandLine::build(cl, argv, true); }

}
