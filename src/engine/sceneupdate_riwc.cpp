// riwc's CMC_SceneUpdate and CMC_Scene::createUpdates (sceneupdate_riwc.h)
#include "engine/sceneupdate_riwc.h"

#include "engine/scene.h"
#include "formats/textcoder.h"
#include "objects/behaviour.h"
#include "script/cnv.h"
#include "script/properties.h"
#include "script/xstring.h"

namespace bloomoo::engine {

int updateVersionCompareRiwc(const UpdateVersion& self, const UpdateVersion& other) {
    int r = 0;
    if (self.v[0] > other.v[0]) r = 1;
    else if (self.v[0] < other.v[0]) r = -1;
    else if (self.v[1] > other.v[1]) r = 1;
    else if (self.v[1] < other.v[1]) r = -1;
    if (self.v[2] > other.v[2]) return 1;
    if (self.v[2] < other.v[2]) return -1;
    return r;
}

UpdateVersion UpdateVersion::parse(const std::string& text) {
    UpdateVersion r;
    std::vector<std::string> t = script::tokenize(text, ".");
    for (size_t i = 0; i < 3 && i < t.size(); i++) r.v[i] = script::toNumber(t[i]);
    return r;
}

std::string UpdateVersion::toString() const {
    return std::to_string(v[0]) + "." + std::to_string(v[1]) + ".b" + std::to_string(v[2]);
}

SceneUpdate::~SceneUpdate() {
    reset();
    receiver = false;
}

void SceneUpdate::reset() {
    if (namesSet) namesFreed = true;
    names.clear();
    hasIndexVersion = false;
    indexVersion = UpdateVersion{};
}

void SceneUpdate::onMessage() {
    if (!receiver) {
        if (objects::strictMode())
            objects::strictCrash("CMC_SceneUpdate::onMessage 0x100a2900 (CFileReceiver_Manager::received through null +0x10)");
        return;
    }
    // CFileReceiver_Manager::received: the network, refused
    if (objects::strictMode()) objects::strictCrash("CMC_SceneUpdate::onMessage 0x100a2900 (received, refused)");
}

void SceneUpdate::onConnectionClosed() { receiver = false; }

bool SceneUpdate::fileReceived(const ReceivedFile& f) {
    if (script::equalsIgnoreCase(f.name, "index.net")) {
        formats::TextFileReader reader(f.data.data(), (int32_t)f.data.size());
        script::CnvElement props;
        props.props = script::readProperties(reader);
        auto have = [&](const char* key) {
            if (props.has(key)) return true;
            // CMProperties::get gives null and CMProperty's getter reads through it
            if (objects::strictMode()) objects::strictCrash("CMC_SceneUpdate 0x100a2950 (an index.net property missing)");
            return false;
        };
        if (have("DESCRIPTION")) description = props.get("DESCRIPTION");
        if (have("VERSION")) indexVersion = UpdateVersion::parse(props.get("VERSION"));
        hasIndexVersion = true;
        if (have("FILES")) names = props.getList("FILES");
        namesSet = true;
        namesFreed = false;
        if (have("PACKED_SIZE")) total = props.getInt("PACKED_SIZE");
        if (have("DATA_SIZE")) dataSize = props.getInt("DATA_SIZE");
        done = 0;
        return true;
    }
    // CFile(name) in the scene's folder and its write: the file system, refused
    if (objects::strictMode()) objects::strictCrash("CMC_SceneUpdate 0x100a2950 (CFile write of a received file, refused)");
    done += (int)f.data.size();
    if (total <= done && scene) scene->onSignal("ONUPGRADED");
    return true;
}

SceneUpdate::SceneUpdate(SceneBase* s, bool connected) : scene(s), peerConnected(connected) {
    if (peerConnected) {
        // CFileReceiver_Manager(this) and add_file of the scene's index: the network, refused
        if (objects::strictMode()) objects::strictCrash("CMC_SceneUpdate 0x100a2660 (CFileReceiver_Manager::add_file, refused)");
    }
}

bool SceneUpdate::needsUpgrade() {
    if (done != 0 || !hasIndexVersion) return false;
    UpdateVersion mine;
    for (int i = 0; i < 3; i++) mine.v[i] = scene->cnvVersion[i];
    return updateVersionCompareRiwc(indexVersion, mine) > 0;
}

int SceneUpdate::getUpgradeProgress() {
    if (total == 0) return 0;
    return done * 100 / total;
}

void SceneUpdate::upgrade() {
    if (!needsUpgrade()) return;
    if (namesFreed) {
        // reset 0x100a2840 deleted the list and left +0x30 pointing at it
        if (objects::strictMode()) objects::strictCrash("CMC_SceneUpdate::upgrade 0x100a2f50 (+0x30 freed by reset)");
        return;
    }
    if (names.empty()) return;
    // add_file 0x10023430 per name on the receiver (+0x10): the network, refused
    if (objects::strictMode()) objects::strictCrash("CMC_SceneUpdate::upgrade 0x100a3061 (add_file, refused)");
}

// CMC_Scene::getMCApplication: a scene's 0x10010180 (+0x54, +0x54), an episode's 0x10002310 (+0x54), the
// application's 0x10002c90 (itself)
static SceneBase* mcApplication(SceneBase& s) {
    objects::Container* c = &s;
    if (s.type() == objects::TScene) c = s.parent() ? s.parent()->parent() : nullptr;
    else if (s.type() == objects::TEpisode) c = s.parent();
    return dynamic_cast<SceneBase*>(c);
}

void createUpdatesRiwc(SceneBase& s) {
    if (!s.subs.empty()) {
        auto subs = s.subs;
        for (SceneBase* sub : subs) createUpdatesRiwc(*sub);
        return;
    }
    if (s.updateIfc) return;
    SceneBase* app = mcApplication(s);
    if (!app) {
        if (objects::strictMode()) objects::strictCrash("CMC_Scene::createUpdates 0x1009f08c (getMCApplication null)");
        return;
    }
    auto* ifc = dynamic_cast<SceneUpdate*>(app->updateIfc.get());
    if (!ifc) {
        // getUpdateIfc (vt 0x11c) of the application is null: +8 read through it
        if (objects::strictMode()) objects::strictCrash("CMC_Scene::createUpdates 0x1009f092 (the application's +0x130 is null)");
        return;
    }
    s.updateIfc = std::make_shared<SceneUpdate>(&s, ifc->peerConnected);
}

}
