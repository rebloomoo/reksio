#include "engine/unittrash.h"

#include <algorithm>

namespace bloomoo::engine {

namespace {
// CXArray::remove 0x100055e2 and CXVector::remove 0x10002b67: the first slot holding it
void dropFirst(std::vector<gfx::Drawable*>& v, gfx::Drawable* g) {
    auto it = std::find(v.begin(), v.end(), g);
    if (it != v.end()) v.erase(it);
}
}

void UnitTrash::removeFromArray(gfx::Drawable* g) {
    dropFirst(array, g);
    screen->remove(g);
}

void UnitTrash::removeFromVector(gfx::Drawable* g) {
    dropFirst(vector, g);
    screen->remove(g);
}

void UnitTrash::flush() {
    // the count is read again each pass; the screen's >> takes a null too (Canvas::remove ignores it)
    for (size_t i = 0; i < array.size(); i++) {
        gfx::Drawable* g = array[i];
        screen->remove(g);
        delete g;
    }
    array.clear();
}

}
