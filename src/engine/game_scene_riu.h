#pragma once
// riu's scene group: its GameProfile values and the functions they
// point at
#include <string>

namespace bloomoo::engine {

struct GameProfile;
class SceneBase;
class Episode;
class Application;

// game_scene_riu.cpp: the scene group's fields of the riu row
void applyRiuScene(GameProfile& g);
// game_scenerun_riu.cpp: the runner and filter fields (FILTER, STATICFILTER, VECTOR's toString), called by
// applyRiuScene
void applyRiuSceneRunners(GameProfile& g);

// script/methodids_riu.cpp: the names the scene group's riu runners lack against the port's tables. the riu row's
// runnerLacks asks this and the other groups' (core wires them at integration)
bool runnerLacksRiuScene(int type, const std::string& m);

// engine/scene_riu_risp.cpp: PIKLIB71's CMC_Scene::initialize 0x10064710 / unload 0x10064d90, CMC_Episode::initialize
// 0x1004bcd0, CMC_Application::initialize 0x10034e50 / domodal 0x100350f0
bool sceneInitRiu(SceneBase& s, SceneBase* prev);
void sceneUnloadRiu(SceneBase& s, SceneBase* next);
bool episodeInitRiu(Episode& ep);
bool applicationInitRiu(Application& app);
void applicationDomodalRiu(Application& app);

}
