// risp's CMC_Sound (RiSP-piklib61/PIKLib61.dll). its constructor
// 0x1003c3f0 is riu's (the unit's resources (vt 0x9c) whatever the container, CApplication::getWAVPath (vt 0x40) of
// FILENAME, a new CSound4(window, path, PRELOAD, FLUSHAFTERPLAYED) added to them on a miss, addNotifier(this)) and its
// behaviour list 0x1003c680 riu's (no onResumed): GameProfile::soundObjOps
#include "objects/sound.h"

#include "engine/game.h"
#include "script/interp.h"
#include "script/xstring.h"

namespace bloomoo::objects {

// CMC_Sound's vt 0x24 is CMC_Object::done 0x10036f00: ONDONE; the CSound4 stays in the resources and keeps this
// object as a notifier (~CMC_Sound 0x1003c660 frees nothing either). the port takes its notifier off when the object
// goes (~Sound)
void Sound::doneRisp() { Object::done(); }

// CMC_Sound_Runner::run 0x1003c880: the sound (+0x4c) read first, then equalsIgnoreCase against play, stop, pause,
// resume, load; anything else to CMC_Runner::run. play / pause / resume are the CSound4's vt 0x2c / 0x34 / 0x38, stop
// its vt 0x30 with TRUE (0x1003c93e: push 1, no argument read), load CSound4::Load 0x10051f10 of the first argument
// (getParameterString), its result dropped: the call gives nothing
Value Sound::callRisp(script::Ctx& ctx, const std::string& m, script::Args& a) {
    auto is = [&](const char* k) { return script::equalsIgnoreCase(m, k); };
    if (!is("PLAY") && !is("STOP") && !is("PAUSE") && !is("RESUME") && !is("LOAD")) return Object::call(ctx, m, a);
    if (!player_) {
        if (strictMode()) strictCrash("CMC_Sound_Runner::run 0x1003c880 (no CSound4 at +0x4c)");
        return {};
    }
    if (is("PLAY")) return player_->play(), Value{};
    if (is("STOP")) return player_->stop(true), Value{};
    if (is("PAUSE")) return player_->pause(), Value{};
    if (is("RESUME")) return player_->resume(), Value{};
    if (a.empty() && strictMode()) strictCrash("CMC_Sound_Runner::run 0x1003c880 (load: missing argument)");
    load(a.empty() ? "" : a[0].toStr());
    return {};
}

extern const SoundObjOpsRiu soundObjOpsRisp;
const SoundObjOpsRiu soundObjOpsRisp = {&Sound::doneRisp, &Sound::callRisp};

}
