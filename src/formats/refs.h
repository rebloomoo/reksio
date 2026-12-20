#pragma once
// file names a game text mentions (scripts, classes, sequences, db rows), and the sounds an
// animation plays: what a scene will load, found ahead of time (preloading, web manifests)
#include <functional>
#include <string>
#include <vector>

namespace bloomoo::formats {

// names as written: "FILE.ANN", "$WAVS\X.WAV", "DIR\Y.IMG"; a sequence's WAVFN = X gives X.WAV.
// coded texts ({<C:n>}) are decoded first
std::vector<std::string> textFileRefs(const std::string& data);

// the frame sounds of an ann file (a frame naming several, split on ';', gives each)
std::vector<std::string> annSoundRefs(const std::string& data);

// logical paths a name may stand for, tried in the given dirs, then wavs, common, the root;
// only the ones `exists` knows are returned
std::vector<std::string> resolveRefs(const std::vector<std::string>& names, const std::vector<std::string>& dirs,
                                     const std::function<bool(const std::string&)>& exists);

}
