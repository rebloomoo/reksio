// assetpack --audio-eval: how close the coded sounds come to their wavs, per sound class and
// coder setting. the score is a visqol-like spectral similarity (nsim on an erb band
// spectrogram, 1 = the same), with the log spectral distance and the plain snr beside it
#include "tools/assetpack/audioeval.h"

#include "audio/opusdec.h"
#include "tools/assetpack/ogg.h"

#include <vorbis/vorbisfile.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <thread>

namespace fs = std::filesystem;

namespace {

std::string slurp(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

struct MemFile {
    const std::string* d;
    size_t pos = 0;
};
size_t memRead(void* ptr, size_t size, size_t n, void* src) {
    auto* m = static_cast<MemFile*>(src);
    size_t want = size * n, left = m->d->size() - m->pos;
    if (want > left) want = left;
    std::memcpy(ptr, m->d->data() + m->pos, want);
    m->pos += want;
    return size ? want / size : 0;
}
int memSeek(void* src, ogg_int64_t off, int whence) {
    auto* m = static_cast<MemFile*>(src);
    int64_t base = whence == SEEK_SET ? 0 : whence == SEEK_CUR ? (int64_t)m->pos : (int64_t)m->d->size();
    int64_t p = base + off;
    if (p < 0 || p > (int64_t)m->d->size()) return -1;
    m->pos = (size_t)p;
    return 0;
}
long memTell(void* src) { return (long)static_cast<MemFile*>(src)->pos; }

}

bool decodeCoded(const std::string& data, WavPcm& out) {
    out = WavPcm();
    out.bits = 16;
    if (bloomoo::audio::isOggOpus(data)) {
        bloomoo::audio::OpusStream s(std::make_shared<const std::string>(data));
        if (!s.ok()) return false;
        out.channels = s.channels();
        out.rate = s.rate();
        out.samples.assign(s.frames() * (size_t)s.channels(), 0);
        size_t at = 0;
        while (at < s.frames()) {
            size_t n = s.read(&out.samples[at * out.channels], s.frames() - at);
            if (!n) return false;  // the stream ran out before its length
            at += n;
        }
        return true;
    }
    MemFile mf{&data};
    OggVorbis_File vf;
    ov_callbacks cb{memRead, memSeek, nullptr, memTell};
    if (ov_open_callbacks(&mf, &vf, nullptr, 0, cb) != 0) return false;
    vorbis_info* vi = ov_info(&vf, -1);
    out.channels = vi->channels;
    out.rate = (int)vi->rate;
    char buf[16384];
    int section = 0;
    for (long n; (n = ov_read(&vf, buf, sizeof buf, 0, 2, 1, &section)) > 0;) {
        size_t k = out.samples.size();
        out.samples.resize(k + (size_t)n / 2);
        std::memcpy(&out.samples[k], buf, (size_t)n / 2 * 2);
    }
    ov_clear(&vf);
    return true;
}

namespace {

void fft(std::vector<std::complex<float>>& a) {
    size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; i++) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        float ang = -2 * (float)M_PI / (float)len;
        std::complex<float> wl(std::cos(ang), std::sin(ang));
        for (size_t i = 0; i < n; i += len) {
            std::complex<float> w(1);
            for (size_t k = 0; k < len / 2; k++) {
                auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= wl;
            }
        }
    }
}

// band powers in db, [frame * bands + band], erb spaced from 50 hz to the nyquist
struct Spec {
    int bands = 0;
    size_t frames = 0;
    std::vector<float> db, frameDb;
};

Spec spectrogram(const std::vector<float>& x, int rate) {
    Spec s;
    size_t n = 256;
    while ((double)n < rate * 0.0232) n <<= 1;
    size_t hop = n / 2;
    auto erb = [](double f) { return 21.4 * std::log10(1 + 0.00437 * f); };
    const int want = 32;
    double lo = erb(50), hi = erb(rate / 2.0);
    std::vector<int> bandOf(n / 2 + 1, -1);
    std::vector<int> used(want, 0);
    for (size_t k = 1; k <= n / 2; k++) {
        double f = (double)k * rate / (double)n;
        if (f < 50) continue;
        int b = std::min(want - 1, (int)((erb(f) - lo) / (hi - lo) * want));
        bandOf[k] = b;
        used[b] = 1;
    }
    // bands no bin falls in (the lowest ones at this frame size) are left out
    std::vector<int> remap(want, -1);
    for (int b = 0; b < want; b++)
        if (used[b]) remap[b] = s.bands++;
    for (auto& b : bandOf)
        if (b >= 0) b = remap[b];
    std::vector<float> win(n);
    for (size_t i = 0; i < n; i++) win[i] = 0.5f - 0.5f * std::cos(2 * (float)M_PI * (float)i / (float)n);
    s.frames = x.size() >= n ? (x.size() - n) / hop + 1 : 1;
    s.db.assign(s.frames * s.bands, 0);
    s.frameDb.assign(s.frames, 0);
    std::vector<std::complex<float>> a(n);
    std::vector<double> pw(s.bands);
    for (size_t t = 0; t < s.frames; t++) {
        for (size_t i = 0; i < n; i++) {
            size_t k = t * hop + i;
            a[i] = k < x.size() ? x[k] * win[i] : 0.f;
        }
        fft(a);
        std::fill(pw.begin(), pw.end(), 0.0);
        double total = 0;
        for (size_t k = 1; k <= n / 2; k++)
            if (bandOf[k] >= 0) {
                double p = std::norm(a[k]);
                pw[bandOf[k]] += p;
                total += p;
            }
        for (int b = 0; b < s.bands; b++) s.db[t * s.bands + b] = (float)(10 * std::log10(pw[b] + 1e-10));
        s.frameDb[t] = (float)(10 * std::log10(total + 1e-10));
    }
    return s;
}

std::vector<float> mono(const WavPcm& w) {
    std::vector<float> x(w.frames());
    for (size_t i = 0; i < x.size(); i++) {
        float v = 0;
        for (int c = 0; c < w.channels; c++) v += w.samples[i * w.channels + c];
        x[i] = v / (32768.f * (float)w.channels);
    }
    return x;
}

struct Score {
    double nsim = 1, lsd = 0, snr = 0;
    int lag = 0;
};

// the cells of the frames within 50 db of the loudest one, both maps held at 60 db under the
// reference's loudest cell; nsim over a 3x3 gaussian window (band by frame), as visqol does
Score compare(const WavPcm& ref, const WavPcm& deg) {
    Score sc;
    auto x = mono(ref), y = mono(deg);
    double se = 0, ne = 0;
    for (size_t i = 0; i < x.size(); i++) {
        se += (double)x[i] * x[i];
        ne += (double)(x[i] - y[i]) * (x[i] - y[i]);
    }
    sc.snr = ne > 0 ? 10 * std::log10(se / ne) : 99;
    // the best lag within 32 samples either way: 0 when the coder's delay is trimmed right
    double best = -1e300;
    for (int lag = -32; lag <= 32; lag++) {
        double c = 0;
        for (size_t i = 0; i < x.size(); i++) {
            int64_t j = (int64_t)i + lag;
            if (j >= 0 && j < (int64_t)y.size()) c += (double)x[i] * y[(size_t)j];
        }
        if (c > best) best = c, sc.lag = lag;
    }
    Spec r = spectrogram(x, ref.rate), d = spectrogram(y, ref.rate);
    if (r.frames == 0 || r.bands == 0) return sc;
    float top = *std::max_element(r.db.begin(), r.db.end());
    float floorDb = top - 60, topFrame = *std::max_element(r.frameDb.begin(), r.frameDb.end());
    for (auto* v : {&r.db, &d.db})
        for (auto& c : *v) c = std::max(c, floorDb);
    const double L = 60, C1 = (0.01 * L) * (0.01 * L), C2 = (0.03 * L) * (0.03 * L) / 2;
    const double gw[3] = {std::exp(-2.0), 1, std::exp(-2.0)};  // sigma 0.5
    double nsimSum = 0, lsdSum = 0;
    size_t cells = 0, frames = 0;
    const int B = r.bands;
    for (size_t t = 0; t < r.frames; t++) {
        if (r.frameDb[t] < topFrame - 50) continue;
        double l2 = 0;
        for (int b = 0; b < B; b++) {
            double mr = 0, md = 0, wsum = 0;
            double rr = 0, dd = 0, rd = 0;
            for (int dt = -1; dt <= 1; dt++)
                for (int db = -1; db <= 1; db++) {
                    int64_t tt = std::clamp<int64_t>((int64_t)t + dt, 0, (int64_t)r.frames - 1);
                    int bb = std::clamp(b + db, 0, B - 1);
                    double w = gw[dt + 1] * gw[db + 1];
                    double vr = r.db[(size_t)tt * B + bb], vd = d.db[(size_t)tt * B + bb];
                    wsum += w;
                    mr += w * vr;
                    md += w * vd;
                    rr += w * vr * vr;
                    dd += w * vd * vd;
                    rd += w * vr * vd;
                }
            mr /= wsum, md /= wsum;
            double vr = std::max(0.0, rr / wsum - mr * mr), vd = std::max(0.0, dd / wsum - md * md);
            double cov = rd / wsum - mr * md;
            double lum = (2 * mr * md + C1) / (mr * mr + md * md + C1);
            double str = (cov + C2) / (std::sqrt(vr * vd) + C2);
            nsimSum += lum * str;
            cells++;
            double e = r.db[t * B + b] - d.db[t * B + b];
            l2 += e * e;
        }
        lsdSum += std::sqrt(l2 / B);
        frames++;
    }
    if (cells) sc.nsim = nsimSum / (double)cells;
    if (frames) sc.lsd = lsdSum / (double)frames;
    return sc;
}

struct Config {
    std::string name;
    bool opus = false;
    int kbps = 0, hint = 0;
};

}

int audioEval(const fs::path& game, int every, int jobs, const std::vector<std::string>& args) {
    std::vector<Config> configs;
    for (auto& a : args) {
        Config c;
        c.name = a;
        if (a == "vorbis") {
        } else if (a.rfind("opus:", 0) == 0) {
            c.opus = true;
            c.kbps = std::atoi(a.c_str() + 5);
            size_t k = a.find(':', 5);
            if (k != std::string::npos) c.hint = std::atoi(a.c_str() + k + 1);
        } else {
            std::fprintf(stderr, "audio-eval: unknown setting %s (vorbis, opus:KBPS[:HINT])\n", a.c_str());
            return 2;
        }
        configs.push_back(c);
    }
    if (configs.empty()) configs = {{"vorbis"}, {"opus", true, 0, 0}};
    struct File {
        fs::path path;
        std::string logical;
    };
    std::vector<File> files;
    for (auto it = fs::recursive_directory_iterator(game); it != fs::recursive_directory_iterator(); ++it) {
        if (!it->is_regular_file()) continue;
        std::string e = it->path().extension().string();
        for (char& ch : e) ch = (char)std::tolower((unsigned char)ch);
        if (e == ".wav" && it->file_size() > 0) files.push_back({it->path(), fs::relative(it->path(), game).generic_string()});
    }
    std::sort(files.begin(), files.end(), [](const File& a, const File& b) { return a.logical < b.logical; });
    std::vector<File> picked;
    for (size_t i = 0; i < files.size(); i++)
        if (every <= 1 || i % (size_t)every == 0) picked.push_back(files[i]);

    struct Acc {
        std::vector<double> nsim;
        double lsd = 0, snr = 0, seconds = 0;
        uint64_t bytes = 0, wavBytes = 0;
        size_t files = 0, lagOff = 0, lengthOff = 0;
    };
    std::map<std::pair<int, std::string>, Acc> acc;
    std::mutex mu;
    std::atomic<size_t> next{0};
    auto work = [&] {
        for (size_t i; (i = next++) < picked.size();) {
            std::string wav = slurp(picked[i].path);
            WavPcm ref;
            if (!readWav(wav, ref)) continue;
            SoundClass cls = soundClass(picked[i].logical, ref.rate);
            for (auto& c : configs) {
                std::string coded;
                OpusChoice ch = opusChoice(cls);
                int kbps = c.kbps ? c.kbps : ch.kbps, hint = c.kbps ? c.hint : ch.hint;
                bool ok = c.opus ? wavToOpus(wav, kbps, hint, coded) : wavToOgg(wav, coded);
                WavPcm deg;
                if (!ok || !decodeCoded(coded, deg)) {
                    std::lock_guard<std::mutex> lk(mu);
                    std::fprintf(stderr, "audio-eval: %s: %s failed\n", picked[i].logical.c_str(), c.name.c_str());
                    continue;
                }
                bool sameLength = deg.frames() == ref.frames() && deg.rate == ref.rate;
                if (deg.channels != ref.channels && deg.channels == 1) {
                    // mono from identical stereo: compare against one channel
                    WavPcm one = ref;
                    one.channels = 1;
                    one.samples.resize(ref.frames());
                    for (size_t k = 0; k < one.samples.size(); k++) one.samples[k] = ref.samples[2 * k];
                    ref = one;
                }
                Score s = sameLength ? compare(ref, deg) : Score{0, 99, 0, 99};
                std::lock_guard<std::mutex> lk(mu);
                Acc& a = acc[{(int)cls, c.name}];
                a.files++;
                a.nsim.push_back(s.nsim);
                a.lsd += s.lsd;
                a.snr += s.snr;
                a.seconds += (double)ref.frames() / ref.rate;
                a.bytes += coded.size();
                a.wavBytes += wav.size();
                if (s.lag) a.lagOff++;
                if (!sameLength) a.lengthOff++;
            }
        }
    };
    std::vector<std::thread> pool;
    for (int i = 0; i < std::max(1, jobs); i++) pool.emplace_back(work);
    for (auto& t : pool) t.join();
    static const char* const names[] = {"speech", "sfx", "music"};
    std::printf("%-7s %-14s %5s %8s %8s %8s %7s %6s %6s %9s %5s %5s\n", "class", "setting", "files", "nsim", "nsim p5",
                "nsim min", "lsd dB", "snr", "kbps", "MB", "lag", "len");
    for (auto& [k, a] : acc) {
        std::sort(a.nsim.begin(), a.nsim.end());
        double mean = 0;
        for (double v : a.nsim) mean += v;
        mean /= (double)std::max<size_t>(1, a.nsim.size());
        double p5 = a.nsim[a.nsim.size() / 20];
        std::printf("%-7s %-14s %5zu %8.4f %8.4f %8.4f %7.2f %6.1f %6.1f %9.2f %5zu %5zu\n", names[k.first],
                    k.second.c_str(), a.files, mean, p5, a.nsim.front(), a.lsd / (double)a.files,
                    a.snr / (double)a.files, (double)a.bytes * 8 / a.seconds / 1000, (double)a.bytes / 1e6, a.lagOff,
                    a.lengthOff);
    }
    return 0;
}
