// riwc's CMC_Application, CMC_Episode and CMC_Scene initialize steps where RiWC-Patched/BlooMooDLL.dll differs from
// rikn's and rikwa's (read with rea ghidra). the shared steps are in scene.cpp, the ones ric has too in
// scene_riwc_ric.cpp
#include "engine/game_riwc.h"
#include "engine/scene.h"
#include "objects/behaviour.h"
#include "objects/misc.h"
#include "objects/net.h"
#include "objects/rand.h"
#include "objects/system.h"
#include "script/cnv.h"
#include "script/xstring.h"

namespace bloomoo::engine {

struct RiwcScene {
    // CMC_Application::initialize 0x10044240: getDefUnit into +0xf0, onInit (vt 0x114), then RANDOM (a
    // CMC_Object of 0x48 bytes), NETSERVER (CMC_NetServer(window, app) 0x10089310) and NETCLIENT
    // (CMC_NetClient(window, app) 0x100873f0), each addObject (vt 0x94), then _goto (vt 0xe8) when STARTWITH
    // (+0x138) is set, else false. no SYSTEM, no CNVLOADER (every scene makes its own) and no __INIT__ run,
    // unlike rikn / rikwa. the cnv is loaded at the end of the ctor 0x10043c80 (CMC_Scene::loadCnv), as in
    // rikn, which the shared Application::initialize stands for by loading it first
    static bool applicationInit(Application& app) {
        app.loadCnv();
        app.onInit();
        app.adopt(std::make_unique<objects::RandomObj>(&app));
        app.adopt(std::make_unique<objects::NetServer>(&app));
        app.adopt(std::make_unique<objects::NetClient>(&app));
        if (SceneBase* ep = app.start) {
            app.switchTo(ep);
            return true;
        }
        return false;
    }
    // CMC_Episode::initialize 0x1006e2f0: onInit (vt 0x114), RANDOM (addObject), then _goto when STARTWITH
    // (+0x134) is set, else +0xf8 = 0 and false. the cnv is not loaded here (episodeParsed)
    static bool episodeInit(Episode& ep) {
        ep.onInit();
        ep.adopt(std::make_unique<objects::RandomObj>(&ep));
        if (SceneBase* s = ep.start) {
            ep.switchTo(s);
            return true;
        }
        ep.current = nullptr;
        return false;
    }
    // CMC_Scene(window, parent, element, type) 0x1009af30, after DEAMON: a new 0x1c-byte object (0x100e8030) from
    // the VERSION property into +0xec: its three dwords 0, then a CStringTokenizer on "." (0x1016a148) and up to
    // three tokens, each hasMoreTokens (vt 0x28) / nextToken (vt 0x2c) / toNumber, into +0x10, +0x14, +0x18
    static void sceneCtor(SceneBase& s, const script::CnvElement& e) {
        std::vector<std::string> t = script::tokenize(e.get("VERSION"), ".");
        for (size_t i = 0; i < 3; i++) s.cnvVersion[i] = i < t.size() ? script::toNumber(t[i]) : 0;
    }
    // CMC_Scene::_goto(next, prev) 0x1009dad0: getObject("NETSERVER") first (this container, then its parents),
    // and after next's initialize that object's vt 0x34 (CMC_Object 0x10004120: +0x3c = the argument) with the
    // new current scene (+0xf8). no null check: a container with no NETSERVER up its chain calls through null
    static void afterGoto(SceneBase& s) {
        objects::Object* ns = s.getObject("NETSERVER");
        if (!ns) {
            if (objects::strictMode()) objects::strictCrash("CMC_Scene::_goto 0x1009dad0 (no NETSERVER)");
            return;
        }
        ns->setContainer(s.current);
    }
    // CMC_Application::domodal 0x10044560: CNetworkClient::getInstance()->tick() (vt 0x2c, CNetworkPeer::tick
    // 0x100c9680: every queued message through CNetMessageProcessor::process), the same for
    // CNetworkServer::getInstance(), then clearPool, flushTrash and CMC_Scene::domodal; void, so
    // CApplication::domodal 0x1000e390 (vt 0xbc, then false) has no RELOAD block. the instances are the
    // NETCLIENT and NETSERVER initialize made
    static void applicationDomodal(Application& app) {
        for (const char* n : {"NETCLIENT", "NETSERVER"}) {
            auto* p = dynamic_cast<objects::NetPeer*>(app.getLocal(n));
            if (p) p->flushSignals(true);
            else if (objects::strictMode()) objects::strictCrash("CMC_Application::domodal 0x10044560 (no network instance)");
        }
        app.domodal();
    }
};

void sceneCtorRiwc(SceneBase& s, const script::CnvElement& e) { RiwcScene::sceneCtor(s, e); }
void afterGotoRiwc(SceneBase& s) { RiwcScene::afterGoto(s); }
void applicationDomodalRiwc(Application& app) { RiwcScene::applicationDomodal(app); }

bool applicationInitRiwc(Application& app) { return RiwcScene::applicationInit(app); }
bool episodeInitRiwc(Episode& ep) { return RiwcScene::episodeInit(ep); }

}
