#include "platform/navgrid.h"

#include <algorithm>
#include <cstdlib>
#include <tuple>

namespace bloomoo::platform {

int navSpatial(const std::vector<std::pair<int, int>>& middles, const std::vector<bool>& can, int from, NavDir d) {
    const int n = (int)middles.size();
    if (from < 0 || from >= n || !can[(size_t)from]) {
        for (int i = 0; i < n; i++)
            if (can[(size_t)i]) return i;
        return -1;
    }
    const auto [fx, fy] = middles[(size_t)from];
    int best = from;
    std::tuple<int, int, int> bestKey{0, 0, 0};
    for (int i = 0; i < n; i++) {
        if (i == from || !can[(size_t)i]) continue;
        const int dx = middles[(size_t)i].first - fx, dy = middles[(size_t)i].second - fy;
        // along the way, and aside of it
        int along = 0, aside = 0;
        switch (d) {
        case NavDir::Left: along = -dx, aside = std::abs(dy); break;
        case NavDir::Right: along = dx, aside = std::abs(dy); break;
        case NavDir::Up: along = -dy, aside = std::abs(dx); break;
        case NavDir::Down: along = dy, aside = std::abs(dx); break;
        }
        if (along <= 0) continue;
        const std::tuple<int, int, int> key{aside == 0 ? 0 : 1, along, aside};
        if (best == from || key < bestKey) best = i, bestKey = key;
    }
    return best;
}

int navLines(const std::vector<int>& line, const std::vector<bool>& button, int from, NavDir d, int& col) {
    const int n = (int)line.size();
    auto buttonsOn = [&](int l) {
        std::vector<int> out;
        for (int i = 0; i < n; i++)
            if (line[(size_t)i] == l && button[(size_t)i]) out.push_back(i);
        return out;
    };
    if (from < 0 || from >= n || !button[(size_t)from]) {
        col = -1;
        for (int i = 0; i < n; i++)
            if (button[(size_t)i]) return i;
        return -1;
    }
    const std::vector<int> here = buttonsOn(line[(size_t)from]);
    int c = 0;
    while (here[(size_t)c] != from) c++;
    if (d == NavDir::Left || d == NavDir::Right) {
        const int to = c + (d == NavDir::Right ? 1 : -1);
        if (to < 0 || to >= (int)here.size()) return from;
        col = to;
        return here[(size_t)to];
    }
    if (col < 0) col = c;
    // the lines in order, round at the ends: the next one that has buttons (this one again when no other has)
    const int first = line.front(), last = line.back(), count = last - first + 1, step = d == NavDir::Down ? 1 : -1;
    int l = line[(size_t)from];
    for (int k = 0; k < count; k++) {
        l = first + ((l - first + step) % count + count) % count;
        const std::vector<int> there = buttonsOn(l);
        if (!there.empty()) return there[(size_t)std::min(col, (int)there.size() - 1)];
    }
    return from;
}

}
