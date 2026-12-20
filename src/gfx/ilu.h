#pragma once
// devil and ilu as linked into bloomoo.dll (both games the same code, w = n + 0x8a0 for the functions here), ported from
// the decompile and the listings only. what the dll reaches of it is SCALE's SMOOTH path: 0x100c0dc0 puts the 565 pixels
// into an il image as bytes, sets ILU_FILTER from the table 0x10232500 and calls iluScale
#include <cstdint>
#include <vector>

#include "formats/image.h"

namespace bloomoo::gfx::ilu {

// ILimage, the fields this code reads (0x7c bytes in the dll)
struct Image {
    uint32_t w = 0, h = 0, d = 0;    // +0, +4, +8
    uint8_t bpp = 0, bpc = 0;        // +0xc, +0xd
    uint32_t bps = 0;                // +0x10 bytes per scanline
    std::vector<uint8_t> data;       // +0x14, its size is +0x18 SizeOfData
    uint32_t sizeOfData = 0;         // +0x18
    uint32_t sizeOfPlane = 0;        // +0x1c
    uint32_t format = 0, type = 0;   // +0x20, +0x24
    uint32_t origin = 0;             // +0x28
    uint32_t palType = 0x400;        // +0x34
};

constexpr uint32_t kFilter = 0x2600, kNearest = 0x2601, kLinear = 0x2602, kBilinear = 0x2603, kBox = 0x2604,
                   kTriangle = 0x2605, kBell = 0x2606, kBSpline = 0x2607, kLanczos3 = 0x2608, kMitchell = 0x2609;
constexpr uint32_t kPlacement = 0x700;

// 0x10232500 (w 0x10230500): SMOOTH 0..8 to the ilu filter
extern const uint32_t kSmoothTable[10];

// the two ilu states 0x10235d14 (filter, 0x2601 at load) and 0x10235d18 (placement, 0x705)
uint32_t filter();
void setFilterState(uint32_t f);
// iluImageParameter 0x1013f5a0: 0x2600 with a value in (0x2600, 0x260a), 0x700 with one in (0x700, 0x706), else
// ilSetError(IL_INVALID_ENUM 0x501)
void imageParameter(uint32_t pname, uint32_t param);
uint32_t lastError();

// ilNewImage 0x10107150, ilCopyImageAttr 0x10109110, ilResizeImage 0x10109340, ilTexImage 0x10107290
bool newImage(Image& im, uint32_t w, uint32_t h, uint32_t d, uint8_t bpp, uint8_t bpc);
bool copyImageAttr(Image& dst, const Image& src);
bool resizeImage(Image& im, uint32_t w, uint32_t h, uint32_t d, uint8_t bpp, uint8_t bpc);
bool texImage(Image& im, uint32_t w, uint32_t h, uint32_t d, uint8_t bpp, uint32_t format, uint32_t type,
              const uint8_t* data);

// iluScale 0x1013f310 on the bound image
bool scale(Image& cur, uint32_t nw, uint32_t nh, uint32_t nd);

// the kernels, each the bpc 1 branch (the only one 0x100c0dc0 reaches: type 0x1401)
void scale1D(const Image& src, Image& dst, uint32_t nw);                       // 0x1013eb40
void scale2D(const Image& src, Image& dst, uint32_t nw, uint32_t nh);          // 0x101429f0
void scale2DLinear(const Image& src, Image& dst, uint32_t nw, uint32_t nh);    // 0x10140c00
void scale2DBilinear(const Image& src, Image& dst, uint32_t nw, uint32_t nh);  // 0x101413b0
bool zoom(Image& cur, uint32_t nw, uint32_t nh, uint32_t filter);              // 0x101437b0

// the zoom's filters, LAB_10142ab0 .. LAB_10142cd0, and their supports
double filterBox(double t);      // 0x10142af0, 0.5
double filterTriangle(double t); // 0x10142b20, 1.0
double filterBell(double t);     // 0x10142b50, 1.5
double filterBSpline(double t);  // 0x10142ba0, 2.0
double filterLanczos3(double t); // 0x10142c30, 3.0
double filterMitchell(double t); // 0x10142cd0, 2.0
using FilterFn = double (*)(double);

// one contribution of the zoom, 16 bytes in the dll: the pixel index and its weight
struct Contrib {
    int32_t pixel = 0;
    double weight = 0.0;
};
struct ContribList {
    int32_t n = 0;
    std::vector<Contrib> p;  // calloc'd: trunc(2 * width + 1) entries
};
// 0x10142dc0: the contributions of column i
int calcXContrib(ContribList& out, double xscale, double support, int dstw, int srcw, FilterFn f, int i);
// 0x10143000: one channel (0x1046a240) of src zoomed into dst
int zoomChannel(Image& dst, const Image& src, FilterFn f, double support, int channel);

// 0x100c0dc0: w x h 565 pixels (alpha when not empty) to nw x nh through iluScale with the filter
// 0x10232500[min(smooth, 8)]
formats::Bitmap smoothScale(const formats::Bitmap& src, int nw, int nh, int smooth);

}  // namespace bloomoo::gfx::ilu
