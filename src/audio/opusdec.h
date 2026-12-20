#pragma once
// ogg opus over the file bytes in memory (rfc 7845, channel mapping 0: mono or stereo)
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

struct OpusDecoder;

namespace bloomoo::audio {

class OpusStream {
public:
    explicit OpusStream(std::shared_ptr<const std::string> data);
    ~OpusStream();
    OpusStream(const OpusStream&) = delete;
    OpusStream& operator=(const OpusStream&) = delete;

    // false when the headers are not an opus stream this can play
    bool ok() const { return dec_ != nullptr; }
    int channels() const { return channels_; }
    // the rate the samples are meant for: assetpack's files say so in a BLOOMOO_RATE tag (the
    // wav's own, coded as the opus rate 160/147 of it), any other stream plays at 48000
    int rate() const { return rate_; }
    // frames after the pre-skip up to the last granule
    size_t frames() const { return frames_; }
    // decodes up to `max` frames into `out` (interleaved); 0 at the end
    size_t read(int16_t* out, size_t max);

private:
    bool nextPacket(const uint8_t*& p, size_t& n);
    std::shared_ptr<const std::string> data_;
    OpusDecoder* dec_ = nullptr;
    int channels_ = 0, rate_ = 0, decodeRate_ = 48000;
    size_t frames_ = 0, given_ = 0, skip_ = 0;
    size_t pos_ = 0;  // next page
    // segments of the current page still to read
    size_t segAt_ = 0, segCount_ = 0, bodyAt_ = 0, pageAt_ = 0;
    std::vector<uint8_t> pkt_;
    std::vector<int16_t> buf_;
    size_t bufAt_ = 0, bufLen_ = 0;  // frames
};

// "OggS" with OpusHead as the first packet
bool isOggOpus(const std::string& d);

// the opus rate a sound of `rate` is coded at: the opus rates themselves, and the rates 147/160
// of one (22050 as 24000, 44100 as 48000). those keep their own samples, only the codec takes
// them as running 160/147 faster, so decoding at that rate gives back the very same samples at
// the very same count, with no resampler on either side. OpusHead's input rate keeps the wav's
// real one; a player that ignores it (ffplay, browsers) plays these about 9% fast and high,
// which is fine: only this decoder ever reads the game's sounds. 0 for a rate that has none
inline int opusCodedRate(int rate) {
    for (int r : {8000, 12000, 16000, 24000, 48000})
        if (rate == r || (int64_t)rate * 160 == (int64_t)r * 147) return r;
    return 0;
}

}
