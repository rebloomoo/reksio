#pragma once
// assetpack's packed copies of img and ann files: the original layout byte for byte with the
// pixel payloads swapped for lossless webp (the originals are lzo, rle or plain). the loaders
// take either; what they give is the same down to the last bit (tests/test_webpframes.cpp).
//   img: "BWI1", u32 packer version, u32 original file size, the original 0x28 byte header,
//        u8 frame flags, a lossless webp still (nothing when the frame has no pixels)
//   ann: "BWA2", u32 packer version, u32 original file size, u32 n, the original file up to its
//        first pixel byte (n bytes: header, events, frame headers), u32 frame count, per frame
//        a flags byte and, when it has pixels, how it is kept:
//          key:   u8 0, the frame is one ANMF of its own size
//          same:  u8 1, u16 base: the pixels of an earlier frame, as they are
//          delta: u8 2, u16 base, i16 dx, i16 dy, u8 n, n x (u16 x, y, w, h): the earlier
//                 frame's pixels moved so that the frame's (u, v) is the base's (u+dx, v+dy)
//                 (rgb 0, alpha 0 off the base, alpha 0xff where the base has none), then n
//                 patches over them, each one ANMF of its own size put at x, y. x's top bit
//                 set: the patch holds the difference to what is under it, added channel by
//                 channel (r5 g6 b5 a8, each wrapping)
//        then an animated webp with those ANMFs in order, each at 0,0, no blend, no dispose.
//   BWA3: BWA2 with u32 m and m bytes of rle notes after the meta (kWebpAnnMagicV3), part of the copy's own bytes
//        frames are decoded one by one from their own bitstreams, never through the canvas
// pixels go to webp as rgba8 with the 565 bits on top and zero low bits (r5 -> r5<<3), read
// back from the top bits; frames without alpha go as rgbx
#include "formats/image.h"

#include <cstdint>
#include <optional>
#include <string>

namespace bloomoo::formats {

constexpr const char* kWebpImgMagic = "BWI1";
constexpr const char* kWebpAnnMagic = "BWA2";
// BWA2 with notes for frames kept rle packed whose alpha stream the coder does not give as it is (formats/ann.h
// annRleAlpha): u32 n, n bytes of them right after the meta. only for a game that reads those streams
// (GameProfile::annRleAlpha: risp, riu), and only when a frame needs one
constexpr const char* kWebpAnnMagicV3 = "BWA3";
// the first ann layout: all the flags bytes, then every frame with pixels as one ANMF. still read
constexpr const char* kWebpAnnMagicV1 = "BWA1";
constexpr size_t kWebpImgHead = 4 + 4 + 4 + 0x28 + 1;

enum : uint8_t {
    kWebpFrameAlpha = 1,   // the decoded frame has an alpha plane
    kWebpFramePixels = 2,  // w*h > 0, the frame has a webp bitstream
    kWebpFrameRleNoAlpha = 4,  // rle without alpha: strict mode crashes like the dll
};

// how an ann frame with pixels is kept
enum : uint8_t { kWebpKey = 0, kWebpSame = 1, kWebpDelta = 2 };
constexpr size_t kWebpMaxPatches = 8;

bool isWebpImg(const std::string& data);
bool isWebpAnn(const std::string& data);

// a webp copy whose pixels another game's copy holds: the frames decode the same, some field of
// the file does not (an ann's header, author or length, an img's compression).
//   "BWS1", u32 n, the copy's own bytes up to its pixels (n bytes: an img's magic to its flags
//   byte, an ann's magic to the end of its meta), u32 m, the logical name (m bytes) the game's
//   index gives the other copy under. the other copy's bytes from its own pixel start follow the
//   own bytes, and that is the copy again
constexpr const char* kWebpSharedMagic = "BWS1";
bool isWebpShared(const std::string& data);
// where a webp img or ann copy's pixels start (0: not one)
size_t webpPixelStart(const std::string& data);
// the stub for `copy` with its pixels in the file the index names `ref`
std::string webpSharedStub(const std::string& copy, const std::string& ref);
// the name of the file a stub's pixels lie in ("" when it is no stub)
std::string webpSharedRef(const std::string& stub);
// the copy again from its stub and the other copy; nullopt when either does not fit
std::optional<std::string> webpJoinShared(const std::string& stub, const std::string& other);

uint32_t rd32le(const uint8_t* p);

// a frame's webp bitstream (a still, or one ANMF's payload) into w*h rgb565 and alpha
bool decodeWebpFrame(const uint8_t* data, size_t size, int w, int h, bool alpha, Bitmap& out);

// a patch's difference on a pixel, r g b each wrapping in its own bits
inline uint16_t webpAdd565(uint16_t a, uint16_t d) {
    return (uint16_t)((((a & 0xf800) + (d & 0xf800)) & 0xf800) | (((a & 0x7e0) + (d & 0x7e0)) & 0x7e0) |
                      (((a & 0x1f) + (d & 0x1f)) & 0x1f));
}
inline uint16_t webpSub565(uint16_t a, uint16_t b) {
    return (uint16_t)((((a & 0xf800) - (b & 0xf800)) & 0xf800) | (((a & 0x7e0) - (b & 0x7e0)) & 0x7e0) |
                      (((a & 0x1f) - (b & 0x1f)) & 0x1f));
}

// what a delta frame starts from before its patches: `base` moved by (dx, dy) into w*h
void webpDeltaStart(const Bitmap& base, int dx, int dy, int w, int h, bool alpha, Bitmap& out);
// a kWebpSame or kWebpDelta frame from its base's pixels
bool decodeWebpDelta(const PackedPixels& p, const Bitmap& base, Bitmap& out);

}
