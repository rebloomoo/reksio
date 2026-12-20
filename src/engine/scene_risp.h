#pragma once
// risp's CMC_Scene / CMC_Application steps (engine/scene_risp.cpp), set in risp's row by game_scene_risp.cpp

namespace bloomoo::engine {

class SceneBase;
class Application;

// CMC_Scene::initialize 0x10038d70 / unload 0x10039170, CMC_Application::initialize 0x10028f40
bool sceneInitRisp(SceneBase& s, SceneBase* prev);
void sceneUnloadRisp(SceneBase& s, SceneBase* next);
bool applicationInitRisp(Application& app);

}
