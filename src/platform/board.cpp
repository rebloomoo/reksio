#include "platform/board.h"

#include <algorithm>
#include <cctype>
#include <mutex>
#include <vector>

namespace bloomoo::platform {

namespace {
// reads come from the decode workers too
std::mutex gLock;
// the scene's boards in the order they came, each once: the last is the current one (a CNVLOADER^RELEASE of
// it brings back the one before)
std::vector<std::string> gBoards;
}  // namespace

std::string boardLabel(const std::string& path) {
    std::string p = path;
    for (char& c : p) c = c == '\\' ? '/' : (char)std::tolower((unsigned char)c);
    while (!p.empty() && p.back() == '/') p.pop_back();
    size_t s = p.rfind('/');
    std::string base = s == std::string::npos ? p : p.substr(s + 1);
    if (base.rfind("__", 0) == 0 && s != std::string::npos) {
        std::string dir = p.substr(0, s);
        size_t d = dir.rfind('/');
        return d == std::string::npos ? dir : dir.substr(d + 1);
    }
    size_t dot = base.rfind('.');
    return dot == std::string::npos || dot == 0 ? base : base.substr(0, dot);
}

void noteBoard(const std::string& path) {
    std::string l = boardLabel(path);
    if (l.empty()) return;
    std::lock_guard<std::mutex> g(gLock);
    gBoards.erase(std::remove(gBoards.begin(), gBoards.end(), l), gBoards.end());
    gBoards.push_back(l);
}

void releaseBoard(const std::string& path) {
    std::string l = boardLabel(path);
    std::lock_guard<std::mutex> g(gLock);
    gBoards.erase(std::remove(gBoards.begin(), gBoards.end(), l), gBoards.end());
}

void clearBoard() {
    std::lock_guard<std::mutex> g(gLock);
    gBoards.clear();
}

std::string currentBoard() {
    std::lock_guard<std::mutex> g(gLock);
    return gBoards.empty() ? std::string() : gBoards.back();
}

}  // namespace bloomoo::platform
