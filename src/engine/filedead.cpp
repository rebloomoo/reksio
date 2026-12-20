// CFile's and CPath's dead members (engine/filedead.h)
#include "engine/filedead.h"

#include "engine/paths.h"
#include "objects/archive.h"
#include "objects/behaviour.h"
#include "platform/vfs.h"
#include "script/xstring.h"

#include <cstring>
#include <optional>

namespace bloomoo::engine {

void DllFile::Seek(int32_t, int32_t) {
    if (!stream && objects::strictMode()) objects::strictCrash("CFile::Seek 0x100f5150 (fseek of a null FILE: invalid parameter)");
}

void DllFile::GetLine(char*, int32_t) const {}

void DllFile::putLine(const std::string&) {
    if (!stream && objects::strictMode()) objects::strictCrash("CFile::putLine 0x100f5340 (fputs to a null FILE: invalid parameter)");
}

std::string cfileGetCDPath(const std::string& name) {
    size_t i = name.find("Dane");
    if (i == std::string::npos) i = name.find("COMMON");
    if (i == std::string::npos) i = script::upper(name).find("WAVS");
    if (i == std::string::npos) return name;
    return platform::Vfs::normalize(cdPath() + "/" + name.substr(i));
}

void cfileGetCurrentDirectory(int32_t, char*) {
    if (cfileBigFileStatic()) {
        if (objects::strictMode()) objects::strictCrash("CFile::getCurrentDirectory 0x100f5b90 (the big file branch, not taken in either game)");
        return;
    }
    if (objects::strictMode()) objects::strictCrash("CFile::getCurrentDirectory 0x100f5b90 (GetCurrentDirectoryA)");
}

bool cfileDirExists(const std::string& path) {
    if (BigFile* b = cfileBigFileStatic()) return b->DirExists(path);
    char buf[0x100] = {};
    cfileGetCurrentDirectory(0x100, buf);
    if (objects::strictMode()) objects::strictCrash("CFile::dirExists 0x100f5db0 (_chdir)");
    return false;
}

BigFile*& cfileBigFileStatic() {
    static BigFile* b = nullptr;
    return b;
}

BigFile* cfileOpenBigFile(const std::string& name) {
    auto* b = new BigFile(false);
    const std::optional<std::string> got = platform::vfs().read(name);
    if (!got) {
        // open: +8 = 2000; openBigFile deletes it
        delete b;
        cfileBigFileStatic() = nullptr;
        return nullptr;
    }
    b->loadToc(*got);
    cfileBigFileStatic() = b;
    return b;
}

void DllPath::FillInfo() {
    const size_t k = name.rfind('.');
    extension = k == std::string::npos ? name : name.substr(k + 1);
}

bool DllPath::isCD() const {
    // GetDriveTypeA("X:\\") == 5 (DRIVE_CDROM) of +0x34 (N 0x100fa870 / W 0x100fb0c0 / WC 0x100ca300 / RC 0x100c1390).
    // the exes spawn Autorun.exe and stop when it is true. an intended exception
    // it always passes, the answer that runs the game (not started from the cd), whatever the folder
    return false;
}

std::string pathGetFullPath(const std::string& a, const std::string& b) {
    std::string r;
    if (!a.empty()) {
        r += a;
        if (r.back() != '\\') r += '\\';
    }
    if (!b.empty()) r += b;
    return r;
}

std::string pathGetFullPath(const std::string& a, const std::string& b, const std::string& c) {
    std::string r;
    if (!a.empty()) r += a;
    r += '\\';
    if (!b.empty()) {
        r += b;
        r += '\\';
    }
    if (!c.empty()) r += c;
    return r;
}

std::string DllPath::GetFullPath(const std::string& b) const { return pathGetFullPath(current, b); }
std::string DllPath::GetFullPath(const std::string& a, const std::string& b) const {
    return pathGetFullPath(current, a, b);
}

}  // namespace bloomoo::engine
