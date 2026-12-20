#pragma once
// the pixels of a save state that are no file's any more (PIXL): a picture a script drew onto,
// a frame a filter changed, a backup a filter keeps. an object names such a buffer by an id; two objects that hold
// the same buffer (LINK, a clone's frames, a filter's record) name the same id and get the same buffer back.
//
// PIXL, version 1:
//   u32 n, then n contents: u8 kind
//     0  bytes        u32 length + the bytes
//     1  a bitmap     i32 w, i32 h, u32 count + the pixels (u16 each), u32 count + the alpha bytes
//     2  a copy of a picture file's pixels        FileRef
//     3  a copy of an animation file's frame      FileRef, i32 the animo's compression before the load, i32 image
//     4  a change of a picture its owner makes    u32 length, the change (below)
//     5  a change of a file's picture             u32 length, u8 2 or 3 and that kind's fields, the change
//     6  a bitmap of one colour, no alpha         i32 w, i32 h, u32 the pixel count, u16 the colour
//   u32 m, then m buffers: u32 the content's index. a buffer's id is its place + 1, 0 is no buffer
// buffers with the same content are stored once; a buffer still equal to its file's is stored as 2 or 3, no pixels;
// one of its file's size with other pixels as 5 (w1 types).
// a change: i32 w, i32 h (the picture's and the changed one's), i32 x0, y0, x1, y1 the rectangle that holds every
// changed pixel, its pixels xored with the picture's (u16 each, row by row), u8 the alpha: 0 the picture's, 1 the
// rectangle's bytes xored with the picture's, 2 u32 count + the bytes. what did not change is zeros, which the zip
// takes out; nothing outside the rectangle is stored
#include "engine/state/registry.h"
#include "formats/image.h"

namespace bloomoo::engine::state {

// the file picture a buffer was copied from, when it has one: kind 'I' (path: the picture file) or 'A' (path: the
// animation file, prior: its compression before the load, index: the frame image); file: that picture now
struct PixelOrigin {
    char kind = 0;
    std::string path;
    int prior = 0;
    int index = 0;
    const formats::Bitmap* file = nullptr;
};

// the buffer's id (0 for null). the same address gives the same id
uint32_t putPixels(SaveCtx& c, const formats::Bitmap* b, const PixelOrigin* from = nullptr);
// the buffer of an id (null for 0): the same pointer for the same id through one load
std::shared_ptr<formats::Bitmap> getPixels(LoadCtx& c, uint32_t id);
// a buffer as its change of a picture the owner has at the save and makes again before the load (the scene's
// background as its start draws it): the id; base: that picture. one of another size is stored whole
uint32_t putChanged(SaveCtx& c, const formats::Bitmap& now, const formats::Bitmap& base);
// the changed picture of an id put by putChanged; null with the load refused when base is not the picture's size
std::shared_ptr<formats::Bitmap> getChanged(LoadCtx& c, uint32_t id, const formats::Bitmap& base);
// plain bytes (a backup, saved alpha rows): a content of their own, no sharing
uint32_t putBytes(SaveCtx& c, const void* p, size_t n);
std::vector<uint8_t> getBytes(LoadCtx& c, uint32_t id);

// what a serializer leaves to do once every object is read (a pointer to an object a later record makes): one of
// LoadCtx::links, run by LINK
void later(LoadCtx& c, std::function<void()> fn);
// LINK has run (said by the first part read after it, URES): what comes later is done at once
void linksRan(LoadCtx& c);

void registerPixelState(Registry& r);

}
