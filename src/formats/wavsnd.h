// rikn's wavs/wav.snd, what its setup.exe unpacks into wavs/*.wav: entries of u32 0, u32 size, u32 name length,
// the name (nul padded), an ogg vorbis file of that size. the installer decodes each with libvorbis 1.0
// (tools/setupvorbis, x87.patch) and writes a pcm wav; wavOf makes that same file byte for byte
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace bloomoo::formats {

struct WavSndEntry {
    std::string name;  // as stored ("intro.wav")
    uint64_t at = 0, size = 0;  // the vorbis file in the archive
};

// the entries of an archive of `size` bytes read through `read`; false when it is no wav.snd
bool wavSndEntries(uint64_t size, const std::function<bool(uint64_t, void*, size_t)>& read, std::vector<WavSndEntry>& out);
// an entry's vorbis file as the installer's wav (a stream without samples gives an empty file); false when it
// does not decode
bool wavOfVorbis(const void* data, size_t size, std::string& out);

}  // namespace bloomoo::formats
