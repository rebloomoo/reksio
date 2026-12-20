// riwc's and ric's CColor pair (RiWC-Patched/BlooMooDLL.dll 0x10018190 / 0x10018230, ric PIKLIB8.dll 0x100182a0 /
// 0x10018340: the same decompile, read with rea ghidra, listing). the rikn / rikwa pair is in dllmisc.cpp
#include "engine/dllmisc.h"

namespace bloomoo::engine {

// CColor::Convert 0x10018190: the same model gives the pixel; a model 4 / 5 colour to 6 is the 555
// and to 7 the 565 of the bytes +0x11, +0x12, +0x13 (as the shared one). every other case, a model
// that is not 4 / 5 or a target that is not 6 / 7, returns the asked model itself (0x10018214
// mov eax, [esp + 4]), not the pixel
uint32_t colorConvertRiwc(const DllColor& c, int32_t to) {
    if (to == c.model) return c.pixel;
    if (c.model == 4 || c.model == 5) {
        uint8_t b1 = (uint8_t)(c.pixel >> 8), b2 = (uint8_t)(c.pixel >> 16), b3 = (uint8_t)(c.pixel >> 24);
        if (to == 6)
            return (uint32_t)(int32_t)(int16_t)(uint16_t)(((uint16_t)(b1 >> 3) << 5 | (uint16_t)(b2 >> 3)) << 5) |
                   (uint32_t)(b3 >> 3);
        if (to == 7)
            return (uint32_t)(int32_t)(int16_t)(uint16_t)(((uint16_t)(b1 >> 3) << 6 | (uint16_t)(b2 >> 2)) << 5) |
                   (uint32_t)(b3 >> 3);
    }
    return (uint32_t)to;
}

// CColor::GetInBPP 0x10018230: 15 Convert(6), 16 Convert(7), 24 Convert(4), 32 Convert(5), any other
// depth given back. so a colour with nothing to convert answers the model id (6, 7, 4 or 5)
uint32_t colorGetInBPPRiwc(const DllColor& c, int32_t bpp) {
    switch (bpp) {
    case 15: return colorConvertRiwc(c, 6);
    case 16: return colorConvertRiwc(c, 7);
    case 24: return colorConvertRiwc(c, 4);
    case 32: return colorConvertRiwc(c, 5);
    default: return (uint32_t)bpp;
    }
}

}
