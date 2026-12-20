#include "formats/font.h"

#include "engine/game.h"
#include "formats/reader.h"
#include "objects/behaviour.h"

#include <algorithm>

namespace bloomoo::formats {

// CSimpleFont6::findLetter 0x1000146a. riwc's 0x100d65f0 (listing 0x100d65f0..0x100d661e) has no remap: the
// letter is looked up as it is. reached in riwc: drawLetter 0x100d6630, getLetterWidth 0x100d6830,
// getRealLetterWidth 0x100d6a40 and SetClippingRect 0x100d6cd0 call it (rea callers)
int FntFile::find(char c) const {
    if (!engine::game().fontFindNoRemap) {
        if (c == '@') c = '<';
        else if (c == '$') c = '>';
    }
    for (int i = 0; i < count(); i++)
        if (letters[i] == c) return i;
    return -1;
}

// rewrite helper, the kerning byte getLetterWidth subtracts
int FntFile::kerningOf(char a, char b) const {
    int i = find(a), j = find(b);
    if (i < 0 || j < 0) return 0;
    return kerning[(size_t)i * count() + j];
}

// CSimpleFont6::getLetterWidth 0x100046b5: a space is getLetterWidth(0, 'l') (virtual 0x120)
int FntFile::letterWidth(char prev, char cur) const {
    if (cur == ' ') return letterWidth(0, 'l');
    if (cur == '~') return 1;
    int p = prev ? find(prev) : -1;
    if (!cur) return 0;
    int c = find(cur);
    if (c < 0) return 0;
    int w0 = glyphWidth(c);
    if (p < 0) return w0;
    return w0 - kerning[(size_t)count() * p + c];
}

int FntFile::letterWidth(char prev, char cur, int) const { return letterWidth(prev, cur); }

// CSimpleFont6::getRealLetterWidth 0x10002707: same without kerning
int FntFile::realLetterWidth(char c) const {
    if (c == ' ') return letterWidth(0, 'l');
    if (c == '~') return 1;
    if (c == 0) return 0;
    int i = find(c);
    if (i != -1) return glyphWidth(i);
    return 0;
}

// the 16 to 15 bit step of __convert_bpp N 0x100b4270: (w*h)>>1 dwords in place,
// v & 0x1f001f | (v & 0xffc0ffc0) >> 1, an odd last pixel left alone. _convert16to15 0x10005a6a
// and _convert32to15 0x10001d2a are the same code, so a 32 bit strip (2 bytes a pixel in a
// .fnt) gets it too
void convert16to15Bytes(std::vector<uint8_t>& d, size_t pairs) {
    pairs = std::min(pairs, d.size() / 4);
    for (size_t i = 0; i < pairs; i++) {
        uint32_t v = (uint32_t)d[4 * i] | ((uint32_t)d[4 * i + 1] << 8) | ((uint32_t)d[4 * i + 2] << 16) |
                     ((uint32_t)d[4 * i + 3] << 24);
        v = (v & 0x1f001fu) | ((v & 0xffc0ffc0u) >> 1);
        for (int k = 0; k < 4; k++) d[4 * i + k] = (uint8_t)(v >> (8 * k));
    }
}

void convert15to16Pairs(std::vector<uint8_t>& d, size_t pairs) {
    pairs = std::min(pairs, d.size() / 4);
    for (size_t i = 0; i < pairs; i++) {
        uint32_t v = (uint32_t)d[4 * i] | ((uint32_t)d[4 * i + 1] << 8) | ((uint32_t)d[4 * i + 2] << 16) |
                     ((uint32_t)d[4 * i + 3] << 24);
        v = (v & 0x1f001fu) | ((v & 0xffc0ffc0u) << 1);
        for (int k = 0; k < 4; k++) d[4 * i + k] = (uint8_t)(v >> (8 * k));
    }
}

// __get_convert_code 0x1000438b: 15 to 16 is 1, 16 to 15 2, 32 to 15 3, 32 to 16 4, a depth
// to itself (15, 16) 5, anything else 0
static int convertCode(int from, int to) {
    if (from == 15) return to == 15 ? 5 : to == 16 ? 1 : 0;
    if (from == 16) return to == 15 ? 2 : to == 16 ? 5 : 0;
    if (from == 32) return to == 15 ? 3 : to == 16 ? 4 : 0;
    return 0;
}

// __convert_bpp N 0x100b4270: the kernel for the code, true unless the code is 0 (5 does
// nothing and answers true). a do-while kernel given 0 pairs runs 2^32 times in the dll
static bool convertBpp(std::vector<uint8_t>& d, int w, int h, int from, int to) {
    int code = convertCode(from, to);
    size_t pairs = (size_t)(uint32_t)(w * h) >> 1;
    if ((code == 1 || code == 2 || code == 3) && pairs == 0 && objects::strictMode())
        objects::strictCrash("CGraphicsObject::__convert_bpp 0x100b4270 (no pixel pair)");
    switch (code) {
    case 0: return false;
    case 1: convert15to16Pairs(d, pairs); break;
    case 2:
    case 3: convert16to15Bytes(d, pairs); break;
    case 4: d = convert32to16Bytes(d, (size_t)(uint32_t)(w * h)); break;
    default: break;
    }
    return true;
}

// CGraphicsObject::Convert N 0x100b8ad0 with the window's depth:
// a 24 or 32 bit window takes a 15 bit strip to 16; a smaller one converts a strip of
// another depth with pixels and more than 3 of them. the depth is +0x48 afterwards
static void convertStrip(std::vector<uint8_t>& d, int w, int h, int& bpp, int depth) {
    if ((depth == 24 || depth == 32) && bpp == 15) {
        if (convertBpp(d, w, h, 15, 16)) {
            bpp = 16;
            return;
        }
    }
    if (depth < 24 && bpp != depth && !d.empty() && 3 < h * w)
        if (convertBpp(d, w, h, bpp, depth)) bpp = depth;
}

// CSimpleFont6::Load(CFile*) N 0x100cd8e0 = W 0x100cd960: a 0x14 byte header read into the
// stack (magic not checked, then w, h, bpp, n), n letters, n*n kerning, n left trims (+0x15c),
// n right trims (+0x160), w*h*2 pixel bytes, w*h alpha, each into a new[] buffer of that size;
// then CSimpleFont6::Load(CXString) N 0x100cdb90 ends in CGraphicsObject::Load(CXString)
// 0x100ba440, Convert(the window's depth). no compression.
// CFile::Read 0x10005fe2 is fread for a count > 0 (else 0): past the end of the file it writes
// nothing, so a short file leaves the header fields as the stack had them and the buffers as
// operator new gave them (uninitialised); zero here, and the strict build stops. a count new[]
// cannot take throws in the dll (strict: stop; here no font)
std::optional<FntFile> loadFnt(const std::string& data, int depth) {
    Reader r(data);
    FntFile f;
    r.skip(4);
    f.w = r.i32();
    f.h = r.i32();
    f.bpp = r.i32();
    int n = r.i32();
    long long px = (long long)f.w * f.h;
    if (n < 0 || n > 0x10000 || f.w < 0 || f.h < 0 || px > 0x4000000) {
        if (objects::strictMode()) objects::strictCrash("CSimpleFont6::Load(CFile*) 0x100cd8e0 (operator new)");
        return std::nullopt;
    }
    f.letters = r.str(n);
    auto k = r.bytes((size_t)n * n);
    f.kerning.assign(k.begin(), k.end());
    auto l = r.bytes(n);
    f.left.assign(l.begin(), l.end());
    auto rr = r.bytes(n);
    f.right.assign(rr.begin(), rr.end());
    std::vector<uint8_t> pix = r.bytes((size_t)px * 2);
    std::vector<uint8_t> alpha = r.bytes((size_t)px);
    if (!r.ok() && objects::strictMode())
        objects::strictCrash("CSimpleFont6::Load(CFile*) 0x100cd8e0 (a short file: uninitialised fields)");
    convertStrip(pix, f.w, f.h, f.bpp, depth);
    PackedPixels p;
    p.w = f.w;
    p.h = f.h;
    p.bpp = 16;  // converted above
    p.data = std::move(pix);
    p.alpha = std::move(alpha);
    f.bmp = decodePixels(p);
    return f;
}

}
