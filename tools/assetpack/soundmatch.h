#pragma once
// which sounds of a game are the same sound as a sound of an earlier game, found by the decoded
// audio and not by the name (same name often is another recording). a shared file stands in for
// the wav exactly: same length, rate, channels, loop chunks and category, nothing cut or filled
#include "tools/assetpack/ogg.h"

#include <cstddef>
#include <string>
#include <vector>

namespace bloomoo::assetpack {

// one channel of a sound, the channels mixed, with what must agree for a share
struct MonoSound {
    std::string name;
    int rate = 0, channels = 1;
    SoundClass category = SoundClass::Speech;
    std::string loops;  // the wav's smpl and cue chunks
    std::vector<int16_t> samples;
};
MonoSound monoOf(const std::string& name, const WavPcm& pcm);
// the chunks of a wav file that hold loop points, as they are
std::string wavLoopChunks(const std::string& wav);
const char* categoryName(SoundClass c);
// music meets music only, speech and effects each other (same encode settings)
inline bool sameGroup(SoundClass a, SoundClass b) { return (a == SoundClass::Music) == (b == SoundClass::Music); }

// the best candidate of the wav's own category, whether it passed or not
struct SoundMatch {
    std::string wav, stream;     // names; stream empty when no candidate came up at all
    SoundClass category = SoundClass::Speech;
    size_t wavFrames = 0, streamFrames = 0;
    bool sameForm = false;       // same channels and loop chunks
    int lag = 0;                 // samples the candidate comes late against the wav
    double corr = 0;             // normalized correlation at that lag, what lies past the shorter end counts
    double snrDb = 0;            // wav against wav minus candidate, gain untouched (a report only)
    double gainDb = 0;           // loudness of the candidate against the wav
    bool accepted = false;
};

// what a pair must reach to count as the same sound. the candidates are decodes of vorbis, which
// keeps the waveform, so the comparison is on the samples themselves
struct MatchRules {
    // measured on the rikwa wavs against rikn's, every candidate of a wide search: 16 pairs at
    // 0.957 and above, the next one at 0.53. noisy effects (water, wind) are the lowest, their
    // vorbis copies keep only so much of the waveform
    double minCorr = 0.95;
    double maxGainDb = 1.0;      // one is 6 dB louder than the other: another mix, not the same sound
};
bool passes(const SoundMatch& m, const MatchRules& r);

// candidates: of the same group and rate, never the wav itself, about the same length (near misses show in the report), the
// closest envelopes compared on the samples. one result per wav, in order; one that passes goes
// before any that does not
std::vector<SoundMatch> matchSounds(const std::vector<MonoSound>& wavs, const std::vector<MonoSound>& streams, int jobs,
                                    const MatchRules& rules = {});

// the build's last word on a share: what is wrong with a packed file `decoded` standing in for the
// wav, "" when nothing. `theirs` is the path it is the earlier game's sound under
std::string sharedSoundProblem(const std::string& logical, const WavPcm& wav, const std::string& theirs, const WavPcm& decoded);

}
