#pragma once
// risp's CImage saves (PIKLib61.dll, read with rea ghidra on the p6 server).
// reached only through the CImage vtable and ReksioPiraci.exe's import table: no risp code saves an image
#include <string>

namespace bloomoo::objects {

class Image;

// CImage::Save(CFile*, _compression) 0x10023e10: +0xac = w * h with alpha (+0xbc), else 0; the 0x28 byte PIK header
// ("PIK", w +0x48, h +0x4c, the depth +0x58, w * h * __get_pixel_size, 0, the compression, +0xac, x +0x94, y +0x98)
// written first; compression 1: a CRLECompression(+0x54, size) whose Compress (vt 0x20, 0x100147c0) puts its new[] at
// +0x54 (the old one freed: the image's own pixels are the coded bytes from then on) and the coded size in the local
// the data write then uses (the header keeps the raw size); the alpha raw
std::string imageSaveDataRisp(Image& im, int compression);
// CImage::Save3(CFile*, _compression) 0x10024080: riu's 0x25 byte NVI header (+0xc8 = the data size); compression 1
// codes +0x54 and, with alpha, +0xbc in place, both sizes in the header block itself (+0xac the alpha's new size), the
// block written after them
std::string imageSave3DataRisp(Image& im, int compression);
// CImage::Save(CXString, _compression) 0x10024280: CFile::Open(name, 0x16); opened: Save(CFile*) (vt 0x60) and Close
void imageSaveFileRisp(Image& im, const std::string& path, int compression);

}
