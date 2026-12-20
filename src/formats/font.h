#pragma once
// fnt bitmap fonts (CSimpleFont6::Load)
#include "formats/image.h"

#include <optional>
#include <string>
#include <vector>

namespace bloomoo::formats {

struct FntFile {
    int w = 0, h = 0, bpp = 16;
    std::string letters;              // glyph chars in strip order
    std::vector<int8_t> kerning;      // n*n
    std::vector<int8_t> left, right;  // per glyph trims
    Bitmap bmp;                       // strip of n cells of w/n pixels

    // +0x168: the letters' count. CSimpleFont6::create fills the arrays anew and leaves +0x168
    // as it was, so a created font can count fewer letters than its arrays hold
    int countOverride = -1;
    int count() const { return countOverride >= 0 ? countOverride : (int)letters.size(); }
    int cellWidth() const { return count() ? w / count() : 0; }
    // CSimpleFont6::findLetter, with the @ and $ remaps
    int find(char c) const;
    // CSimpleFont6::getLetterWidth(prev, cur), a space measures as 'l'
    int letterWidth(char prev, char cur) const;
    // old call shape, spaceWidth is ignored like the dll does
    int letterWidth(char prev, char cur, int spaceWidth) const;
    // CSimpleFont6::getRealLetterWidth(c)
    int realLetterWidth(char c) const;
    int kerningOf(char a, char b) const;

    // the dll's names for the two above
    int getLetterWidth(char prev, char cur) const { return letterWidth(prev, cur); }
    int getRealLetterWidth(char c) const { return realLetterWidth(c); }
    // glyph i: strip x of its first inked column (cell * i + left trim) and its inked width
    int glyphX(int i) const { return cellWidth() * i + left[i]; }
    int glyphWidth(int i) const { return cellWidth() - right[i] - left[i]; }
};

// CSimpleFont6::Load(CXString): the file read, then Convert(depth), the window's depth
std::optional<FntFile> loadFnt(const std::string& data, int depth = 16);

// __convert_bpp's kernels on the strip in place, pairs pixels as dwords (an odd last pixel left): 16 to 15
// (_convert16to15, _convert32to15) and 15 to 16 (_convert15to16); riwc's 0x1001a810 / 0x1001a7c0 are the same
void convert16to15Bytes(std::vector<uint8_t>& d, size_t pairs);
void convert15to16Pairs(std::vector<uint8_t>& d, size_t pairs);

}
