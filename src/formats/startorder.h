#pragma once
// the order of a scene's start request on the web (engine/runtime.cpp Runtime::prepared): a request's files come in
// its order, and a scene held past its 3 s waits on its first reads for what is still on the way, so what it reads
// first goes first
#include <string>
#include <vector>

namespace bloomoo::formats {

// `background` (the scene's BACKGROUND, "" for none), the scene's own start files, then the board its __INIT__ loads:
// what that room reads first (`boardFirst`, the manifest's "boardfirst" line: its _def rows, its entry talk), then
// the rest of the board's files (its folder, its music). each file once, at its first place
std::vector<std::string> startOrder(const std::string& background, const std::vector<std::string>& own,
                                    const std::vector<std::string>& boardFirst, const std::vector<std::string>& board);

}
