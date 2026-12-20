#pragma once
// CPSD (0x168 bytes, a CGraphicsObject): the PSD loader. its own CGraphicsObject keeps no pixels
// (Load(CFile*) ends in CGraphicsObject::Load(CFile*) N 0x100ba430, which returns +8): the layers
// (+0x158, +0x15c their count) each get a 24 bit CGraphicsObject of their own (record +0x20).
// made only by CImageFile::Load N 0x100c27a0 for a name ending in .psd (a scene BACKGROUND or a
// CANVAS_OBSERVER SETBACKGROUND).
// unreachable in RiKN/RiKwA: no BACKGROUND or SETBACKGROUND of either game names a .psd file
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace bloomoo::gfx {

class Psd {
public:
    Psd() = default;
    // the copy ctor N 0x100c81b0 / W 0x100c8230: CGraphicsObject(the other's window), +0x158..+0x164
    // 0, the vtables: an empty CPSD, nothing of the other's layers
    Psd(const Psd&) : Psd() {}
    // a layer's CGraphicsObject(window, CXSize(w, h), 0x18) N 0x100bce10 after JoinChannels
    // N 0x100ba5d0: +0x44 w * h * 3 bytes, blue (+0xac), green (+0xa8), red (+0xa4) of each pixel,
    // 0 for a channel never given; +0xb0 the alpha plane AlphaChannel N 0x100ba530 took (null
    // when none); Convert(0x18) N 0x100b8ad0 leaves a 24 bit buffer as it is
    struct Layer {
        int w = 0, h = 0;
        int x = 0, y = 0;                  // vt 0x64 SetPosition(left, top)
        std::string name;                  // +0x14
        std::vector<uint8_t> bgr;          // +0x44
        std::optional<std::vector<uint8_t>> alpha;  // +0xb0
    };
    // the record (operator new(0x24), a CXRect at +0): +4 left, +8 top, +0xc right, +0x10 bottom,
    // +0x14 the channel count, +0x18 the channel infos (10 bytes: +0 the id word, +2 the length,
    // +6 0), +0x1c the name, +0x20 the layer
    struct Record {
        int left = 0, top = 0, right = 0, bottom = 0;
        int channels = 0;
        struct Channel {
            int16_t id = 0;
            int32_t len = 0;
        };
        std::vector<Channel> info;
        bool hasName = false;  // a name length of 0 or less leaves +0x1c as the heap had it
        std::string name;
        std::unique_ptr<Layer> layer;
    };

    // Load(CXString) N 0x100c8230 / W 0x100c82b0 with the file's bytes (nullopt: CFile::Open
    // failed): vt 0x80 Flush; +8 = (Open == 0); opened: +8 = vt 0xb8 Load(CFile*), +8 = Close, vt
    // 0x7c Visible(1); then CGraphicsObject::Load(CXString) N 0x100ba440 (Convert of a buffer this
    // object does not have). returns +8
    int load(const std::optional<std::string>& file);
    // Load(CFile*) N 0x100c86b0 / W 0x100c8730 (lst), every Read (vt 0x3c) into +8
    int parse(const std::string& file);

    // SelectLayer(int) N 0x100c8360: +0x160 = i, +0x164 = the record's layer, no bounds test;
    // SelectLayer(CXString) N 0x100c8390: the first record whose name == the text (operator==)
    void selectLayer(int i);
    void selectLayer(const std::string& name);
    // GetLayerName N 0x100c8460: the name of record i (-1: the selected one), no bounds test
    std::string layerName(int i) const;
    // GetLayerRect N 0x100c8560: the selected record's rect (left, top, right, bottom)
    void layerRect(int& l, int& t, int& r, int& b) const;
    // SetPosition(CXPoint) (vt 0x60) N 0x100c84b0: SetPosition(x, y) (vt 0x64) of this, the current
    // layer's vt 0x60 with (x, y); x >= 0: the selected record's right = left + x, then left = x;
    // y >= 0: bottom = top + y, then top = y
    void setPosition(int x, int y);
    // GetSelLayer N 0x10013da0 (+0x160), GetLayerNo N 0x10013db0 (+0x15c), GetCurrentLayer
    // N 0x10013dc0 (+0x164)
    int selLayer() const { return sel; }
    int layerNo() const { return (int)records.size(); }
    Layer* currentLayer() const { return current; }

    int result = 0;  // +8
    bool visible = false;
    int x = 0, y = 0;  // the CGraphicsObject's own position (vt 0x64)
    std::vector<Record> records;
    int sel = 0;              // +0x160
    Layer* current = nullptr; // +0x164

private:
    Record* record(int i, const char* fn);
    const Record* record(int i, const char* fn) const;
};

}
