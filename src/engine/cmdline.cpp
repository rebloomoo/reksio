#include "engine/cmdline.h"
#include "engine/game.h"

#include "objects/behaviour.h"
#include "script/xstring.h"

#include <cstring>

namespace bloomoo::engine {

CommandLine6::CommandLine6() {}

CommandLine6::CommandLine6(const std::vector<std::string>& t) : tokens(t) {
    // riwc's CCommandLine6(char*) 0x100188b0 and parse (cmdline_riwc.cpp): the exe's text, its tokens split again
    if (auto f = engine::game().commandLine) {
        std::string text;
        for (const std::string& tok : t) text += (text.empty() ? "" : " ") + tok;
        tokens.clear();
        f(*this, text);
        return;
    }
    w = 800;
    h = 600;
    for (int off : {0x10, 0x11, 0x12, 0x15}) set(off, true);
    for (int off : {0x13, 0x14, 0x16, 0x17, 0x18, 0x19, 0x1a, 0x1b, 0x1d, 0x1e, 0x20, 0x21, 0x22, 0x23, 0x24})
        set(off, false);
    delay = 0;
    initDelay = true;
    noFrame = 0;
    initNoFrame = true;
    server = "http://aidemmedia.pl";
    parse();
}

bool CommandLine6::get(int off) const {
    if (!initB[off - 0x10]) {
        if (objects::strictMode()) objects::strictCrash("CCommandLine6 getter (a byte the default ctor N 0x10016260 leaves unset)");
        return false;
    }
    return b[off - 0x10] != 0;
}

int32_t CommandLine6::getDelay() const {
    if (!initDelay) {
        if (objects::strictMode()) objects::strictCrash("CCommandLine6::getDelay 0x10016550 (+0x38 the default ctor leaves unset)");
        return 0;
    }
    return delay;
}

bool CommandLine6::isNoFrame() const {
    if (!initNoFrame) {
        if (objects::strictMode()) objects::strictCrash("CCommandLine6::isNoFrame 0x10016580 (+0x3c the default ctor leaves unset)");
        return false;
    }
    return noFrame != 0;
}

bool CommandLine6::findToken(const std::string& name) const {
    for (const std::string& t : tokens)
        if (t == "-" + name || t == "/" + name) return true;
    return false;
}

std::string CommandLine6::getNextToken(const std::string& name) const {
    size_t i = tokens.size();
    for (size_t k = 0; k < tokens.size(); k++)
        if (tokens[k] == "-" + name || tokens[k] == "/" + name || tokens[k] == name) {
            i = k;
            break;
        }
    if ((int)i < (int)tokens.size() - 1) return tokens[i + 1];
    return "";
}

std::string CommandLine6::getParameter(const std::string& name) const {
    return findToken(name) ? getNextToken(name) : "";
}

// every flag a findToken; "res": the next token's value into +8 when its text is not empty, then
// the token after the first one equal to that text (getNextToken of the value, which may match an
// earlier token) into +0xc the same way; "game" sets +0x28 and copies it to +0x70; "pack" copies
// +0x28 to +0x40 and +0x40 + ".pik" to +0x50, which "file" (only with "pack") replaces
void CommandLine6::parse() {
    set(0x11, !findToken("nomusic"));
    set(0x12, !findToken("nosound"));
    set(0x13, findToken("window"));
    set(0x15, findToken("nogfx"));
    set(0x10, findToken("hdd"));
    set(0x16, findToken("server"));
    set(0x17, findToken("client"));
    set(0x1b, findToken("pf"));
    set(0x18, findToken("code"));
    set(0x19, findToken("decode"));
    set(0x1a, findToken("remove"));
    set(0x1c, findToken("vmem"));
    set(0x1d, findToken("gupizdybel") || findToken("cheat"));
    set(0x1e, findToken("2bin"));
    set(0x1f, findToken("forceCNV"));
    set(0x20, findToken("debug"));
    set(0x21, findToken("bigfile"));
    set(0x22, findToken("log"));
    set(0x14, findToken("params"));
    noFrame = findToken("noframe") ? 1 : 0;
    initNoFrame = true;
    set(0x23, findToken("forcenew"));
    set(0x24, findToken("omitdir"));
    if (findToken("res")) {
        std::string s = getNextToken("res");
        if (!s.empty()) {
            w = script::toNumber(s);
            s = getNextToken(s);
            if (!s.empty()) h = script::toNumber(s);
        }
    }
    if (findToken("path")) path = getNextToken("path");
    if (findToken("game")) {
        path = getNextToken("game");
        game = path;
    }
    if (findToken("delay")) {
        delay = script::toNumber(getNextToken("delay"));
        initDelay = true;
    }
    if (findToken("pack")) {
        packDir = path;
        packFile = packDir + ".pik";
        if (findToken("file")) packFile = getNextToken("file");
    }
    if (findToken("player")) player = getNextToken("player");
    if (findToken("server")) server = getNextToken("server");
    if (findToken("product")) product = getNextToken("product");
}

std::string CommandLine6::getFullName() const {
    script::XStr s = script::xOf(getParameter("fullname"));
    return script::xReplace(s, script::xOf(" "), script::xOf("_")).text;
}

std::string CommandLine6::getVersion() const { return findToken("version") ? getNextToken("version") : ""; }

std::string CommandLine6::getDownloadedPIKFile() const {
    return findToken("pikfile") ? getNextToken("pikfile") : "";
}

// riwc's and ric's CCommandLine6(char*) (read with rea ghidra): 4 dwords and 17 flag bytes +0x10 .. +0x20.
// the port's CommandLine6 keeps the flags by meaning at rikn's offsets; what the class has no field for stays unset
// (its getters are not in the dlls)
struct RiwcRicCommandLine {
    // strtok(buffer, " ") (the delimiter 0x1016a240) and then strtok(NULL, " ") until a token is empty (strtok's
    // NULL) or equal to the one before it. the ctor runs it once on the caller's buffer to count and once on a
    // copy to keep the tokens; both see the same text. no quotes, only the space separates
    static std::vector<std::string> split(const std::string& text) {
        std::vector<char> buf(text.begin(), text.end());
        buf.push_back('\0');
        std::vector<std::string> out;
        char* p = std::strtok(buf.data(), " ");
        std::string prev, cur = p ? p : "";
        while (!cur.empty() && (out.empty() || cur != prev)) {
            out.push_back(cur);
            prev = cur;
            p = std::strtok(nullptr, " ");
            cur = p ? p : "";
        }
        return out;
    }

    // CCommandLine6(char*) riwc 0x100188b0 / ric 0x100189e0: +0 0, 800 x 600, the bytes +0x10 0, +0x11 1, +0x12 1,
    // +0x13 0, +0x14 1, +0x15 .. +0x1a, +0x1c, +0x1d, +0x1f, +0x20 0 (+0x1b and +0x1e not written), the tokens, parse.
    // parse riwc 0x10018cf0 / ric 0x10018dc0 writes every flag: +0x11 !nomusic, +0x12 !nosound, +0x13 window, +0x14
    // nogfx, +0x10 hdd, +0x15 server, +0x16 client, +0x1a pf, +0x17 code, +0x18 decode, +0x19 remove, +0x1b vmem,
    // +0x1c gupizdybel or cheat, +0x1d 2bin, +0x1e forceCNV, +0x1f debug, +0x20 bigfile; "res" as rikn's. no params,
    // noframe, forcenew, omitdir, log, game, delay, pack, file, player, server text or product. riwc's has a CXString
    // more (+0x24) and reads "path" into it (cmdline_riwc.cpp); ric's object is 0x24 bytes (Czarodzieje.exe's
    // new(0x24)), no path
    static void build(CommandLine6& cl, const std::string& text) {
        cl.tokens = split(text);
        cl.w = 800;
        cl.h = 600;
        cl.hddRead = true;
        // the port's slots by meaning (rikn's offsets): riwc +0x14 nogfx is rikn's +0x15, +0x15 .. +0x19 are
        // +0x16 .. +0x1a, +0x1a pf is +0x1b, +0x1b .. +0x20 are +0x1c .. +0x21
        cl.set(0x11, !cl.findToken("nomusic"));
        cl.set(0x12, !cl.findToken("nosound"));
        cl.set(0x13, cl.findToken("window"));
        cl.set(0x15, cl.findToken("nogfx"));
        cl.set(0x10, cl.findToken("hdd"));
        cl.set(0x16, cl.findToken("server"));
        cl.set(0x17, cl.findToken("client"));
        cl.set(0x1b, cl.findToken("pf"));
        cl.set(0x18, cl.findToken("code"));
        cl.set(0x19, cl.findToken("decode"));
        cl.set(0x1a, cl.findToken("remove"));
        cl.set(0x1c, cl.findToken("vmem"));
        cl.set(0x1d, cl.findToken("gupizdybel") || cl.findToken("cheat"));
        cl.set(0x1e, cl.findToken("2bin"));
        cl.set(0x1f, cl.findToken("forceCNV"));
        cl.set(0x20, cl.findToken("debug"));
        cl.set(0x21, cl.findToken("bigfile"));
        if (cl.findToken("res")) {
            std::string s = cl.getNextToken("res");
            if (!s.empty()) {
                cl.w = script::toNumber(s);
                s = cl.getNextToken(s);
                if (!s.empty()) cl.h = script::toNumber(s);
            }
        }
    }
};

void commandLineRiwcRic(CommandLine6& cl, const std::string& text) { RiwcRicCommandLine::build(cl, text); }

// riu's CCommandLine::CCommandLine(char*) 0x10014980 splits the same way (strtok on " " 0x100f2230, a count pass on
// the caller's buffer, then the kept tokens from a copy made before it)
std::vector<std::string> commandTokensRiwcRicRiu(const std::string& text) { return RiwcRicCommandLine::split(text); }

}
