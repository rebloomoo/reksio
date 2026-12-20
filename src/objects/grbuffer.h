#pragma once
// GRBUFFER: CMC_GrBuffer, stamps of a SOURCE graphics object onto a DESTINY (a graphics object or
// the scene BACKGROUND), each with a backup of what it covered so it can be undone
#include "engine/state/io.h"
#include "objects/gfxref.h"

#include <array>
#include <optional>

namespace bloomoo::objects {

class GrBuffer : public GfxScriptObject {
public:
    GrBuffer(Container* c, const script::CnvElement* e);

    std::vector<std::string> signalNames() const override { return {"ONINIT", "ONDONE", "ONSIGNAL"}; }
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;
    // CMC_GrBuffer::init 0x10003990: resolves SOURCE and DESTINY, no ONINIT
    void init() override;

    // grbuffer__entry: destination point, source rect, the backup taken at the point
    struct Entry {
        int x = 0, y = 0;
        gfx::Rect rect;
        std::vector<uint16_t> backup;
    };
    std::array<std::optional<Entry>, 1000> entries;  // +0x70

    // CMC_GrBuffer::create 0x10004435 / draw 0x10002d51 / undo 0x10001e88 / flush 0x100047fa /
    // findAt 0x100030da
    int create(int x, int y, gfx::Rect r);
    void draw(int i);
    void undo(int i);
    void flush(int i, bool undoFirst);
    int findAt(int x, int y) const;

    std::string sourceName, destinyName;  // +0x48 SOURCE / +0x58 DESTINY

private:
    template <class T>
    friend struct engine::state::StateIo;
    // the destination's colour buffer: the scene background, or a CANVAS buffer
    struct Target {
        uint16_t* px = nullptr;
        int w = 0, h = 0;
    };
    bool target(Target& t);
    gfx::Drawable* src();
    gfx::Drawable* source_ = nullptr;   // +0x68
    gfx::Drawable* destiny_ = nullptr;  // +0x6c
};

}
