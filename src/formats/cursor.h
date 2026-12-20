#pragma once
// the exe's own cursors: RT_GROUP_CURSOR -> RT_CURSOR in nemo.exe's resources, as
// LoadCursorA(hInstance, id) gets them, decoded to rgba for SDL_CreateColorCursor
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace bloomoo::formats {

struct CursorImage {
    int id = 0;  // the group cursor id (MAKEINTRESOURCE in LoadCursorA)
    int w = 0, h = 0;
    int hotX = 0, hotY = 0;
    std::vector<uint8_t> rgba;  // w * h * 4, top row first
};

// one RT_CURSOR resource: a LOCALHEADER hotspot (two words) and a DIB whose height counts
// the XOR image and the AND mask. 1, 4, 8 bpp through the colour table, 24 bpp, 32 bpp
std::optional<CursorImage> decodeCursorResource(const uint8_t* p, size_t n);

// every RT_GROUP_CURSOR of a PE image with its picked RT_CURSOR decoded, by group id
std::vector<CursorImage> loadPeCursors(const std::string& image);

// the program icon: the first RT_GROUP_ICON (what the shell shows for the exe), its largest
// entry with the most bits per pixel, an RT_ICON dib like a cursor's without the hotspot
std::optional<CursorImage> loadPeIcon(const std::string& image);

// cursors.dat in the packed data: "BMCU", count, then per cursor id, w, h, hot x, hot y
// (u32 / 4 x u16, little endian) and the rgba pixels
std::string packCursors(const std::vector<CursorImage>& cs);
std::vector<CursorImage> unpackCursors(const std::string& data);

}
