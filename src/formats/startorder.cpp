#include "formats/startorder.h"

#include <set>

namespace bloomoo::formats {

std::vector<std::string> startOrder(const std::string& background, const std::vector<std::string>& own,
                                    const std::vector<std::string>& boardFirst, const std::vector<std::string>& board) {
    std::vector<std::string> out;
    std::set<std::string> seen;
    auto add = [&](const std::string& f) {
        if (!f.empty() && seen.insert(f).second) out.push_back(f);
    };
    add(background);
    for (auto& f : own) add(f);
    for (auto& f : boardFirst) add(f);
    for (auto& f : board) add(f);
    return out;
}

}
