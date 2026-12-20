#include "audio/pcm.h"

#include "audio/opusdec.h"
#include "platform/jobs.h"

#include <vorbis/vorbisfile.h>

#include <cstring>

namespace bloomoo::audio {

uint32_t Pcm::durationMs(int playRate) const {
    int r = playRate > 0 ? playRate : rate;
    if (r <= 0) return 0;
    return (uint32_t)((uint64_t)frames() * 1000 / (uint64_t)r);
}

namespace {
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

uint32_t rd32(const std::string& s, size_t o) {
    return (uint8_t)s[o] | (uint8_t)s[o + 1] << 8 | (uint8_t)s[o + 2] << 16 | (uint32_t)(uint8_t)s[o + 3] << 24;
}
uint16_t rd16(const std::string& s, size_t o) { return (uint16_t)((uint8_t)s[o] | (uint8_t)s[o + 1] << 8); }

std::shared_ptr<Pcm> decodeWav(const std::string& w) {
    auto p = std::make_shared<Pcm>();
    int bits = 16;
    for (size_t i = 12; i + 8 <= w.size();) {
        uint32_t sz = rd32(w, i + 4);
        if (!w.compare(i, 4, "fmt ") && i + 24 <= w.size()) {
            p->channels = rd16(w, i + 10);
            p->rate = (int)rd32(w, i + 12);
            bits = rd16(w, i + 22);
        } else if (!w.compare(i, 4, "data")) {
            size_t off = i + 8, len = std::min<size_t>(sz, w.size() - off);
            if (bits == 16) {
                p->samples.resize(len / 2);
                std::memcpy(p->samples.data(), w.data() + off, p->samples.size() * 2);
            } else {
                for (size_t k = 0; k < len; k++) p->samples.push_back((int16_t)(((uint8_t)w[off + k] - 128) << 8));
            }
            break;
        }
        i += 8 + sz + (sz & 1);
    }
    return p;
}

// an open vorbis stream over the file bytes, moved between the caller and a worker
struct VorbisJob {
    std::shared_ptr<const std::string> data;
    MemFile mf;
    OggVorbis_File vf;
    size_t at = 0;  // samples written
    explicit VorbisJob(std::shared_ptr<const std::string> d) : data(std::move(d)), mf{data.get()} {}
    ~VorbisJob() { ov_clear(&vf); }
    // the next samples into `to` (room for `max`), 0 at the end
    size_t read(int16_t* to, size_t max) {
        char buf[16384];
        int section = 0;
        long n = ov_read(&vf, buf, (int)std::min(sizeof buf, max * 2), 0, 2, 1, &section);
        if (n <= 0) return 0;
        std::memcpy(to, buf, (size_t)n / 2 * 2);
        return (size_t)n / 2;
    }
};

// the same for opus
struct OpusJob {
    OpusStream s;
    size_t at = 0;
    explicit OpusJob(std::shared_ptr<const std::string> d) : s(std::move(d)) {}
    // 1024 frames at a time: a slow phone decodes them in a few ms, so a yield comes on time
    size_t read(int16_t* to, size_t max) { return s.read(to, std::min<size_t>(max / s.channels(), 1024)) * s.channels(); }
};

// decodes until `until` samples are in, publishing progress for the mixer; false at the end
template <class J>
bool decodeSome(Pcm& p, J& j, size_t until) {
    size_t cap = p.samples.size();
    while (j.at < until && j.at < cap) {
        size_t cnt = j.read(&p.samples[j.at], cap - j.at);
        if (cnt == 0) break;
        j.at += cnt;
        p.ready.store(j.at / (size_t)p.channels, std::memory_order_release);
        platform::maybeYield();
    }
    bool more = j.at < cap && j.at >= until;
    if (!more) p.ready.store(SIZE_MAX, std::memory_order_release);
    return more;
}

// the first second and a half right here: music starts from it, effects are mostly shorter.
// the rest a second of sound per job, so other jobs (and the web's frame slices) interleave
template <class J>
void decodeAll(std::shared_ptr<Pcm> p, std::shared_ptr<J> j) {
    p->samples.assign(p->total * p->channels, 0);
    p->ready.store(0, std::memory_order_release);
    size_t head = (size_t)p->rate * 3 / 2 * (size_t)p->channels;
    if (!decodeSome(*p, *j, head)) return;
    struct Rest {
        static void run(std::shared_ptr<Pcm> p, std::shared_ptr<J> j) {
#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
            // on the main loop's slice of a frame: a phone decodes a second of sound in tens of ms
            size_t until = j->at + (size_t)p->rate / 16 * (size_t)p->channels;
#else
            size_t until = j->at + (size_t)p->rate * (size_t)p->channels;
#endif
            if (decodeSome(*p, *j, until)) platform::runSoundInBackground([p, j] { run(p, j); });
        }
    };
    platform::runSoundInBackground([p, j] { Rest::run(p, j); });
}

}

std::shared_ptr<Pcm> decodeSound(std::string data) {
    if (data.size() >= 12 && !data.compare(0, 4, "RIFF")) {
        auto p = decodeWav(data);
        p->loads = !data.compare(8, 4, "WAVE");
        return p;
    }
    auto p = std::make_shared<Pcm>();
    // CSound4::load 0x100edca0 reads 12 bytes and wants RIFF / WAVE; a shorter file leaves its
    // stack buffer as it was and makes no buffer
    if (data.size() < 12 || data.compare(0, 4, "OggS")) p->loads = false;
    if (data.empty()) return p;
    auto bytes = std::make_shared<const std::string>(std::move(data));
    if (isOggOpus(*bytes)) {
        auto j = std::make_shared<OpusJob>(bytes);
        if (!j->s.ok()) return p;
        p->rate = j->s.rate();
        p->channels = j->s.channels();
        if (j->s.frames() == 0) return p;
        p->total = j->s.frames();
        decodeAll(p, j);
        return p;
    }
    // vorbis: what the packer made before opus
    auto j = std::make_shared<VorbisJob>(bytes);
    ov_callbacks cb{memRead, memSeek, nullptr, memTell};
    if (ov_open_callbacks(&j->mf, &j->vf, nullptr, 0, cb) != 0) {
        std::memset(&j->vf, 0, sizeof j->vf);  // ov_clear on a zeroed file is a no-op
        return p;
    }
    vorbis_info* vi = ov_info(&j->vf, -1);
    p->rate = (int)vi->rate;
    p->channels = vi->channels;
    ogg_int64_t total = ov_pcm_total(&j->vf, -1);
    if (total <= 0 || p->channels <= 0) return p;
    p->total = (size_t)total;
    decodeAll(p, j);
    return p;
}

}
