// CMC_Matrix, the MATRIX script object of RiU's Matrix.dll (RiU-piklib71). see matrix.h
#include "matrix/matrix.h"

namespace bloomoo::matrix {

// 0x100048e0, from the listing (the decompile lost `this` and shows the stores as globals): CMC_Object(scene,
// element, 0x2712) (the engine object, matrix_riu.cpp), vtable 0x10009870; SIZE and BASEPOS
// (CMElement::getPropertyPointValue), CELLWIDTH and CELLHEIGHT (getPropertyIntValue) in that order; a new 0x58-byte
// field(CMC_Scene::getWindow(scene), this, SIZE, BASEPOS, CELLWIDTH, CELLHEIGHT) at +0x38 (0 when that new fails);
// then CMC_Object::initializeBehaviours(scene, element)
CMC_Matrix::CMC_Matrix(Host& host, Scene* scene, Element* element) : host_(host) {
    Point size = host.getPropertyPointValue(element, "SIZE");
    Point base = host.getPropertyPointValue(element, "BASEPOS");
    int cellW = host.getPropertyIntValue(element, "CELLWIDTH");
    int cellH = host.getPropertyIntValue(element, "CELLHEIGHT");
    field_ = std::make_unique<Field>(host, host.getWindow(scene), this, size, base, cellW, cellH);
    host.initializeBehaviours(this, scene, element);
}

// 0x10004c30: the field's dtor 0x10002290 and delete, +0x38 = 0; the runner singleton DAT_1000f168 deleted through
// its vt 0 (0x10005ed0) when there is one and the slot cleared; then ~CMC_Object
CMC_Matrix::~CMC_Matrix() {
    field_.reset();
    if (Runner* r = runnerSingleton()) Runner::deletingDtor(r, 1);
}

// 0x10004c10: ~CMC_Matrix, operator delete with bit 0
void CMC_Matrix::deletingDtor(CMC_Matrix* self, uint8_t flags) {
    if (flags & 1) delete self;
    else self->~CMC_Matrix();
}

// 0x10004cc0: new(0x18), five new CXStrings and a null
std::vector<std::string> CMC_Matrix::getBehavioursList() { return {"ONINIT", "ONDONE", "ONSIGNAL", "ONNEXT", "ONLATEST"}; }

}  // namespace bloomoo::matrix
