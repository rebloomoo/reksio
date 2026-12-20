#include "tools/assetpack/soundmatch.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <map>
#include <thread>

namespace bloomoo::assetpack {

MonoSound monoOf(const std::string& name, const WavPcm& pcm) {
    MonoSound m;
    m.name = name;
    m.rate = pcm.rate;
    m.channels = pcm.channels;
    m.category = soundClass(name, pcm.rate);
    size_t n = pcm.frames(), ch = (size_t)std::max(pcm.channels, 1);
    m.samples.resize(n);
    for (size_t i = 0; i < n; i++) {
        int sum = 0;
        for (size_t c = 0; c < ch; c++) sum += pcm.samples[i * ch + c];
        m.samples[i] = (int16_t)(sum / (int)ch);
    }
    return m;
}

std::string wavLoopChunks(const std::string& w) {
    std::string out;
    for (size_t i = 12; i + 8 <= w.size();) {
        auto* b = (const uint8_t*)w.data() + i + 4;
        size_t sz = (size_t)b[0] | (size_t)b[1] << 8 | (size_t)b[2] << 16 | (size_t)b[3] << 24;
        if (!w.compare(i, 4, "smpl") || !w.compare(i, 4, "cue ")) out += w.substr(i, 8 + sz);
        i += 8 + sz + (sz & 1);
    }
    return out;
}

const char* categoryName(SoundClass c) {
    return c == SoundClass::Music ? "music" : c == SoundClass::Sfx ? "sfx" : "speech";
}

bool passes(const SoundMatch& m, const MatchRules& r) {
    return !m.stream.empty() && m.wavFrames == m.streamFrames && m.sameForm && m.lag == 0 && m.corr >= r.minCorr &&
           std::fabs(m.gainDb) <= r.maxGainDb;
}

std::string sharedSoundProblem(const std::string& logical, const WavPcm& wav, const std::string& theirs, const WavPcm& decoded) {
    if (!sameGroup(soundClass(logical, wav.rate), soundClass(theirs, decoded.rate)))
        return std::string(categoryName(soundClass(logical, wav.rate))) + " shared with " + categoryName(soundClass(theirs, decoded.rate));
    if (decoded.rate != wav.rate)
        return "rate " + std::to_string(wav.rate) + " shared with " + std::to_string(decoded.rate);
    if (decoded.frames() != wav.frames())
        return std::to_string(wav.frames()) + " frames shared with " + std::to_string(decoded.frames());
    return "";
}

namespace {

constexpr int kEnvelopePerSecond = 86;
// quieter than this (rms, of 32768) is silence: it would correlate with anything
constexpr double kSilentRms = 16;

struct Prepared {
    const MonoSound* s = nullptr;
    std::vector<float> env;   // rms per window
    std::vector<int16_t> low; // every 8 samples averaged, for finding the lag
    double energy = 0;
};

Prepared prepare(const MonoSound& s) {
    Prepared p;
    p.s = &s;
    size_t win = (size_t)std::max(1, s.rate / kEnvelopePerSecond), n = s.samples.size();
    p.env.reserve(n / win + 1);
    for (size_t i = 0; i < n; i += win) {
        double e = 0;
        size_t end = std::min(n, i + win);
        for (size_t k = i; k < end; k++) e += (double)s.samples[k] * s.samples[k];
        p.energy += e;
        p.env.push_back((float)std::sqrt(e / (double)(end - i)));
    }
    p.low.reserve(n / 8 + 1);
    for (size_t i = 0; i + 8 <= n; i += 8) {
        int sum = 0;
        for (size_t k = 0; k < 8; k++) sum += s.samples[i + k];
        p.low.push_back((int16_t)(sum / 8));
    }
    return p;
}

// how alike two envelopes are, the mean taken off, for a few windows of slip either way
double envelopeCorr(const std::vector<float>& a, const std::vector<float>& b) {
    double best = -1;
    for (int lag = -3; lag <= 3; lag++) {
        size_t ai = lag < 0 ? (size_t)-lag : 0, bi = lag > 0 ? (size_t)lag : 0;
        if (ai >= a.size() || bi >= b.size()) continue;
        size_t n = std::min(a.size() - ai, b.size() - bi);
        double ma = 0, mb = 0;
        for (size_t i = 0; i < n; i++) ma += a[ai + i], mb += b[bi + i];
        ma /= (double)n, mb /= (double)n;
        double ab = 0, aa = 0, bb = 0;
        for (size_t i = 0; i < n; i++) {
            double x = a[ai + i] - ma, y = b[bi + i] - mb;
            ab += x * y, aa += x * x, bb += y * y;
        }
        if (aa > 0 && bb > 0) best = std::max(best, ab / std::sqrt(aa * bb));
    }
    return best;
}

// the sum of a[i] * b[i + lag] over what both have
double dot(const int16_t* a, size_t na, const int16_t* b, size_t nb, int lag) {
    size_t ai = lag < 0 ? (size_t)-lag : 0, bi = lag > 0 ? (size_t)lag : 0;
    if (ai >= na || bi >= nb) return 0;
    size_t n = std::min(na - ai, nb - bi);
    int64_t sum = 0;
    for (size_t i = 0; i < n; i++) sum += (int32_t)a[ai + i] * b[bi + i];
    return (double)sum;
}

SoundMatch compare(const Prepared& w, const Prepared& c) {
    SoundMatch m;
    m.wav = w.s->name;
    m.stream = c.s->name;
    m.category = w.s->category;
    m.wavFrames = w.s->samples.size();
    m.streamFrames = c.s->samples.size();
    m.sameForm = w.s->channels == c.s->channels && w.s->loops == c.s->loops;
    // the lag: coarse on the averaged samples, then sample by sample around it
    int coarse = 0;
    double top = -1e300;
    for (int lag = -64; lag <= 64; lag++) {
        double d = dot(w.low.data(), w.low.size(), c.low.data(), c.low.size(), lag);
        if (d > top) top = d, coarse = lag;
    }
    const int16_t* a = w.s->samples.data();
    const int16_t* b = c.s->samples.data();
    size_t na = m.wavFrames, nb = m.streamFrames;
    top = -1e300;
    for (int lag = coarse * 8 - 8; lag <= coarse * 8 + 8; lag++) {
        double d = dot(a, na, b, nb, lag);
        if (d > top) top = d, m.lag = lag;
    }
    if (w.energy > 0 && c.energy > 0) m.corr = top / std::sqrt(w.energy * c.energy);
    // what the player would hear against the wav: lag taken as it is, nothing rescaled
    size_t ai = m.lag < 0 ? (size_t)-m.lag : 0, bi = m.lag > 0 ? (size_t)m.lag : 0;
    size_t n = ai < na && bi < nb ? std::min(na - ai, nb - bi) : 0;
    double ea = 0, eb = 0, diff = 0;
    for (size_t i = 0; i < n; i++) {
        double x = a[ai + i], y = b[bi + i];
        ea += x * x, eb += y * y, diff += (x - y) * (x - y);
    }
    if (diff > 0 && ea > 0) m.snrDb = 10 * std::log10(ea / diff);
    else if (ea > 0) m.snrDb = 120;
    if (ea > 0 && eb > 0) m.gainDb = 10 * std::log10(eb / ea);
    return m;
}

}

std::vector<SoundMatch> matchSounds(const std::vector<MonoSound>& wavs, const std::vector<MonoSound>& streams, int jobs,
                                    const MatchRules& rules) {
    std::vector<Prepared> ps(streams.size()), pw(wavs.size());
    auto parallel = [&](size_t count, auto&& fn) {
        std::atomic<size_t> next{0};
        std::vector<std::thread> pool;
        for (int i = 0; i < std::max(1, jobs); i++)
            pool.emplace_back([&] {
                for (size_t k; (k = next++) < count;) fn(k);
            });
        for (auto& t : pool) t.join();
    };
    parallel(streams.size(), [&](size_t i) { ps[i] = prepare(streams[i]); });
    parallel(wavs.size(), [&](size_t i) { pw[i] = prepare(wavs[i]); });
    // music apart from the rest, by rate; the shortest first
    std::map<std::pair<int, int>, std::vector<const Prepared*>> byRate;
    for (auto& p : ps)
        if (!p.s->samples.empty()) byRate[{p.s->category == SoundClass::Music ? 1 : 0, p.s->rate}].push_back(&p);
    for (auto& [rate, list] : byRate)
        std::sort(list.begin(), list.end(), [](const Prepared* a, const Prepared* b) { return a->s->samples.size() < b->s->samples.size(); });
    std::vector<SoundMatch> out(wavs.size());
    parallel(wavs.size(), [&](size_t i) {
        const Prepared& w = pw[i];
        SoundMatch& best = out[i];
        best.wav = w.s->name;
        best.category = w.s->category;
        best.wavFrames = w.s->samples.size();
        size_t n = best.wavFrames;
        if (!n || std::sqrt(w.energy / (double)n) < kSilentRms) return;
        auto it = byRate.find({w.s->category == SoundClass::Music ? 1 : 0, w.s->rate});
        if (it == byRate.end()) return;
        // wider than the rule (the same length), so that near misses show in the report
        size_t slack = (size_t)std::max((double)w.s->rate * 0.05, 0.4 * (double)n);
        std::vector<std::pair<double, const Prepared*>> cand;
        for (const Prepared* c : it->second) {
            size_t m = c->s->samples.size();
            if (c->s->name == w.s->name || m + slack < n) continue;
            if (m > n + slack) break;
            if (std::sqrt(c->energy / (double)m) < kSilentRms) continue;
            cand.push_back({envelopeCorr(w.env, c->env), c});
        }
        // the same length first: a longer take of the sound must not hide the one that fits
        std::stable_sort(cand.begin(), cand.end(), [&](auto& a, auto& b) {
            bool sa = a.second->s->samples.size() == n, sb = b.second->s->samples.size() == n;
            return sa != sb ? sa : a.first > b.first;
        });
        for (size_t k = 0; k < cand.size() && k < 12; k++) {
            SoundMatch m = compare(w, *cand[k].second);
            m.accepted = passes(m, rules);
            if ((m.accepted && !best.accepted) || (m.accepted == best.accepted && m.corr > best.corr) || best.stream.empty()) best = m;
        }
    });
    return out;
}

}
