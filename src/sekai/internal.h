#pragma once
// the wrapper's functions the .cpp files share; sekai.h has the ones the exports and tests use
#include "sekai/num.h"
#include "sekai/sekai.h"

namespace bloomoo::riwc::sekai {
BLOOMOO_NUM_BEGIN

// mesh.cpp
void fn_100028c0(Node* n);
void fn_100020f0(Node* n);
Node* newNodes(int32_t n);
void deleteNodes(Node* a);
void fn_10002610(Node* a, int32_t count, uint8_t flags);
Node* fn_10001ff0(Node* d, const Node* s);
void fn_10002160(IVector<Node*>* v);
void fn_10002180(IVector<Node*>* v);
void fn_100021a0(IVector<Node*>* v, int32_t n);
void fn_100021a0(IVector<fR>* v, int32_t n);
void fn_10002220(IVector<Node*>* v, Node* const* item, int32_t (*cmp)(Node* const*, Node* const*));
void fn_10002370(IVector<fR>* v);
void fn_10002390(IVector<Node>* v);
void fn_100023b0(IVector<Node>* v);
void fn_100023e0(IVector<Mesh*>* v);
void fn_10002400(IVector<Mesh*>* v, Mesh* const* item);
void fn_10002490(IVector<Vec3>* v, const fR* p);
void fn_100024e0(IVector<Vec3>* v);
void fn_10002560(IVector<Node*>* v, uint8_t flags);
void fn_10002590(IVector<fR>* v, uint8_t flags);
void fn_100025c0(IVector<Node>* v, uint8_t flags);
void fn_10002670(IVector<Mesh*>* v, uint8_t flags);
void fn_100026a0(Node** dst, Node* const* src, int32_t n);
void fn_100026d0(IVector<Node>* v, int32_t n);
void fn_10002900(IVector<fR>* d, const IVector<fR>* s);
void fn_10002960(IVector<Vec3>* v, int32_t n);
void fn_10002a30(void* a, int32_t size, int32_t n, void (*fn)());

// entity.cpp
Entity* fn_10003450(Car* e, uint8_t flags);
void fn_10008a30(IVector<Vec3>* v);
void fn_10008a50(IVector<Vec3>* v, uint8_t flags);
void fn_10008a80(IVector<uint32_t>* v, uint8_t flags);

// loader.cpp
CString* fn_100090f0(CString* s);
void fn_10009120(CString* s);
int32_t fn_10009150(CString* s, char ch);
uint32_t fn_100091e0(const CString* s, char ch, uint32_t start);
CString* fn_10009210(const CString* s, CString* out, uint32_t start, int32_t count);
void fn_100093a0(CString* s);
CString* fn_10005530(CString* s, const CString* src);
void fn_10005590(CString* s, const char* src);
CString* fn_100055f0(CString* s, uint8_t flags);
void fn_1000a120(CString* s, const CString* src);
int32_t fn_10005610(std::FILE* f, PropBlock* b);

BLOOMOO_NUM_END
}
