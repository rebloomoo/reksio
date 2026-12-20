#pragma once
// decoded sound data: 16 bit interleaved pcm
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <algorithm>
#include <vector>

namespace bloomoo::audio {

struct Pcm {
    int rate = 22050;
    int channels = 1;
    std::vector<int16_t> samples;  // interleaved
    // ogg sounds know their length up front and decode on a worker; until then the frames
    // past `ready` read as silence (the timing never waits for the decoder)
    size_t total = 0;  // 0: the length is samples.size()
    std::atomic<size_t> ready{SIZE_MAX};
    size_t frames() const { return total ? total : channels ? samples.size() / channels : 0; }
    size_t readyFrames() const { return std::min(ready.load(std::memory_order_acquire), frames()); }
    // length in ms at the given playback rate
    uint32_t durationMs(int playRate = 0) const;
    // the file it came from (Resources::loadSound), for trace diffs (BLOOMOO_SOUNDENDS)
    std::string source;
    // platform::Vfs::generation of the file when it was read (engine/resources.h)
    uint64_t gen = 0;
    // CSound4::load 0x100edca0 makes a buffer of it: false for a file shorter than 12 bytes or
    // one without RIFF / WAVE there (the packer's ogg stands for the wav)
    bool loads = true;
    // a music ring's file: the frame of it each ring frame holds (-1 silence), and whether it loops. the web's
    // sound out plays the file itself on from where the ring was, so a load that stops the ring's refill
    // goes on sounding
    std::shared_ptr<const Pcm> stream;
    std::vector<int32_t> streamAt;
    bool streamLoop = false;
};

// ogg opus (packed assets), ogg vorbis (assets packed before opus) or riff wave (raw game
// folder); empty data gives an empty sound that does not load
std::shared_ptr<Pcm> decodeSound(std::string data);

}
