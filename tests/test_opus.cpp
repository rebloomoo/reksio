// the packed sounds: ogg opus from assetpack keeps every wav's sample count, rate and timing
#include <doctest.h>

#include "audio/opusdec.h"
#include "audio/pcm.h"
#include "tools/assetpack/ogg.h"

#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <thread>

using namespace bloomoo;
namespace fs = std::filesystem;

namespace {
// a 16 bit wav, `fill(frame, channel)` giving the samples
template <class F>
std::string wavOf(int rate, int channels, size_t frames, F fill) {
    std::string d = "RIFF";
    auto put = [&](uint32_t v, int n) {
        for (int i = 0; i < n; i++) d += (char)((v >> (8 * i)) & 0xff);
    };
    put((uint32_t)(36 + frames * channels * 2), 4);
    d += "WAVEfmt ";
    put(16, 4);
    put(1, 2);
    put((uint32_t)channels, 2);
    put((uint32_t)rate, 4);
    put((uint32_t)(rate * channels * 2), 4);
    put((uint32_t)(channels * 2), 2);
    put(16, 2);
    d += "data";
    put((uint32_t)(frames * channels * 2), 4);
    for (size_t f = 0; f < frames; f++)
        for (int c = 0; c < channels; c++) put((uint16_t)(int16_t)fill(f, c), 2);
    return d;
}

// a noisy chord with a slow swell, so a shift of a few samples shows in the correlation
int16_t music(size_t f, int rate) {
    static uint32_t seed = 1;
    seed = seed * 1664525u + 1013904223u;
    double t = (double)f / rate;
    double v = 0.3 * std::sin(2 * M_PI * 440 * t) + 0.2 * std::sin(2 * M_PI * 1250 * t) +
               0.05 * ((double)(seed >> 8) / (1 << 24) - 0.5);
    return (int16_t)(v * (0.6 + 0.4 * std::sin(2 * M_PI * 3 * t)) * 20000);
}

std::vector<int16_t> decodeAllOpus(const std::string& ogg, int* rate = nullptr, int* ch = nullptr) {
    audio::OpusStream s(std::make_shared<const std::string>(ogg));
    REQUIRE(s.ok());
    if (rate) *rate = s.rate();
    if (ch) *ch = s.channels();
    std::vector<int16_t> out(s.frames() * s.channels());
    size_t at = 0;
    while (at < s.frames()) {
        size_t n = s.read(&out[at * s.channels()], s.frames() - at);
        REQUIRE(n > 0);  // never short of its length
        at += n;
    }
    int16_t extra[16];
    CHECK(s.read(extra, 8) == 0);
    return out;
}

std::string slurp(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}
}

TEST_CASE("opus: the wav's own sample count at its own rate, for any length") {
    for (int rate : {22050, 44100, 11025, 8000, 48000})
        for (size_t frames : {(size_t)0, (size_t)1, (size_t)155, (size_t)156, (size_t)157, (size_t)479, (size_t)480,
                              (size_t)481, (size_t)961, (size_t)rate * 2 + 13}) {
            CAPTURE(rate);
            CAPTURE(frames);
            std::string wav = wavOf(rate, 1, frames, [&](size_t f, int) { return music(f, rate); });
            std::string ogg;
            REQUIRE(wavToOpus(wav, 32, 0, ogg));
            REQUIRE(audio::isOggOpus(ogg));
            int r = 0, ch = 0;
            auto pcm = decodeAllOpus(ogg, &r, &ch);
            CHECK(r == rate);
            CHECK(ch == 1);
            CHECK(pcm.size() == frames);
            // and the engine's sound: the same frames, rate and length in ms as the wav itself
            auto a = audio::decodeSound(wav), b = audio::decodeSound(ogg);
            CHECK(b->rate == a->rate);
            CHECK(b->channels == a->channels);
            CHECK(b->frames() == a->frames());
            CHECK(b->durationMs() == a->durationMs());
            for (int i = 0; i < 2000 && b->readyFrames() < b->frames(); i++)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            CHECK(b->readyFrames() == b->frames());
        }
    std::string empty;
    CHECK(wavToOpus("", 32, 0, empty));
    CHECK(empty.empty());
    CHECK(audio::decodeSound(empty)->frames() == 0);
}

TEST_CASE("opus: the coder's delay is trimmed to the sample, the start and end line up") {
    const int rate = 22050;
    const size_t frames = rate * 3 / 2;
    std::vector<int16_t> src(frames);
    for (size_t f = 0; f < frames; f++) src[f] = music(f, rate);
    std::string wav = wavOf(rate, 1, frames, [&](size_t f, int) { return src[f]; });
    for (int kbps : {24, 48, 96}) {
        CAPTURE(kbps);
        std::string ogg;
        REQUIRE(wavToOpus(wav, kbps, 0, ogg));
        auto pcm = decodeAllOpus(ogg);
        REQUIRE(pcm.size() == frames);
        int bestLag = 99;
        double best = -1;
        for (int lag = -40; lag <= 40; lag++) {
            double c = 0;
            for (size_t i = 0; i < frames; i++) {
                int64_t j = (int64_t)i + lag;
                if (j >= 0 && j < (int64_t)frames) c += (double)src[i] * pcm[(size_t)j];
            }
            if (c > best) best = c, bestLag = lag;
        }
        CHECK(bestLag == 0);
        double se = 0, ne = 0;
        for (size_t i = 0; i < frames; i++) se += (double)src[i] * src[i], ne += std::pow((double)src[i] - pcm[i], 2);
        CHECK(10 * std::log10(se / ne) > 6);
    }
}

TEST_CASE("opus: a stereo wav holding one channel twice is coded mono, a real one stays stereo") {
    const int rate = 22050;
    std::string same = wavOf(rate, 2, 5000, [&](size_t f, int) { return (int16_t)(f * 37 % 2000 - 1000); });
    std::string ogg;
    OpusInfo info;
    REQUIRE(wavToOpus(same, 32, 0, ogg, &info));
    CHECK(info.monoFromStereo);
    int ch = 0;
    CHECK(decodeAllOpus(ogg, nullptr, &ch).size() == 5000);
    CHECK(ch == 1);
    // the engine plays the mono copy in both ears, the way it plays any mono sound
    auto p = audio::decodeSound(ogg);
    CHECK(p->channels == 1);
    CHECK(p->frames() == 5000);
    std::string differ = wavOf(rate, 2, 5000, [&](size_t f, int c) { return (int16_t)(c ? f % 300 : f % 700); });
    info = OpusInfo();
    REQUIRE(wavToOpus(differ, 32, 0, ogg, &info));
    CHECK_FALSE(info.monoFromStereo);
    CHECK(decodeAllOpus(ogg, nullptr, &ch).size() == 5000 * 2);
    CHECK(ch == 2);
}

TEST_CASE("opus: a rate opus has none for is refused; vorbis packs still play") {
    std::string wav = wavOf(32000, 1, 1000, [](size_t f, int) { return (int16_t)(f * 13); });
    std::string ogg;
    CHECK_FALSE(wavToOpus(wav, 32, 0, ogg));
    REQUIRE(wavToOgg(wav, ogg));
    auto p = audio::decodeSound(ogg);
    CHECK(p->rate == 32000);
    CHECK(p->frames() == 1000);
}

#if defined(BLOOMOO_GAME_DIR) && defined(BLOOMOO_DATA_DIR)
TEST_CASE("opus: every staged game sound has its wav's sample count, rate and length in ms") {
    fs::path game(BLOOMOO_GAME_DIR), data(BLOOMOO_DATA_DIR);
    if (!fs::is_directory(game / "wavs") || !fs::exists(data / "index.txt")) {
        MESSAGE("no staged data yet (build.sh packs it after the tests)");
        return;
    }
    // index.txt: logical path, stored path (another path's copy when two came out the same)
    std::map<std::string, std::string> stored;
    {
        std::istringstream ss(slurp(data / "index.txt"));
        std::string line;
        while (std::getline(ss, line)) {
            size_t t = line.find('\t'), t2 = line.find('\t', t + 1);
            if (t != std::string::npos) stored[line.substr(0, t)] = line.substr(t + 1, t2 - t - 1);
        }
    }
    size_t checked = 0, opus = 0, decoded = 0, i = 0;
    for (auto it = fs::recursive_directory_iterator(game); it != fs::recursive_directory_iterator(); ++it) {
        std::string ext = it->path().extension().string();
        for (char& c : ext) c = (char)std::tolower((unsigned char)c);
        if (!it->is_regular_file() || ext != ".wav") continue;
        fs::path rel = fs::relative(it->path(), game);
        auto st = stored.find(rel.generic_string());
        fs::path packed = st != stored.end() ? data / st->second : data / rel.parent_path() / (rel.stem().string() + ".ogg");
        if (!fs::exists(packed)) continue;
        CAPTURE(rel.generic_string());
        std::string wav = slurp(it->path()), ogg = slurp(packed);
        auto a = audio::decodeSound(wav);
        if (wav.empty()) {
            CHECK(ogg.empty());
            continue;
        }
        checked++;
        if (!audio::isOggOpus(ogg)) continue;  // packed before opus (the next pack redoes it)
        opus++;
        audio::OpusStream s(std::make_shared<const std::string>(ogg));
        REQUIRE(s.ok());
        CHECK(s.rate() == a->rate);
        CHECK(s.frames() == a->frames());
        audio::Pcm b;
        b.rate = s.rate();
        b.total = s.frames();
        CHECK(b.durationMs() == a->durationMs());
        // every 16th one decoded through: the packets really hold that many samples
        if (i++ % 16 == 0) {
            CHECK(decodeAllOpus(ogg).size() == a->samples.size());
            decoded++;
        }
    }
    MESSAGE(checked << " sounds, " << opus << " opus, " << decoded << " decoded through");
}
#endif
