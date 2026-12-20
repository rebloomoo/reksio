#pragma once
// ric's scene group: its GameProfile values and the functions
// they point at
#include <string>

namespace bloomoo::engine {

struct GameProfile;
class Application;
class Episode;

// game_scene_ric.cpp: the scene group's fields of the ric row
void applyRicScene(GameProfile& g);

// scene_ric.cpp: CMC_Application::initialize 0x1003f010, CMC_Episode::initialize 0x10069100,
// CMC_Application::domodal 0x1003f2a0
bool applicationInitRic(Application& app);
bool episodeInitRic(Episode& ep);
void applicationDomodalRic(Application& app);

// script/methodids_ric.cpp: the names every ric prepareMthHashSet lacks against the port's tables
bool runnerLacksRic(int type, const std::string& m);

}
