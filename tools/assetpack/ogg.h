#pragma once
#include <cstdint>
#include <string>
#include <vector>

// a pcm wave file's samples as 16 bit, interleaved
struct WavPcm {
    int channels = 0, rate = 0, bits = 0;
    std::vector<int16_t> samples;
    size_t frames() const { return channels ? samples.size() / (size_t)channels : 0; }
};
// riff wave, pcm 8/16 bit, mono/stereo; false for anything else
bool readWav(const std::string& wav, WavPcm& out);

// pcm wav (8/16 bit, any rate, mono/stereo) to ogg vorbis. empty input gives empty output
bool wavToOgg(const std::string& wav, std::string& out);

// bumped whenever the opus output for the same wav and bitrate changes (the cache key and the
// mark in the file's tags say which one made a file)
// 2: built without fused multiply-add (-ffp-contract=off, opus intrinsics off)
constexpr int kOpusVersion = 2;

struct OpusInfo {
    bool monoFromStereo = false;  // both channels held the same samples
    int channels = 0;
};
// pcm wav to ogg opus at `kbps` (hint: 0 none, 1 speech, 2 music). the stream keeps the wav's
// sample count exactly (pre-skip and the last granule trim the codec's delay and padding).
// empty input gives empty output; false when the wav cannot be read or its rate has no opus
// rate (audio::opusCodedRate)
bool wavToOpus(const std::string& wav, int kbps, int hint, std::string& out, OpusInfo* info = nullptr);
// the mark wavToOpus leaves in the tags, to tell a packed file is current
std::string opusMark(int kbps, int hint);

// what a sound is, for its bitrate: the scene music lies in the game's root (the definition's
// MUSIC=) and the organ pieces are the only 44.1 kHz files; the effects are named sfx*
enum class SoundClass { Speech, Sfx, Music };
SoundClass soundClass(const std::string& logical, int rate);
struct OpusChoice {
    int kbps, hint;
};
OpusChoice opusChoice(SoundClass c);
