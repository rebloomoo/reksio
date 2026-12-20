#include "engine/filemisc.h"

#include "engine/game.h"
#include "objects/behaviour.h"

namespace bloomoo::engine {

namespace {

// CStringTokenizer 0x100064dd: runs of non separator bytes, the first read ahead; nextToken (vt
// 0x2c) hands it out and reads the next, hasMoreTokens (vt 0x28) is a non empty one ahead
struct Tok {
    std::string text, seps, ahead;
    size_t pos = 0;
    Tok(std::string t, std::string s) : text(std::move(t)), seps(std::move(s)) { ahead = get(); }
    std::string get() {
        std::string t;
        while (pos < text.size()) {
            if (seps.find(text[pos]) != std::string::npos) {
                if (!t.empty()) break;
            } else {
                t += text[pos];
            }
            pos++;
        }
        return t;
    }
    std::string next() {
        std::string r = ahead;
        ahead = get();
        return r;
    }
    bool more() const { return !ahead.empty(); }
};

}

FileNameResolver::FileNameResolver(const std::string& n) : name(n) {
    if (!name.empty()) resolve();
}

// cur = the first "\" token, prev = "". GetAt(-1) of the name (unused), then of cur: ':' puts
// cur's first byte in +0x60 and leaves prev "", else prev = cur. while a token is ahead: a non
// empty prev is added to +0x64, prev = cur, cur = the next token. a non empty prev is added once
// more. so a name without a drive has its first folder twice ("a\b.c": a, a), and a drive is a
// folder too ("c:\a\b.c": c:, a). a non empty cur is +0x40; its "." tokens: the first +0x50, a
// second +0x30
void FileNameResolver::resolve() {
    Tok t(name, "\\");
    std::string cur = t.next();
    std::string prev;
    // GetAt(-1) 0x100fc790 of an empty string reads the byte before its buffer
    char last = 0;
    if (cur.empty()) {
        if (objects::strictMode()) objects::strictCrash("CXString::GetAt(-1) 0x100fc790 (an empty token, the byte before the buffer)");
    } else {
        last = cur.back();
    }
    if (last == ':') drive = (uint8_t)cur[0];
    else prev = cur;
    while (t.more()) {
        if (!prev.empty()) directories.push_back(prev);
        prev = cur;
        cur = t.next();
    }
    if (!prev.empty()) directories.push_back(prev);
    if (!cur.empty()) {
        fileName = cur;
        Tok d(fileName, ".");
        pureName = d.next();
        if (d.more()) extension = d.next();
    }
}

int32_t fSeek(FileStream& f, int32_t off, int32_t from) { return f.Seek(off, from); }

int32_t fTell(FileStream& f) { return f.Tell(); }

std::string Path::SetExtension(const std::string& ext) {
    size_t at = name.text.find('.');
    int i = at == std::string::npos ? -1 : (int)at;
    script::XStr l = script::xLeft(name, i);
    script::xAssign(name, l);
    name = script::xConcat(name, script::xOf(ext));
    return name.text;
}

std::string getTextLocale(int32_t language, int32_t n) {
    if (n != 1 && n != 2) return "";
    switch (language) {
    case 1: return "Brak p\xb3yty CD.";
    case 2: return "Vlo\x9eit CD.";
    case 6: return "K\xe9rem helyezze be a meghajt\xf3" "ba a CD-t!";
    case 7: return "Vlo\x9ei\x9d disk!";
    default: return "CD not found.<<";
    }
}

bool tokenizerIsSeparator(const script::XStr& seps, char c) {
    for (int i = 0; i < seps.len; i++) {
        // the stored length can pass the text (a padded Left or Mid): the bytes past it are 0 here
        char b = i < (int)seps.text.size() ? seps.text[(size_t)i] : 0;
        if (b == c) return true;
    }
    return false;
}

namespace {

// msvcrt's _getc on the vfs bytes: -1 at the end (the eof flag set); text mode: ^Z is the end (the position stays on
// it), CR LF one LF
int vgetc(VfsFile& f) {
    const std::string& d = *f.data;
    if (f.pos < 0 || (size_t)f.pos >= d.size()) {
        f.eofFlag = true;
        return -1;
    }
    const unsigned char c = (unsigned char)d[(size_t)f.pos];
    if (f.text && c == 0x1a) {
        f.eofFlag = true;
        return -1;
    }
    f.pos++;
    if (f.text && c == '\r' && (size_t)f.pos < d.size() && d[(size_t)f.pos] == '\n') {
        f.pos++;
        return '\n';
    }
    return c;
}

// a null (or closed) FILE*: msvcrt's stdio locks through it and faults
bool notOpen(const VfsFile& f, const char* fn) {
    if (f.data) return false;
    if (objects::strictMode()) objects::strictCrash(fn);
    return true;
}

// fgets: nothing for n below 1; up to n - 1 bytes, through the LF; a first read at the end fails and leaves the
// buffer as it was
bool vfgets(VfsFile& f, char* buf, int32_t n) {
    if (n < 1) return false;
    int32_t i = 0;
    while (i < n - 1) {
        const int c = vgetc(f);
        if (c < 0) {
            if (i == 0) return false;
            break;
        }
        buf[i++] = (char)c;
        if (c == '\n') break;
    }
    buf[i] = 0;
    return true;
}

}  // namespace

int32_t fileFread(VfsFile& f, void* buf, uint32_t total, size_t cap, const char* fn) {
    if (notOpen(f, fn)) return 0;
    if (total == 0) return 0;
    uint32_t got = 0;
    auto* out = static_cast<unsigned char*>(buf);
    while (got < total) {
        const int32_t at = f.pos;
        const bool flag = f.eofFlag;
        const int c = vgetc(f);
        if (c < 0) break;
        if (!out || got >= cap) {
            // fread writes on past the caller's buffer (into a null one: the first byte faults)
            if (objects::strictMode()) objects::strictCrash(fn);
            if (!out) {
                f.pos = at;
                f.eofFlag = flag;
                return 0;
            }
        } else {
            out[got] = (unsigned char)c;
        }
        got++;
    }
    return (int32_t)got;
}

int32_t fileFwrite(VfsFile& f, const void* buf, uint32_t size, const char* fn) {
    if (notOpen(f, fn)) return 0;
    if (size == 0) return 0;
    if (!buf) {
        if (objects::strictMode()) objects::strictCrash(fn);
        return 0;
    }
    const auto* in = static_cast<const unsigned char*>(buf);
    std::string& d = *f.data;
    auto put = [&](char c) {
        if ((size_t)f.pos >= d.size()) d.resize((size_t)f.pos + 1, '\0');
        d[(size_t)f.pos++] = c;
    };
    for (uint32_t i = 0; i < size; i++) {
        if (f.text && in[i] == '\n') put('\r');
        put((char)in[i]);
    }
    return 1;
}

int32_t fileRead(VfsFile& f, void* buf, int32_t n, size_t cap) {
    if (auto r = game().fileRead) return r(f, buf, n, cap);
    if (n < 1) return 0;
    return fileFread(f, buf, (uint32_t)n, cap, "CFile::Read riu 0x1001c3d0 (fread)");
}

int32_t fileWrite(VfsFile& f, const void* buf, int32_t n) {
    if (auto w = game().fileWrite) return w(f, buf, n);
    if (n < 1) return 0;
    return fileFwrite(f, buf, (uint32_t)n, "CFile::Write riu 0x1001c400 (fwrite)");
}

int32_t fileSeek(VfsFile& f, int32_t off, int32_t from) {
    if (notOpen(f, "CFile::Seek riu 0x1001c3b0 / risp 0x1001a700 (fseek of a null FILE*)")) return -1;
    int64_t base;
    switch (from) {
    case 0: base = 0; break;
    case 1: base = f.pos; break;
    case 2: base = (int64_t)f.data->size(); break;
    default: return -1;
    }
    const int64_t p = base + off;
    if (p < 0 || p > INT32_MAX) return -1;
    f.pos = (int32_t)p;
    f.eofFlag = false;
    return 0;
}

int32_t fileClose(VfsFile& f) {
    if (notOpen(f, "CFile::Close riu 0x1001c430 / risp 0x1001a7b0 (fclose of a null or closed FILE*)")) return f.err;
    f.data.reset();
    return f.err;
}

int32_t fileTell(const VfsFile& f) { return f.data ? f.pos : 0; }

bool fileEof(const VfsFile& f) {
    if (notOpen(f, "CFile::eof riu 0x1001c590 / risp 0x1001a910 (feof of a null FILE*)")) return false;
    return f.eofFlag;
}

bool fileGetLine(VfsFile& f, char* buf, int32_t n) {
    if (!f.data) return false;
    return vfgets(f, buf, n);
}

std::string fileGetLineString(VfsFile& f) {
    if (notOpen(f, "CFile::getLine riu 0x1001c470 / risp 0x1001a800 (fgets of a null FILE*)")) return "";
    std::string buf(0x2800, '\0');
    if (!vfgets(f, buf.data(), 0x2800)) return "";
    return std::string(buf.c_str());
}

}
