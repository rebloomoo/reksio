// how RiKN's setup.exe decodes wavs/wav.snd: libvorbis 1.0 (vendor "Xiph.Org libVorbis I 20020717"),
// see x87.patch, and vorbisfile's ov_read.
#pragma once
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// one ogg vorbis file to malloc'ed 16 bit samples, interleaved, what the installer's wav holds.
// *samples counts all channels. 0 when the data is no vorbis stream
int setupvorbis_decode(const void* data, size_t size, short** pcm, long* samples, int* channels, long* rate);

#ifdef __cplusplus
}
#endif
