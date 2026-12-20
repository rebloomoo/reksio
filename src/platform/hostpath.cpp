#include "platform/hostpath.h"

#include <SDL3/SDL.h>

#include <cstdlib>
#include <filesystem>

#include <sys/stat.h>
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

namespace bloomoo::platform {

std::string prefPath(const char* name) {
    if (std::getenv("BLOOMOO_NOPREF")) {
        std::fprintf(stderr, "pref path asked: %s\n", name);
        std::fflush(stderr);
        std::_Exit(70);
    }
    char* p = SDL_GetPrefPath("rebloomoo", name);
    std::string s = p ? fromSdlPath(p) : std::string();
    SDL_free(p);
    return s;
}

std::string fromSdlPath(const char* utf8) { return utf8 ? utf8 : ""; }

std::filesystem::path hostFsPath(const std::string& utf8) { return std::filesystem::path(std::u8string(utf8.begin(), utf8.end())); }
std::string hostPathText(const std::filesystem::path& p) {
    const std::u8string u = p.u8string();
    return std::string(u.begin(), u.end());
}
std::string hostPathGeneric(const std::filesystem::path& p) {
    const std::u8string u = p.generic_u8string();
    return std::string(u.begin(), u.end());
}
std::string toSdlPath(const std::string& host) { return host; }

#ifdef _WIN32
static std::wstring wide(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}
static std::string narrow(const wchar_t* w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    std::string s((size_t)(n > 0 ? n - 1 : 0), '\0');
    if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
    return s;
}
std::FILE* openHostFile(const std::string& path, const char* mode) { return _wfopen(wide(path).c_str(), wide(mode).c_str()); }
bool hostFileDate(const std::string& path, std::time_t& date) {
    struct _stat64 st{};
    if (_wstat64(wide(path).c_str(), &st) != 0) return false;
    date = st.st_mtime;
    return true;
}
std::vector<std::string> hostArgs(int argc, char** argv) {
    std::vector<std::string> out;
    int n = 0;
    if (wchar_t** w = CommandLineToArgvW(GetCommandLineW(), &n)) {
        for (int i = 0; i < n; i++) out.push_back(narrow(w[i]));
        LocalFree(w);
    } else {
        out.assign(argv, argv + argc);
    }
    return out;
}
#else
std::FILE* openHostFile(const std::string& path, const char* mode) { return std::fopen(path.c_str(), mode); }
bool hostFileDate(const std::string& path, std::time_t& date) {
    struct stat st{};
    if (::stat(path.c_str(), &st) != 0) return false;
    date = st.st_mtime;
    return true;
}
std::vector<std::string> hostArgs(int argc, char** argv) { return std::vector<std::string>(argv, argv + argc); }
#endif

static char lowerAscii(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

std::string nameNoCase(const std::string& dir, const std::string& name) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (fs::exists(hostFsPath(dir) / name, ec)) return name;
    for (fs::directory_iterator it(hostFsPath(dir), ec), end; !ec && it != end; it.increment(ec)) {
        std::string n = it->path().filename().string();
        if (n.size() != name.size()) continue;
        bool same = true;
        for (size_t i = 0; same && i < n.size(); i++) same = lowerAscii(n[i]) == lowerAscii(name[i]);
        if (same) return n;
    }
    return "";
}

}
