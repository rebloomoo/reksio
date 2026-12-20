#include "tools/assetpack/ogg.h"

#include "audio/opusdec.h"

#include <opus.h>
#include <vorbis/vorbisenc.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <vector>

static uint32_t rd32(const std::string& s, size_t o) {
    return (uint8_t)s[o] | (uint8_t)s[o + 1] << 8 | (uint8_t)s[o + 2] << 16 | (uint32_t)(uint8_t)s[o + 3] << 24;
}
static uint16_t rd16(const std::string& s, size_t o) { return (uint16_t)((uint8_t)s[o] | (uint8_t)s[o + 1] << 8); }

bool readWav(const std::string& wav, WavPcm& out) {
    out = WavPcm();
    if (wav.size() < 12 || wav.compare(0, 4, "RIFF") || wav.compare(8, 4, "WAVE")) return false;
    int fmt = 0;
    size_t dataOff = 0, dataLen = 0;
    for (size_t i = 12; i + 8 <= wav.size();) {
        uint32_t sz = rd32(wav, i + 4);
        if (!wav.compare(i, 4, "fmt ") && i + 24 <= wav.size()) {
            fmt = rd16(wav, i + 8);
            out.channels = rd16(wav, i + 10);
            out.rate = (int)rd32(wav, i + 12);
            out.bits = rd16(wav, i + 22);
        } else if (!wav.compare(i, 4, "data")) {
            dataOff = i + 8;
            dataLen = std::min<size_t>(sz, wav.size() - dataOff);
            break;
        }
        i += 8 + sz + (sz & 1);
    }
    if (fmt != 1 || out.channels < 1 || out.channels > 2 || out.rate <= 0 || (out.bits != 8 && out.bits != 16) ||
        !dataOff)
        return false;
    size_t frameBytes = (size_t)out.channels * out.bits / 8;
    size_t n = dataLen / frameBytes * out.channels;
    const uint8_t* s = (const uint8_t*)wav.data() + dataOff;
    out.samples.resize(n);
    for (size_t k = 0; k < n; k++)
        out.samples[k] = out.bits == 16 ? (int16_t)(s[2 * k] | s[2 * k + 1] << 8) : (int16_t)((s[k] - 128) << 8);
    return true;
}

bool wavToOgg(const std::string& wav, std::string& out) {
    out.clear();
    if (wav.empty()) return true;  // the game ships a few zero byte placeholders
    WavPcm w;
    if (!readWav(wav, w)) return false;
    int channels = w.channels;
    size_t frames = w.frames();

    vorbis_info vi;
    vorbis_info_init(&vi);
    if (vorbis_encode_init_vbr(&vi, channels, w.rate, 0.5f)) {
        vorbis_info_clear(&vi);
        return false;
    }
    vorbis_comment vc;
    vorbis_comment_init(&vc);
    vorbis_dsp_state vd;
    vorbis_block vb;
    vorbis_analysis_init(&vd, &vi);
    vorbis_block_init(&vd, &vb);
    ogg_stream_state os;
    ogg_stream_init(&os, 1);  // fixed serial keeps the output reproducible
    ogg_page og;
    ogg_packet op;
    auto put = [&](const ogg_page& p) {
        out.append((const char*)p.header, p.header_len);
        out.append((const char*)p.body, p.body_len);
    };
    ogg_packet h0, h1, h2;
    vorbis_analysis_headerout(&vd, &vc, &h0, &h1, &h2);
    ogg_stream_packetin(&os, &h0);
    ogg_stream_packetin(&os, &h1);
    ogg_stream_packetin(&os, &h2);
    while (ogg_stream_flush(&os, &og)) put(og);

    size_t pos = 0;
    const size_t chunk = 4096;
    bool eos = false;
    while (!eos) {
        size_t n = std::min(chunk, frames - pos);
        if (n == 0) {
            vorbis_analysis_wrote(&vd, 0);
        } else {
            float** buf = vorbis_analysis_buffer(&vd, (int)n);
            for (size_t f = 0; f < n; f++)
                for (int c = 0; c < channels; c++) buf[c][f] = w.samples[(pos + f) * channels + c] / 32768.f;
            vorbis_analysis_wrote(&vd, (int)n);
            pos += n;
        }
        while (vorbis_analysis_blockout(&vd, &vb) == 1) {
            vorbis_analysis(&vb, nullptr);
            vorbis_bitrate_addblock(&vb);
            while (vorbis_bitrate_flushpacket(&vd, &op)) {
                ogg_stream_packetin(&os, &op);
                while (ogg_stream_pageout(&os, &og)) {
                    put(og);
                    if (ogg_page_eos(&og)) eos = true;
                }
            }
        }
        if (n == 0) {
            while (ogg_stream_flush(&os, &og)) put(og);
            eos = true;
        }
    }
    ogg_stream_clear(&os);
    vorbis_block_clear(&vb);
    vorbis_dsp_clear(&vd);
    vorbis_comment_clear(&vc);
    vorbis_info_clear(&vi);
    return true;
}

std::string opusMark(int kbps, int hint) {
    return "BLOOMOO_ENC=" + std::to_string(kOpusVersion) + "/" + std::to_string(kbps) + "/" + std::to_string(hint);
}

static void put32(std::string& s, uint32_t v) {
    for (int i = 0; i < 4; i++) s += (char)(v >> (8 * i));
}

bool wavToOpus(const std::string& wav, int kbps, int hint, std::string& out, OpusInfo* info) {
    out.clear();
    if (wav.empty()) return true;
    WavPcm w;
    if (!readWav(wav, w)) return false;
    int orate = bloomoo::audio::opusCodedRate(w.rate);
    if (!orate) return false;
    // a stereo file whose channels are the same samples is coded as the mono it is
    if (w.channels == 2) {
        bool same = true;
        for (size_t i = 0; i + 1 < w.samples.size() && same; i += 2) same = w.samples[i] == w.samples[i + 1];
        if (same) {
            for (size_t i = 0; i < w.samples.size() / 2; i++) w.samples[i] = w.samples[2 * i];
            w.samples.resize(w.samples.size() / 2);
            w.channels = 1;
            if (info) info->monoFromStereo = true;
        }
    }
    if (info) info->channels = w.channels;
    const int ch = w.channels;
    const size_t frames = w.frames();
    // granules count 48 kHz samples whatever the coded rate
    const int64_t g = 48000 / orate;

    int err = 0;
    OpusEncoder* enc = opus_encoder_create(orate, ch, OPUS_APPLICATION_AUDIO, &err);
    if (!enc || err != OPUS_OK) return false;
    opus_encoder_ctl(enc, OPUS_SET_BITRATE(kbps * 1000));
    opus_encoder_ctl(enc, OPUS_SET_VBR(1));
    opus_encoder_ctl(enc, OPUS_SET_VBR_CONSTRAINT(0));
    opus_encoder_ctl(enc, OPUS_SET_COMPLEXITY(10));
    opus_encoder_ctl(enc, OPUS_SET_SIGNAL(hint == 1 ? OPUS_SIGNAL_VOICE : hint == 2 ? OPUS_SIGNAL_MUSIC : OPUS_AUTO));
    opus_int32 lookahead = 0;
    opus_encoder_ctl(enc, OPUS_GET_LOOKAHEAD(&lookahead));

    ogg_stream_state os;
    ogg_stream_init(&os, 0x6f707573);  // fixed serial keeps the output reproducible
    ogg_page og;
    auto put = [&](const ogg_page& p) {
        out.append((const char*)p.header, p.header_len);
        out.append((const char*)p.body, p.body_len);
    };
    auto packet = [&](const std::string& d, int64_t gran, bool bos, bool eos, int64_t no) {
        ogg_packet op{};
        op.packet = (unsigned char*)d.data();
        op.bytes = (long)d.size();
        op.b_o_s = bos;
        op.e_o_s = eos;
        op.granulepos = gran;
        op.packetno = no;
        ogg_stream_packetin(&os, &op);
    };
    // rfc 7845: OpusHead (the input rate is the wav's own, which the engine plays it at),
    // OpusTags, each on a page of its own
    std::string headPkt = "OpusHead";
    headPkt += (char)1;
    headPkt += (char)ch;
    uint16_t preskip = (uint16_t)(lookahead * g);
    headPkt += (char)(preskip & 0xff);
    headPkt += (char)(preskip >> 8);
    put32(headPkt, (uint32_t)w.rate);
    headPkt += std::string(3, '\0');  // gain 0, mapping family 0
    packet(headPkt, 0, true, false, 0);
    while (ogg_stream_flush(&os, &og)) put(og);
    std::string vendor = opus_get_version_string();
    std::string tags = "OpusTags";
    put32(tags, (uint32_t)vendor.size());
    tags += vendor;
    std::vector<std::string> comments = {"BLOOMOO_RATE=" + std::to_string(w.rate), opusMark(kbps, hint)};
    put32(tags, (uint32_t)comments.size());
    for (auto& c : comments) {
        put32(tags, (uint32_t)c.size());
        tags += c;
    }
    packet(tags, 0, false, false, 1);
    while (ogg_stream_flush(&os, &og)) put(og);

    // the coder's delay comes first, so lookahead samples more go in (silence), and the last
    // frame is filled up with silence; the final granule says where the sound really ends
    const int fs = orate / 50;  // 20 ms
    const int64_t want = (int64_t)frames + lookahead;
    const int64_t end = (int64_t)preskip + (int64_t)frames * g;
    std::vector<int16_t> pcm((size_t)fs * ch);
    std::vector<unsigned char> buf(4000);
    int64_t fed = 0, no = 2;
    bool ok = true;
    while (fed < want) {
        for (int i = 0; i < fs; i++) {
            int64_t f = fed + i;
            for (int c = 0; c < ch; c++)
                pcm[(size_t)i * ch + c] = f < (int64_t)frames ? w.samples[(size_t)f * ch + c] : 0;
        }
        opus_int32 n = opus_encode(enc, pcm.data(), fs, buf.data(), (opus_int32)buf.size());
        if (n < 0) {
            ok = false;
            break;
        }
        fed += fs;
        bool last = fed >= want;
        packet(std::string((const char*)buf.data(), (size_t)n), last ? end : std::min(fed * g, end), false, last,
               no++);
        while (ogg_stream_pageout(&os, &og)) put(og);
    }
    while (ogg_stream_flush(&os, &og)) put(og);
    ogg_stream_clear(&os);
    opus_encoder_destroy(enc);
    if (!ok) out.clear();
    return ok;
}

SoundClass soundClass(const std::string& logical, int rate) {
    std::string l = logical;
    for (char& c : l) c = (char)std::tolower((unsigned char)c);
    size_t slash = l.rfind('/');
    std::string name = slash == std::string::npos ? l : l.substr(slash + 1);
    if (slash == std::string::npos || rate > 22050) return SoundClass::Music;
    if (name.rfind("sfx", 0) == 0 || l.find("/sfx/") != std::string::npos) return SoundClass::Sfx;
    return SoundClass::Speech;
}

// the lowest bitrates that score at least what vorbis q0.5 did on every wav of its class
// (assetpack --audio-eval: mean and 5th percentile nsim, log spectral distance). the music hint
// throughout: it keeps the codec in celt, which scores well above silk / hybrid at these rates
// (and has no phase shift). music needs 56 kbps for that, about the size its vorbis had
OpusChoice opusChoice(SoundClass c) {
    switch (c) {
    case SoundClass::Speech: return {40, 2};
    case SoundClass::Sfx: return {40, 2};
    case SoundClass::Music: return {56, 2};
    }
    return {56, 2};
}
