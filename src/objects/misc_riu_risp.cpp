// riu's TEXT and FONT code where it is neither rikn's, rikwa's, riwc's nor ric's (RiU-piklib71/PIKLIB71.dll, read
// with rea ghidra, decompile and instruction listing). the shared
// code is in misc.cpp, riwc's and ric's in misc_riwc_ric.cpp
#include "engine/collision.h"
#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_riwc.h"
#include "engine/game_text_riu.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/misc.h"

namespace bloomoo::objects {

// CMC_Scene::monitorCollisions 0x10067130: the inspector's addNotifier(observer), addMonitoredObject(text, alpha)
// and the scene's list (+0xc0) add, with no test of what is already there
void Text::monitorCollisionsRiu(bool alpha) {
    auto* en = eng();
    if (!en) return;
    en->collisions().addNotifier(this);
    en->collisions().addMonitoredObject(this, alpha);
}

// CMC_Text::removeCollisionsMonitoring 0x10072eb0: the scene's vt 0xa4, removeMonitorCollisions 0x10067180, with
// the text (+0x40) and the observer (+0x38): the notifier removed (CResourcesManager::remove, the same code as
// removeNotifier), the text no longer monitored, the scene's list (+0xc0) remove
void Text::removeCollisionsMonitoringRiu() {
    auto* en = eng();
    if (!en) return;
    en->collisions().removeNotifier(this);
    en->collisions().removeMonitoredObject(this);
}


}

namespace bloomoo::engine {

using objects::Text;
using script::Value;

// CMC_Text_Runner::run(CXString, ...) 0x10074270: the names compared one after the other (no id table is asked),
// each case inline; the separate handler bodies (setText 0x10073280 .. setPriority 0x10074200, monitorCollision
// 0x10074140, removeMonitorCollision 0x100741c0) are never called. what is riu's own is here; SETPOSITION is riwc's
// (textCallRiwc), the rest the shared code's
bool textCallRiu(Text& t, script::Ctx& ctx, const std::string& m, script::Args& a, Value& out) {
    // 0x10075554: getParameter(0) (vt 0x2c), CMC_Bool::getValue, the scene's vt 0xa0 (monitorCollisions) with the
    // text, that bool as the alpha choice and the observer; flush; toDebug("MONITORCOLLISION")
    if (m == "MONITORCOLLISION") {
        if (a.empty() && objects::strictMode())
            objects::strictCrash("CMC_Runner::getParameter (CMC_Text_Runner::run MONITORCOLLISION 0x10075564)");
        t.monitorCollisionsRiu(!a.empty() && a[0].toBool());
        out = {};
        return true;
    }
    // 0x1007563a: the object's vt 0x60, CMC_Text::removeCollisionsMonitoring 0x10072eb0
    if (m == "REMOVEMONITORCOLLISION") {
        t.removeCollisionsMonitoringRiu();
        out = {};
        return true;
    }
    // 0x100747df: getParameterInteger 0 and 1, the text's vt 0x34 CGraphicsObject::SetPosition 0x10024c20 with the
    // first one's getValue pushed twice (riwc's setPosition); SetPosition tells the collision inspector (window
    // +0x18's vt 0x24) every time, monitored or not
    if (m == "SETPOSITION") {
        textCallRiwc(t, m, a, out);
        if (auto* c = t.container())
            if (auto* en = c->engine()) en->collisions().onPositionChanged(&t);
        return true;
    }
    return false;
}

// CMC_Font_Runner::setColor 0x10050770: getParameterInteger(0) (vt 0x34) and its getValue to each font of the
// list (+0x3c, CSndStream::GetNextWriteOffset's body): CSimpleFont6::setColor (vt 0xac), which converts it
// (fontColorInBpp); nothing on the collection (+0x38), no Invalidate. one argument, not r, g, b
bool fontCallRiu(objects::Object& o, script::Ctx& ctx, const std::string& m, script::Args& a, Value& out) {
    auto* f = dynamic_cast<objects::Font*>(&o);
    if (!f || m != "SETCOLOR") return false;
    if (a.empty() && objects::strictMode())
        objects::strictCrash("CMC_Runner::getParameterInteger (CMC_Font_Runner::setColor 0x10050770)");
    const int c = a.empty() ? 0 : a[0].toInt();
    for (auto& sf : f->fonts->fonts) sf->setColor(c);
    out = {};
    return true;
}

}
