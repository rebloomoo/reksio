#include "objects/archive.h"

#include <algorithm>
#include <cctype>
#include <cstring>

#include "engine/paths.h"
#include "objects/behaviour.h"
#include "engine/game.h"
#include "objects/x87_math.h"
#include "platform/vfs.h"

#include <algorithm>

namespace bloomoo::objects {

void XArchive::putString(const std::string& s) {
    if (engine::game().archiveStringLenByte) {
        const uint8_t n = (uint8_t)(std::strlen(s.c_str()) & 0xff);
        data.push_back((char)n);
        data.append(s.c_str(), n);
        return;
    }
    uint32_t n = (uint32_t)s.size();
    for (int i = 0; i < 4; i++) data.push_back((char)((n >> (8 * i)) & 0xff));
    data += s;
}

void XArchive::putRect(const gfx::Rect& r) {
    for (int v : {r.x0, r.y0, r.x1, r.y1})
        for (int i = 0; i < 4; i++) data.push_back((char)(((uint32_t)v >> (8 * i)) & 0xff));
}

void XArchive::putBool(uint8_t b) { data.push_back((char)b); }

void XArchive::copyFile(const std::string& name, const std::string& dir) {
    auto d = platform::vfs().readPlain(engine::resolveFile(name, dir));
    if (!d) return;
    data += *d;
}

void XArchive::getBool(uint8_t& b) {
    if (pos < data.size()) b = (uint8_t)data[pos++];
}

void XArchive::putInt(int32_t v) {
    for (int i = 0; i < 4; i++) data.push_back((char)(((uint32_t)v >> (8 * i)) & 0xff));
}

int32_t archiveDoubleOut(double v) {
    if (engine::game().archiveDoubleOut) return engine::game().archiveDoubleOut(v);
    return engine::game().crt->ftol(x87::fmul(v, 10000.0));
}

double archiveDoubleIn(int32_t v) {
    if (engine::game().archiveDoubleIn) return engine::game().archiveDoubleIn(v);
    return x87::fdiv((double)v, 10000.0);
}

void XArchive::putDouble(double v) {
    // riu's << double is the __int64 body 0x1000ee30: fwrite of the 8 bytes
    if (engine::game().archiveDoubleRaw) {
        uint64_t u;
        std::memcpy(&u, &v, 8);
        for (int i = 0; i < 8; i++) data.push_back((char)((u >> (8 * i)) & 0xff));
        return;
    }
    putInt(archiveDoubleOut(v));
}

void XArchive::getDouble(double& v) {
    // riu's >> double is the __int64 body 0x1000ecb0: fread(v, 1, 8), the bytes a short read leaves are the old ones
    if (engine::game().archiveDoubleRaw) {
        uint64_t u;
        std::memcpy(&u, &v, 8);
        for (int i = 0; i < 8 && pos < data.size(); i++, pos++)
            u = (u & ~(0xffull << (8 * i))) | ((uint64_t)(uint8_t)data[pos] << (8 * i));
        std::memcpy(&v, &u, 8);
        return;
    }
    if (data.size() - std::min(pos, data.size()) < 4 && strictMode())
        strictCrash("CXArchive::operator>>(double*) 0x100f03b0 (short read over the archive pointer)");
    int32_t tmp = 0;
    getInt(tmp);
    v = archiveDoubleIn(tmp);
}

void XArchive::getInt(int32_t& v) {
    uint32_t u = (uint32_t)v;
    for (int i = 0; i < 4 && pos < data.size(); i++, pos++)
        u = (u & ~(0xffu << (8 * i))) | ((uint32_t)(uint8_t)data[pos] << (8 * i));
    v = (int32_t)u;
}

void XArchive::getInt64(int64_t& v) {
    uint64_t u = (uint64_t)v;
    for (int i = 0; i < 8 && pos < data.size(); i++, pos++)
        u = (u & ~(0xffull << (8 * i))) | ((uint64_t)(uint8_t)data[pos] << (8 * i));
    v = (int64_t)u;
}

void XArchive::getRect(gfx::Rect& r) {
    if (data.size() - std::min(pos, data.size()) < 4 && strictMode())
        strictCrash("CXArchive::operator>>(CXRect*) 0x100f06b0 (short read over the archive pointer)");
    int32_t tmp = 0;
    for (int* f : {&r.x0, &r.y0, &r.x1, &r.y1}) {
        getInt(tmp);
        *f = tmp;
    }
}

void XArchive::getString(std::string& s) {
    if (data.size() - std::min(pos, data.size()) < 4) {
        // the length's missing bytes are the archive pointer's
        if (strictMode()) strictCrash("CXArchive::operator>>(CXString*) 0x100f0510 (short length)");
        pos = data.size();
        s = "";
        return;
    }
    int32_t n = 0;
    getInt(n);
    if (n <= 0) {
        s = "";
        return;
    }
    size_t have = std::min((size_t)n, data.size() - pos);
    // the bytes fread leaves out are the new[]'s, never written
    if (have < (size_t)n && strictMode()) strictCrash("CXArchive::operator>>(CXString*) 0x100f0510 (short text)");
    s.assign(data, pos, have);
    pos += have;
    // CXString::operator=(char*): up to the first 0
    s = s.substr(0, s.find('\0'));
}

void XArchive::getCharArray(std::vector<char>& out) {
    if (data.size() - std::min(pos, data.size()) < 4) {
        if (strictMode()) strictCrash("CXArchive::operator>>(char**) 0x100f0490 (short length)");
        pos = data.size();
        out.assign(1, '\0');
        return;
    }
    int32_t n = 0;
    getInt(n);
    // new[length + 1] of a length from 0xffffffff up is a block too small or refused
    if (n < 0) {
        if (strictMode()) strictCrash("CXArchive::operator>>(char**) 0x100f0490 (negative length)");
        out.assign(1, '\0');
        return;
    }
    out.assign((size_t)n + 1, '\0');
    size_t have = std::min((size_t)n, data.size() - pos);
    if (have < (size_t)n && strictMode()) strictCrash("CXArchive::operator>>(char**) 0x100f0490 (short text)");
    std::copy(data.begin() + (long)pos, data.begin() + (long)(pos + have), out.begin());
    pos += have;
}

void XArchive::getChar(char& c) {
    if (pos < data.size()) c = data[pos++];
}

void XArchive::getULong(uint32_t& v) {
    int32_t t = (int32_t)v;
    getInt(t);
    v = (uint32_t)t;
}

void XArchive::FRead(std::string& s) {
    while (pos < data.size() && std::isspace((unsigned char)data[pos])) pos++;
    if (pos >= data.size()) {
        if (strictMode()) strictCrash("CXArchive::FRead 0x100f0770 (fscanf at the end: the buffer is stack garbage)");
        s.clear();
        return;
    }
    std::string t;
    while (pos < data.size() && !std::isspace((unsigned char)data[pos])) t += data[pos++];
    if (t.size() > 1023 && strictMode()) strictCrash("CXArchive::FRead 0x100f0770 (past the 1024 byte stack buffer)");
    // operator=(char*) stops at the first NUL
    s = std::string(t.c_str());
}

void XArchive::FWrite(const std::string& s) { data += std::string(s.c_str()); }

void XArchive::writeShortString(uint8_t n, const std::string& s) {
    data.push_back((char)n);
    // the buffer: the text, its NUL, then what malloc left in the rest of its block
    size_t known = s.size() + 1;
    if (n > known && strictMode()) strictCrash("CXArchive::writeShortString 0x100f0950 (bytes past the text's NUL)");
    for (size_t i = 0; i < n; i++) data.push_back(i < s.size() ? s[i] : 0);
}

void XArchive::readShortString(std::string& s) {
    if (pos >= data.size()) {
        if (strictMode()) strictCrash("CXArchive::readShortString 0x100f0a00 (no length byte: the this pointer's top byte)");
        s.clear();
        return;
    }
    int8_t l = (int8_t)data[pos++];
    if (l <= 0) {
        s.clear();
        return;
    }
    if (data.size() - pos < (size_t)l && strictMode())
        strictCrash("CXArchive::readShortString 0x100f0a00 (a short read: heap garbage before the NUL)");
    std::string t;
    for (int i = 0; i < l && pos < data.size(); i++) t += data[pos++];
    s = std::string(t.c_str());
}

}
