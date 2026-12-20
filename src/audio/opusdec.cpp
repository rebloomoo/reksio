#include "audio/opusdec.h"

#include <opus.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace bloomoo::audio {

namespace {
uint32_t le32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
uint64_t le64(const uint8_t* p) { return le32(p) | (uint64_t)le32(p + 4) << 32; }
// a whole page header (and its segment table) at `at`
bool pageAt(const std::string& d, size_t at) {
    return at + 27 <= d.size() && !d.compare(at, 4, "OggS") && d[at + 4] == 0 &&
           at + 27 + (uint8_t)d[at + 26] <= d.size();
}
}

bool isOggOpus(const std::string& d) { return d.size() >= 36 && !d.compare(0, 4, "OggS") && !d.compare(28, 8, "OpusHead"); }

OpusStream::OpusStream(std::shared_ptr<const std::string> data) : data_(std::move(data)) {
    const std::string& d = *data_;
    const uint8_t* p;
    size_t n;
    if (!isOggOpus(d) || !nextPacket(p, n) || n < 19 || std::memcmp(p, "OpusHead", 8) || (p[8] >> 4) != 0) return;
    int ch = p[9];
    uint32_t preskip = p[10] | p[11] << 8;
    int16_t gain = (int16_t)(p[16] | p[17] << 8);
    if (p[18] != 0 || ch < 1 || ch > 2) return;  // only the plain mono / stereo mapping
    if (!nextPacket(p, n) || n < 16 || std::memcmp(p, "OpusTags", 8)) return;
    int tagRate = 0;
    {
        size_t at = 8, vlen = le32(p + 8);
        at += 4 + vlen;
        uint32_t count = at + 4 <= n ? le32(p + at) : 0;
        at += 4;
        for (uint32_t i = 0; i < count && at + 4 <= n; i++) {
            size_t len = le32(p + at);
            at += 4;
            if (len > n - at) break;
            std::string c((const char*)p + at, len);
            if (c.rfind("BLOOMOO_RATE=", 0) == 0) tagRate = std::atoi(c.c_str() + 13);
            at += len;
        }
    }
    rate_ = 48000;
    if (int r = opusCodedRate(tagRate)) {
        rate_ = tagRate;
        decodeRate_ = r;
    }
    const uint64_t factor = (uint64_t)(48000 / decodeRate_);
    // the length: the last page that ends a packet
    uint64_t gran = 0;
    for (size_t at = d.size() >= 27 ? d.size() - 27 : 0;; at--) {
        if (pageAt(d, at) && !d.compare(at + 14, 4, d, 14, 4)) {
            uint64_t g = le64((const uint8_t*)d.data() + at + 6);
            if (g != ~0ull) {
                gran = g;
                break;
            }
        }
        if (at == 0) break;
    }
    frames_ = gran > preskip ? (size_t)((gran - preskip) / factor) : 0;
    skip_ = preskip / factor;
    int err = 0;
    dec_ = opus_decoder_create(decodeRate_, ch, &err);
    if (err != OPUS_OK) {
        if (dec_) opus_decoder_destroy(dec_);
        dec_ = nullptr;
        return;
    }
    if (gain) opus_decoder_ctl(dec_, OPUS_SET_GAIN(gain));
    channels_ = ch;
    buf_.resize((size_t)decodeRate_ * 120 / 1000 * ch);  // the longest packet, 120 ms
}

OpusStream::~OpusStream() {
    if (dec_) opus_decoder_destroy(dec_);
}

bool OpusStream::nextPacket(const uint8_t*& out, size_t& n) {
    const std::string& d = *data_;
    pkt_.clear();
    for (;;) {
        if (segAt_ == segCount_) {
            if (!pageAt(d, pos_)) return false;
            pageAt_ = pos_;
            segCount_ = (uint8_t)d[pos_ + 26];
            segAt_ = 0;
            bodyAt_ = pos_ + 27 + segCount_;
            size_t body = 0;
            for (size_t i = 0; i < segCount_; i++) body += (uint8_t)d[pos_ + 27 + i];
            if (bodyAt_ + body > d.size()) return false;
            pos_ = bodyAt_ + body;
            continue;
        }
        size_t len = (uint8_t)d[pageAt_ + 27 + segAt_++];
        pkt_.insert(pkt_.end(), d.begin() + (ptrdiff_t)bodyAt_, d.begin() + (ptrdiff_t)(bodyAt_ + len));
        bodyAt_ += len;
        if (len < 255) {
            out = pkt_.data();
            n = pkt_.size();
            return true;
        }
    }
}

size_t OpusStream::read(int16_t* out, size_t max) {
    size_t got = 0;
    while (dec_ && got < max && given_ < frames_) {
        if (bufAt_ < bufLen_) {
            size_t k = std::min({bufLen_ - bufAt_, max - got, frames_ - given_});
            std::memcpy(out + got * channels_, buf_.data() + bufAt_ * channels_, k * channels_ * sizeof(int16_t));
            bufAt_ += k;
            got += k;
            given_ += k;
            continue;
        }
        const uint8_t* p;
        size_t n;
        if (!nextPacket(p, n)) break;
        int f = opus_decode(dec_, p, (opus_int32)n, buf_.data(), (int)(buf_.size() / channels_), 0);
        if (f < 0) break;
        bufAt_ = 0;
        bufLen_ = (size_t)f;
        size_t s = std::min(skip_, bufLen_);
        bufAt_ += s;
        skip_ -= s;
    }
    return got;
}

}
