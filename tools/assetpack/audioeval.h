#pragma once
#include "tools/assetpack/ogg.h"

#include <filesystem>
#include <string>
#include <vector>

// a packed sound (ogg opus or vorbis) back to 16 bit pcm; false when it cannot be read
bool decodeCoded(const std::string& data, WavPcm& out);

// assetpack --audio-eval GAME_DIR [--every N] [setting...]: every (or every nth) wav coded with
// each setting ("vorbis", "opus:KBPS[:HINT]", "opus" for what the packer picks), scored per
// sound class against the wav
int audioEval(const std::filesystem::path& game, int every, int jobs, const std::vector<std::string>& settings);
