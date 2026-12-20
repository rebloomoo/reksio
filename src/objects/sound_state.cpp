// CMC_Sound in a save state (engine/state/registry.h). the CSound4 it plays is the sound players' part (SNDP,
// engine/sound_state.h): the object says which player it holds, by that player's name
//
// version 1: str FILENAME as LOAD left it, flag PRELOAD (+0x50), flag FLUSHAFTERPLAYED (+0x51), str the player (+0x4c)
#include "engine/sound_state.h"
#include "objects/object_state.h"
#include "objects/sound.h"

namespace bloomoo::engine::state {

using objects::Sound;

template <>
struct StateIo<Sound> {
    static void save(SaveCtx& c, Writer& w, const Sound& o) {
        w.str(o.file_);
        w.flag(o.preload_), w.flag(o.flush_);
        w.str(playerName(c, o.player_.get()));
    }

    static void load(LoadCtx& c, Reader& r, Sound& o) {
        o.file_ = r.str();
        o.preload_ = r.flag(), o.flush_ = r.flag();
        std::string player = r.str();
        if (r.bad) return;
        if (player == playerName(c, o.player_.get())) return;
        if (player.empty()) {
            // riu's done 0x1006b7a0 let go of it (who listens to the player is the player's list, SNDP)
            o.player_.reset();
            return;
        }
        c.notSerialized("a SOUND whose CSound4 is not the one its start gives it (" + c.pathOf(&o) + ": " + player + ")");
    }

    // the SOUND objects' players the unit's resources do not hold
    static void names(Ctx& c, PlayerNames& n) {
        for (auto& [path, o] : c.index.list)
            if (auto* s = dynamic_cast<Sound*>(o)) n.add(s->player_.get(), "O:" + path);
    }

    static std::string notifierName(Ctx& c, const void* key) {
        for (auto& [path, o] : c.index.list)
            if (auto* s = dynamic_cast<Sound*>(o); s && static_cast<const void*>(s) == key) return "SOUND:" + path;
        return {};
    }

    static bool notifier(LoadCtx& c, const std::string& name, SoundPlayer&, const void*& key, std::function<void(int)>& fn) {
        if (name.compare(0, 6, "SOUND:") != 0) return false;
        auto it = c.index.byPath.find(name.substr(6));
        auto* s = it == c.index.byPath.end() ? nullptr : dynamic_cast<Sound*>(it->second);
        if (!s) return false;
        key = s;
        fn = s->notifier();
        return true;
    }
};

void registerSoundState(Registry& reg) {
    reg.type<Sound>("SOUND", 1, kObjs);
    addPlayerNamer(StateIo<Sound>::names);
    addNotifierKind({StateIo<Sound>::notifierName, StateIo<Sound>::notifier});
}

}
