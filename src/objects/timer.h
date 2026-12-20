#pragma once
// CMC_Timer
#include "objects/archive.h"
#include "objects/object.h"

namespace bloomoo::engine {
class Engine;
}

namespace bloomoo::objects {

class Timer : public Object {
public:
    Timer(Container* c, std::string name, engine::Engine& eng, const script::CnvElement* e);
    ~Timer() override;

    std::vector<std::string> signalNames() const override { return {"ONINIT", "ONDONE", "ONSIGNAL", "ONTICK"}; }
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;
    void init() override;

    bool enabled = true;  // +0x50
    int ticks = 0;        // +0x54
    int tickLimit = 0;    // +0x58, TICKS
    std::string elapse;   // +0x5c

    void onTimer();
    void enable();
    // CMC_Timer::disable 0x100077a7: clears +0x50 only, ticks kept, timer stays registered
    void disable() { enabled = false; }
    void pause();
    void resume();
    void reset();
    // CMC_Timer::serialize N 0x10098fe0
    void serialize(XArchive& ar);
    // vt 0x98: CMC_Object::serialize 0x100016bd first, then the body above
    void archive(XArchive& ar) override {
        serializeBase(ar);
        serialize(ar);
    }

private:
    engine::Engine& eng_;
};

}
