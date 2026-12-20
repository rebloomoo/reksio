#include "setupvorbis.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <vorbis/vorbisfile.h>

struct mem {
    const char* data;
    size_t size, at;
};
static size_t mem_read(void* to, size_t size, size_t n, void* h) {
    struct mem* m = h;
    size_t want = size * n, left = m->size - m->at;
    if (want > left) want = left;
    memcpy(to, m->data + m->at, want);
    m->at += want;
    return size ? want / size : 0;
}
static int mem_seek(void* h, ogg_int64_t off, int whence) {
    struct mem* m = h;
    ogg_int64_t p = off + (whence == SEEK_SET ? 0 : whence == SEEK_CUR ? (ogg_int64_t)m->at : (ogg_int64_t)m->size);
    if (p < 0 || p > (ogg_int64_t)m->size) return -1;
    m->at = (size_t)p;
    return 0;
}
static long mem_tell(void* h) { return (long)((struct mem*)h)->at; }
static int mem_close(void* h) { return 0; }  // 1.0 calls it unchecked

int setupvorbis_decode(const void* data, size_t size, short** pcm, long* samples, int* channels, long* rate) {
    struct mem m = {data, size, 0};
    ov_callbacks cb = {mem_read, mem_seek, mem_close, mem_tell};
    OggVorbis_File vf;
    size_t cap = 1 << 16, have = 0;
    short* out;
    int section = 0;
    if (ov_open_callbacks(&m, &vf, NULL, 0, cb) != 0) return 0;
    *channels = ov_info(&vf, -1)->channels;
    *rate = ov_info(&vf, -1)->rate;
    out = malloc(cap);
    // the installer's loop: a 4096 byte buffer, little endian, 16 bit, signed
    for (;;) {
        long n;
        if (have + 4096 > cap) out = realloc(out, cap *= 2);
        n = ov_read(&vf, (char*)out + have, 4096, 0, 2, 1, &section);
        if (n == 0) break;
        if (n > 0) have += (size_t)n;
    }
    ov_clear(&vf);
    *pcm = out;
    *samples = (long)(have / 2);
    return 1;
}
