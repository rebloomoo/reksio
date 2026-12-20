#include "engine/findfile.h"

#include "platform/vfs.h"
#include "script/xstring.h"

#include <map>
#include <vector>

namespace bloomoo::engine {

namespace {

struct Search {
    std::vector<FindData> found;
    size_t next = 0;
};

std::map<intptr_t, Search>& searches() {
    static std::map<intptr_t, Search> m;
    return m;
}

}  // namespace

bool findMaskMatch(const std::string& mask, const std::string& name) {
    std::string m = script::lower(mask), n = script::lower(name);
    if (m == "*.*") m = "*";
    size_t mi = 0, ni = 0, star = std::string::npos, back = 0;
    while (ni < n.size()) {
        if (mi < m.size() && (m[mi] == '?' || m[mi] == n[ni])) {
            mi++, ni++;
        } else if (mi < m.size() && m[mi] == '*') {
            star = mi++;
            back = ni;
        } else if (star != std::string::npos) {
            mi = star + 1;
            ni = ++back;
        } else {
            return false;
        }
    }
    while (mi < m.size() && m[mi] == '*') mi++;
    return mi == m.size();
}

intptr_t crtFindFirst(const std::string& mask, FindData& data) {
    size_t cut = mask.find_last_of("/\\");
    std::string dir = cut == std::string::npos ? "" : mask.substr(0, cut);
    std::string pat = cut == std::string::npos ? mask : mask.substr(cut + 1);
    auto& v = platform::vfs();
    if (!dir.empty() && !v.dirExists(dir)) return -1;
    Search s;
    for (const char* dot : {".", ".."})
        if (findMaskMatch(pat, dot)) s.found.push_back({kFindDir, dot});
    std::map<std::string, uint32_t> names;
    for (auto& n : v.listDirs(dir)) names[n] = kFindDir;
    for (auto& n : v.list(dir)) names.emplace(n, kFindArch);
    for (auto& [n, a] : names)
        if (findMaskMatch(pat, n)) s.found.push_back({a, n});
    if (s.found.empty()) return -1;
    static intptr_t last = 0x10000;
    intptr_t h = ++last;
    data = s.found[0];
    s.next = 1;
    searches()[h] = std::move(s);
    return h;
}

int crtFindNext(intptr_t handle, FindData& data) {
    auto it = searches().find(handle);
    if (it == searches().end() || it->second.next >= it->second.found.size()) return -1;
    data = it->second.found[it->second.next++];
    return 0;
}

int crtFindClose(intptr_t handle) { return searches().erase(handle) ? 0 : -1; }

intptr_t findFirstWith(const std::string& mask, FindData& data, const std::function<intptr_t(const std::string&, FindData&)>& first,
                       const std::function<int(intptr_t, FindData&)>& next) {
    uint32_t asked = data.attrib;
    intptr_t h = first(mask, data);
    if (asked & kFindDir) {
        while (!(data.attrib & kFindDir)) {
            // the handle takes findnext's answer: 0 on success
            h = next(h, data);
            if (h == -1) break;
        }
    }
    return h;
}

intptr_t findFirst(const std::string& mask, FindData& data) { return findFirstWith(mask, data, crtFindFirst, crtFindNext); }

int findNext(intptr_t handle, FindData& data) { return crtFindNext(handle, data); }

}
