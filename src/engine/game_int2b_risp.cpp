// risp-int2b's fields of risp's row
#include "engine/game.h"

namespace bloomoo::objects {
void multiImageRisp(engine::Engine& e, Container* c, const script::CnvElement& el, std::vector<Object*>& out);
}

namespace bloomoo::engine {

void applyRispInt2b(GameProfile& g) {
    // CMC_Scene::resolveObjects 0x10039d60 / resolve 0x100395c0: MULTIIMAGE's CMC_Images (objects/multiimage_risp.cpp)
    g.multiImage = objects::multiImageRisp;
}

}
