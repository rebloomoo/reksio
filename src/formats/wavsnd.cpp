// wav.snd (wavsnd.h); the wav's header as setup.exe writes it: a fact chunk of 0 between fmt and data
#include "formats/wavsnd.h"

#include "setupvorbis.h"

#include <cstdlib>
#include <cstring>
#include <set>

namespace bloomoo::formats {

namespace {
uint32_t le32(const uint8_t* p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
std::string lower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
    return s;
}
}  // namespace

bool wavSndEntries(uint64_t size, const std::function<bool(uint64_t, void*, size_t)>& read, std::vector<WavSndEntry>& out) {
    out.clear();
    std::set<std::string> names;
    for (uint64_t i = 0; i < size;) {
        uint8_t h[12];
        if (i + 12 > size || !read(i, h, 12)) return false;
        const uint64_t n = le32(h + 4), len = le32(h + 8), at = i + 12 + len;
        if (!len || len > 4096 || at > size || n > size - at) return false;
        std::string name((size_t)len, '\0');
        if (!read(i + 12, name.data(), name.size())) return false;
        name.resize(std::strlen(name.c_str()));
        if (!names.insert(lower(name)).second) return false;
        out.push_back({name, at, n});
        i = at + n;
    }
    return !out.empty();
}

bool wavOfVorbis(const void* data, size_t size, std::string& out) {
    short* pcm = nullptr;
    long samples = 0, rate = 0;
    int channels = 0;
    if (!setupvorbis_decode(data, size, &pcm, &samples, &channels, &rate)) return false;
    out.clear();
    if (samples) {
        auto put = [&](uint32_t v, int n) {
            for (int i = 0; i < n; i++) out += (char)(v >> (8 * i));
        };
        const uint32_t bytes = (uint32_t)samples * 2;
        out += "RIFF";
        put(bytes + 48, 4);
        out += "WAVEfmt ";
        put(16, 4), put(1, 2), put((uint32_t)channels, 2), put((uint32_t)rate, 4);
        put((uint32_t)rate * (uint32_t)channels * 2, 4), put((uint32_t)channels * 2, 2), put(16, 2);
        out += "fact";
        put(4, 4), put(0, 4);
        out += "data";
        put(bytes, 4);
        out.append((const char*)pcm, bytes);
    }
    std::free(pcm);
    return true;
}

}  // namespace bloomoo::formats
