#pragma once
// the ice helpers no riwc path reaches (ice2.cpp)
#include "sekai/num.h"
#include "opcode/ice.h"
#include "opcode/tree.h"

namespace bloomoo::riwc::opcode {
BLOOMOO_NUM_BEGIN

extern const fR* const g_10040354;
extern const uint32_t* const g_100403b4;
extern const fR* const g_10040414;
extern const fR* const g_100404a4;
extern const uint32_t* const g_10040504;
extern const fR* const g_10040564;
extern int (*g_crtRand)();
extern uint32_t g_10041df8;
// 0x10023430 an empty HPoint ctor. unreachable in riwc: refs 0x10021fb9, 0x1003b77a (both unreachable)
inline Point* fn_10023430(Point* p) { return p; }
extern void (*g_crtSrand)(uint32_t);

void fn_10023450(Plane* out, const Plane* p, const Matrix4x4* m);
Point* fn_10023560(const Point* p, Point* out, const Matrix3x3* m);
Point* fn_10023660(Matrix4x4* m, int row);
Point* fn_10023640(Matrix4x4* m);
int fn_10023ba0(const uint32_t* p);
uint32_t fn_10023bc0(const uint32_t* p);
const Point* fn_1003a460(const Matrix3x3* m, int i);
Point* fn_1002bf40(Point* out, fR s, const Point* p);
X fn_10033846(const Matrix4x4* m, int row, int col);
X fn_10033a8b(const Matrix4x4* m);
Matrix4x4* fn_10033af1(Matrix4x4* m);
bool fn_100393e0(const OBB* o, const Point* p);
void fn_10039510(OBB* o, const AABBTreeNode* box, const Matrix4x4* m);
bool fn_1003956e(const OBB* o, Plane* planes);
bool fn_100398bb(const OBB* o, Point* pts);
bool fn_10039cde(const OBB* o, Point* out);
const uint32_t* fn_10039d68();
const fR* fn_10039d78();
void fn_10039d88(const OBB* o, uint32_t i, Point* out);
void fn_10039dd4(const OBB* o, fR* lss);
X fn_1003ba00(const Point* p);
void fn_1003ba90(AABBBox* b, const Point* c, const Point* e);
X fn_1003af60(const AABBBox* b, AABBBox* cube);
X fn_1003bad0(const Point* p);
void fn_1003afe4(const AABBBox* b, fR* sphere);
X fn_1003bb10(const AABBBox* b, int i);
X fn_1003bb40(const AABBBox* b, int i);
bool fn_1003b01d(const AABBBox* t, const AABBBox* box);
bool fn_1003b112(const AABBBox* b, Plane* planes);
bool fn_1003b401(const AABBBox* b, Point* p);
const fR* fn_1003b5ec();
const uint32_t* fn_1003b5fc();
const fR* fn_1003b60c();
const int8_t* fn_1003b61c(const AABBBox* b, const Point* eye, int* num);
void fn_1003bd36(const Point* p, fR hw, fR hh, const Matrix4x4* m, fR* out);
X fn_1003b77a(const AABBBox* b, const Point* eye, const Matrix4x4* m, fR w, fR h, int* num);
void fn_1003bfc0(uint32_t seed);
int fn_1003bfd1();
X fn_1003be80();
Point* fn_1003beb0(Point* p);
Point* fn_1003bb70(Point* p);
Point* fn_1003bba6(Point* p);
fR* fn_1003bf40(fR* h, fR x, fR y, fR z, fR w);
fR* fn_1003bbee(const Point* p, fR* out);
Point* fn_1003bc1c(const Point* t, const Point* p, const Point* dir, fR len, Point* out);
Point* fn_1003bf70(Point* p, const Point* q);
Point* fn_1003bced(Point* p, const Plane* pl);
void fn_1003be1e(uint32_t* t);
bool fn_1003be46(const int32_t* t);
Point* fn_1003c090(const Point* p, Point* out, const Matrix3x3* m);
fR* fn_1003c128(const fR* h, fR* out, const Matrix4x4* m);
fR* fn_1003c223(fR* h, const Matrix4x4* m);
uint32_t fn_1003c01c(uint32_t n);
int32_t fn_1003c060(int32_t* s);
Container* fn_10032663(Container* c, uint32_t size, fR growth);
Container* fn_100326c1(Container* c, const Container* o);
bool fn_100328d5(Container* c, uint32_t size);
bool fn_1003293d(Container* c);
bool fn_10032a01(const Container* c, uint32_t entry, uint32_t* location);
void fn_10032c70(Container* c, uint32_t i);
bool fn_10032a64(Container* c, uint32_t entry);
bool fn_10032ac5(Container* c, uint32_t entry);
Container* fn_10032b78(Container* c, uint32_t* entry, int wrap);
Container* fn_10032beb(Container* c, uint32_t* entry, int wrap);
Container* fn_10025f80(Container* c, const uint32_t* entries, uint32_t nb);

BLOOMOO_NUM_END
}  // namespace bloomoo::riwc::opcode
