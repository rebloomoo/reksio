#pragma once
// SOUND: CMC_Sound over a CSound4 effect from the wavs folder
#include "engine/sound.h"
#include "objects/object.h"

namespace bloomoo::engine {
class Engine;
}

namespace bloomoo::objects {

class Sound : public Object {
public:
    Sound(Container* c, const script::CnvElement* e);
    ~Sound() override;
    std::vector<std::string> signalNames() const override;
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;
    std::unique_ptr<Object> cloneObject() override;

    // CSound4::Load 0x10003634: true when load 0x100edca0 made a buffer
    bool load(const std::string& file);
    engine::SoundPlayer* player() { return player_.get(); }
    // CMC_Sound::done 0x10003251: in a scene the CSound4 goes back to the unit's resources
    void done() override;
    // CMC_Sound::serialize N 0x1008ad20 / W 0x1008b1b0 (vt 0x98, the same listing):
    // CMC_Object::serialize; storing: the CSound4's getFileName (+0x4c vt 8), PRELOAD (+0x50),
    // FLUSHAFTERPLAYED (+0x51); loading reads them back and initSound(name) again (the old CSound4
    // left as it is). unreachable in RiKN/RiKwA: vt 0x98 runs only from CMC_Scene::serialize under STOREBINARY (no
    // ^STOREBINARY( in either game)
    void archive(XArchive& ar) override;
    // riu (PIKLIB71, objects/sound_riu.cpp, through GameProfile::soundObjOps): done 0x1006b7a0
    void doneRiu();
    // risp (PIKLib61, objects/sound_risp.cpp): done is CMC_Object::done 0x10036f00 (soundObjOps), the runner
    // CMC_Sound_Runner::run 0x1003c880 (soundObjOps->call)
    void doneRisp();
    Value callRisp(script::Ctx& ctx, const std::string& method, script::Args& args);

private:
    template <class T>
    friend struct engine::state::StateIo;
    engine::Engine* eng() const;
    // CMC_Sound::initSound 0x10005565
    void initSound(const std::string& name, bool preload, bool flush);
    void listen();
    // what listen gives the CSound4
    std::function<void(int)> notifier();
    std::string file_;
    bool preload_ = false, flush_ = false;  // +0x50 PRELOAD, +0x51 FLUSHAFTERPLAYED
    // +0x4c, shared with every SOUND / sequence of the scene that has the same file
    std::shared_ptr<engine::SoundPlayer> player_;
    std::shared_ptr<int> alive_ = std::make_shared<int>(0);
};

// PIKLIB71's CMC_Sound (riu): what the shared Sound hands over when GameProfile::soundObjOps is set
struct SoundObjOpsRiu {
    void (Sound::*done)();
    // risp's runner (CMC_Sound_Runner::run 0x1003c880, objects/sound_risp.cpp); null: the shared one (riu)
    Value (Sound::*call)(script::Ctx&, const std::string&, script::Args&) = nullptr;
};

}
