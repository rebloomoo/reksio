#include "engine/perf.h"

#include <algorithm>
#include <map>
#include <vector>

namespace bloomoo::engine {

PerfBucket* perfBuckets() {
    static thread_local PerfBucket b[PerfKinds] = {{"read"}, {"ann parse"}, {"pixel decode"}, {"sound"}, {"img"}, {"cnv parse"}, {"create"}, {"init scripts"}, {"render"}, {"timers"}, {"anims"}, {"sounds"}, {"input"}, {"scene domodal"}, {"unload"}, {"__init__"}};
    return b;
}

static thread_local std::map<std::string, std::pair<double, int>> gMethods;

void perfMethod(const std::string& key, double ms) {
    auto& m = gMethods[key];
    m.first += ms;
    m.second++;
}

void perfReport(double frameMs) {
    std::fprintf(stderr, "slow frame %.1f ms:", frameMs);
    for (int i = 0; i < PerfKinds; i++) {
        auto& b = perfBuckets()[i];
        if (b.count) std::fprintf(stderr, "  %s %.1f ms x%d", b.name, b.ms, b.count);
    }
    std::fprintf(stderr, "\n");
    std::vector<std::pair<double, std::string>> top;
    for (auto& [k, v] : gMethods) top.push_back({v.first, k + " x" + std::to_string(v.second)});
    std::sort(top.rbegin(), top.rend());
    for (size_t i = 0; i < top.size() && i < 6; i++) std::fprintf(stderr, "    %.2f ms %s\n", top[i].first, top[i].second.c_str());
}

void perfClear() {
    gMethods.clear();
    for (int i = 0; i < PerfKinds; i++) perfBuckets()[i].ms = 0, perfBuckets()[i].count = 0;
}

}
