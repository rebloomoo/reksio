// Sekai.dll's .sek loader: the CString helpers, the entityDef parser, the properties, the chunk readers and the
// file loader 0x100043a0
#include "sekai/num.h"
#include "sekai/fpu.h"
#include "sekai/host.h"
#include "sekai/internal.h"

#include <cstdlib>
#include <cstring>

#ifdef __clang__
#pragma clang fp contract(off)
#endif

namespace bloomoo::riwc::sekai {
BLOOMOO_NUM_BEGIN

using namespace fpu;

static char* dupNew(const char* s) {
    const size_t n = std::strlen(s) + 1;
    char* d = new char[n];
    std::memcpy(d, s, n);
    return d;
}
static char* dupMalloc(const char* s) {
    const size_t n = std::strlen(s) + 1;
    char* d = (char*)std::malloc(n);
    std::memcpy(d, s, n);
    return d;
}

// ---- CString (vtbl 0x1003d220) ----

// 0x100090f0 CString ctor: ""
CString* fn_100090f0(CString* s) {
    s->len = 0;
    s->vtbl = kVtCString;
    s->p = (char*)std::malloc(1);
    s->p[0] = 0;
    return s;
}

// 0x10009120 CString dtor
void fn_10009120(CString* s) {
    s->vtbl = kVtCString;
    if (s->p) {
        std::free(s->p);
        s->p = nullptr;
    }
}

// 0x10005530 CString copy ctor: len from the source, its text copied
CString* fn_10005530(CString* s, const CString* src) {
    s->p = nullptr;
    s->len = src->len;
    s->vtbl = kVtCString;
    s->p = (char*)std::malloc(s->len + 1);
    std::memcpy(s->p, src->p, std::strlen(src->p) + 1);
    return s;
}

// 0x10005590 CString::operator=(char*)
void fn_10005590(CString* s, const char* src) {
    std::free(s->p);
    s->len = (uint32_t)std::strlen(src);
    s->p = dupMalloc(src);
}

// 0x100055f0 CString scalar deleting dtor (vtbl 0x1003d220 slot 0)
CString* fn_100055f0(CString* s, uint8_t flags) {
    fn_10009120(s);
    if (flags & 1) delete s;
    return s;
}

// 0x1000a120 CString::operator=(CString)
void fn_1000a120(CString* s, const CString* src) {
    if (s == src) return;
    std::free(s->p);
    s->len = src->len;
    s->p = (char*)std::malloc(s->len + 1);
    std::memcpy(s->p, src->p, std::strlen(src->p) + 1);
}

// 0x10009150: every ch removed (the copy runs over the terminating zero too), len = strlen; returns the count
int32_t fn_10009150(CString* s, char ch) {
    int32_t n = 0;
    const uint32_t len = s->len;
    if (len == 0) return 0;
    for (uint32_t i = 0; i < len; i++)
        if (s->p[i] == ch) n++;
    if (n == 0) return 0;
    char* d = (char*)std::malloc(len - n + 1);
    char* o = d;
    for (uint32_t i = 0; i <= s->len; i++)
        if (s->p[i] != ch) *o++ = s->p[i];
    std::free(s->p);
    s->p = d;
    s->len = (uint32_t)std::strlen(d);
    return n;
}

// 0x100091e0: the index of ch from start, or -1
uint32_t fn_100091e0(const CString* s, char ch, uint32_t start) {
    for (uint32_t i = start; i < s->len; i++)
        if (s->p[i] == ch) return i;
    return 0xffffffffu;
}

// 0x10009210 substr(start, count): count -1 or past the end runs to the end (the end is start + count in 32 bits,
// so a wrapped one gives ""); start at or past the end, or count 0, gives ""
CString* fn_10009210(const CString* s, CString* out, uint32_t start, int32_t count) {
    const uint32_t len = s->len;
    if (start < len && count != 0) {
        uint32_t end = start + (uint32_t)count;
        if (count == -1 || len < end) end = len;
        uint32_t n = 0;
        char* acc = (char*)std::malloc(1);
        acc[0] = 0;
        for (uint32_t i = start; i < end; i++) {
            char* d = (char*)std::malloc(n + 2);
            std::memcpy(d, acc, n + 1);
            d[n] = s->p[i];
            d[n + 1] = 0;
            std::free(acc);
            acc = d;
            n++;
        }
        out->len = n;
        out->p = nullptr;
        out->vtbl = kVtCString;
        out->p = dupMalloc(acc);
        std::free(acc);
        return out;
    }
    out->vtbl = kVtCString;
    out->len = 0;
    out->p = dupMalloc("");
    return out;
}

// 0x100093a0: // comments (to the next \n or \r, which stays) and /* */ comments removed. the character right after
// a "*/" is always kept; "/*/" closes at once
void fn_100093a0(CString* s) {
    uint32_t size = 1;  // the output's length plus its zero
    uint32_t outLen = 0;
    char* out = dupMalloc("");
    auto append = [&](char c) {
        char* d = (char*)std::malloc(size + 1);
        std::memcpy(d, out, std::strlen(out) + 1);
        d[size - 1] = c;
        d[size] = 0;
        std::free(out);
        outLen = size;
        size++;
        out = d;
    };
    int state = 0;
    uint32_t len = s->len;
    uint32_t i = 0, i1 = 1;
    if (len != 0) {
        do {
            const char* p = s->p;
            if (state == 0) {
                if (len <= i1 || p[i] != '/') append(p[i]);
                else if (p[i + 1] == '/') state = 1;
                else if (p[i + 1] == '*') state = 2;
                else append(p[i]);
            } else if (state == 1) {
                if (p[i] == '\n' || p[i] == '\r') {
                    state = 0;
                    append(p[i]);
                }
            } else if (state == 2 && i1 < len && p[i] == '*' && p[i + 1] == '/') {
                i += 2;
                i1 += 2;
                state = 0;
                if (i == len) break;
                append(p[i]);
            }
            len = s->len;
            i++;
            i1++;
        } while (i < len);
    }
    std::free(s->p);
    s->len = outLen;
    s->p = dupMalloc(out);
    std::free(out);
}

// ---- Arg (0xc, vtbl 0x1003d274) and Cmd (0x24, vtbl 0x1003d288) ----

// 0x1000a460 Arg ctor
static void fn_1000a460(Arg* a) {
    a->v.s = nullptr;
    a->type = 0;
    a->vtbl = kVtArg;
}

// 0x10006900 Arg dtor: the string freed for type 2
static void fn_10006900(Arg* a) {
    a->vtbl = kVtArg;
    if (a->type == 2 && a->v.s) delete[] a->v.s;
}

// 0x10006890 Arg vector-deleting dtor (vtbl 0x1003d274 slot 0)
static void fn_10006890(Arg* a, int32_t count, uint8_t flags) {
    if (flags & 2) {
        for (int32_t i = count - 1; i >= 0; i--) fn_10006900(&a[i]);
        if (flags & 1) delete[] a;
        return;
    }
    fn_10006900(a);
    if (flags & 1) delete a;
}

static Arg* newArgs(int32_t n) {
    Arg* a = new Arg[(size_t)n];
    for (int32_t i = 0; i < n; i++) fn_1000a460(&a[i]);
    return a;
}

// the copy of one Arg into a constructed slot the dll inlines: the slot's value freed when non-zero (whatever its
// type), then the type, and the value (a string copied)
static void argAssign(Arg* d, const Arg* s) {
    if (d->v.s) {
        if (d->type == 2) delete[] d->v.s;
        d->v.s = nullptr;
    }
    d->type = s->type;
    if (s->type == 0 || s->type == 1) d->v = s->v;
    else if (s->type == 2) d->v.s = dupNew(s->v.s);
}

// 0x1000a480 IVector<Arg>::Reserve
static void fn_1000a480(IVector<Arg>* v, int32_t n) {
    if (v->cap == 0) {
        v->data = newArgs(n);
    } else {
        if (n < v->cap) return;
        Arg* a = newArgs(n);
        for (int32_t i = 0; i < v->count; i++)
            if (&a[i] != &v->data[i]) argAssign(&a[i], &v->data[i]);
        if (v->data) fn_10006890(v->data, v->cap, 3);
        v->data = a;
    }
    v->cap = n;
}

// 0x1000a180 IVector<Arg>::Push
static void fn_1000a180(IVector<Arg>* v, const Arg* a) {
    if (v->cap == v->count || v->cap == v->count + 1) fn_1000a480(v, v->cap == 0 ? 10 : v->cap * 2);
    Arg* d = &v->data[v->count++];
    if (d != a) argAssign(d, a);
}

// 0x1000a2d0 IVector<Arg>::operator=
static void fn_1000a2d0(IVector<Arg>* d, const IVector<Arg>* s) {
    if (d == s) return;
    d->count = s->count;
    d->cap = s->cap;
    if (d->cap == 0) {
        d->data = nullptr;
        return;
    }
    d->data = newArgs(d->cap);
    for (int32_t i = 0; i < d->count; i++) argAssign(&d->data[i], &s->data[i]);
}

// 0x10006c50 IVector<Arg> scalar deleting dtor (vtbl 0x1003d28c slot 0)
static void fn_10006c50(IVector<Arg>* v, uint8_t flags) {
    v->vtbl = kVtVecArg;
    if (v->data) fn_10006890(v->data, v->cap, 3);
    v->data = nullptr;
    if (flags & 1) delete v;
}

// 0x10006bc0 Cmd ctor
static void fn_10006bc0(Cmd* c) {
    fn_100090f0(&c->name);
    c->args = {kVtVecArg, 0, 0, nullptr};
    c->vtbl = kVtCmd;
}

// 0x10006bf0 Cmd dtor
static void fn_10006bf0(Cmd* c) {
    c->vtbl = kVtCmd;
    c->args.vtbl = kVtVecArg;
    if (c->args.data) fn_10006890(c->args.data, c->args.cap, 3);
    c->args.data = nullptr;
    fn_10009120(&c->name);
}

// 0x1000a940 Cmd vector-deleting dtor (vtbl 0x1003d288 slot 0)
static void fn_1000a940(Cmd* c, int32_t count, uint8_t flags) {
    if (flags & 2) {
        for (int32_t i = count - 1; i >= 0; i--) fn_10006bf0(&c[i]);
        if (flags & 1) delete[] c;
        return;
    }
    fn_10006bf0(c);
    if (flags & 1) delete c;
}

static Cmd* newCmds(int32_t n) {
    Cmd* a = new Cmd[(size_t)n];
    for (int32_t i = 0; i < n; i++) fn_10006bc0(&a[i]);
    return a;
}

// 0x1000a260 Cmd::operator=: name, args, +0x20
static void fn_1000a260(Cmd* d, const Cmd* s) {
    if (&d->name != &s->name) {
        std::free(d->name.p);
        d->name.len = s->name.len;
        d->name.p = (char*)std::malloc(d->name.len + 1);
        std::memcpy(d->name.p, s->name.p, std::strlen(s->name.p) + 1);
    }
    fn_1000a2d0(&d->args, &s->args);
    d->f20 = s->f20;
}

// 0x1000a650 IVector<Cmd>::Reserve
static void fn_1000a650(IVector<Cmd>* v, int32_t n) {
    if (v->cap == 0) {
        v->data = newCmds(n);
    } else {
        if (n < v->cap) return;
        Cmd* a = newCmds(n);
        for (int32_t i = 0; i < v->count; i++) fn_1000a260(&a[i], &v->data[i]);
        if (v->data) fn_1000a940(v->data, v->cap, 3);
        v->data = a;
    }
    v->cap = n;
}

// 0x10006350 IVector<Cmd> scalar deleting dtor (vtbl 0x1003d210 slot 0)
static void fn_10006350(IVector<Cmd>* v, uint8_t flags) {
    v->vtbl = kVtVecCmd;
    if (v->data) fn_1000a940(v->data, v->cap, 3);
    v->data = nullptr;
    if (flags & 1) delete v;
}

// 0x100062c0 IVector<Cmd>::dtor. reached, EH only: reached only through the unwind funclet 0x1003c971 of 0x100048f0's eh map
static void fn_100062c0(IVector<Cmd>* v) {
    v->vtbl = kVtVecCmd;
    if (v->data) fn_1000a940(v->data, v->cap, 3);
    v->data = nullptr;
}

// 0x10009db0 one statement name(args); (the CString by value, consumed): without '(' or ')' it is dropped (0).
// args = substr(after '(', len - lp - 3), split on ',': digits only an int, digits and '.' a float (atof stored as a
// float), anything else a string; an empty trailing token is dropped
static int32_t fn_10009db0(CString s, Cmd* cmd) {
    const uint32_t lp = fn_100091e0(&s, '(', 0);
    const uint32_t rp = fn_100091e0(&s, ')', 0);
    if (lp == 0xffffffffu || rp == 0xffffffffu) {
        fn_10009120(&s);
        return 0;
    }
    CString t;
    fn_10009210(&s, &t, 0, (int32_t)lp);
    std::free(cmd->name.p);
    cmd->name.len = (uint32_t)std::strlen(t.p);
    cmd->name.p = dupMalloc(t.p);
    fn_10009120(&t);
    if (rp == lp + 1) {
        fn_10009120(&s);
        return 1;
    }
    fn_10009210(&s, &t, lp + 1, (int32_t)(s.len - lp - 3));
    fn_1000a120(&s, &t);
    fn_10009120(&t);
    while (s.len != 0) {
        const uint32_t c = fn_100091e0(&s, ',', 0);
        CString tok;
        fn_10009210(&s, &tok, 0, (int32_t)c);
        int32_t type = 0;
        for (uint32_t i = 0; i < tok.len; i++) {
            const signed char ch = (signed char)tok.p[i];
            if (ch < '0' || '9' < ch) {
                if (ch != '.') {
                    type = 2;
                    break;
                }
                type = 1;
            }
        }
        Arg a;
        a.vtbl = kVtArg;
        a.v.s = nullptr;
        a.type = type;
        if (type == 0) a.v.i = crtAtoi()(tok.p);
        else if (type == 1) a.v.f = (fR)crtAtof()(tok.p);
        else a.v.s = dupNew(tok.p);
        fn_1000a180(&cmd->args, &a);
        if (c == 0xffffffffu) {
            fn_10006900(&a);
            fn_10009120(&tok);
            break;
        }
        CString rest;
        fn_10009210(&s, &rest, c + 1, (int32_t)s.len);
        if (&s != &rest) fn_1000a120(&s, &rest);
        fn_10009120(&rest);
        fn_10006900(&a);
        fn_10009120(&tok);
    }
    fn_10009120(&s);
    return 1;
}

// 0x10009bd0 the statements: up to and with each ';', parsed and appended; text after the last ';' is ignored
static int32_t fn_10009bd0(CString s, IVector<Cmd>* out) {
    uint32_t pos = fn_100091e0(&s, ';', 0);
    if ((int32_t)pos > -1) {
        do {
            Cmd tmp;
            fn_10006bc0(&tmp);
            CString stmt;
            fn_10009210(&s, &stmt, 0, (int32_t)(pos + 1));
            if (fn_10009db0(stmt, &tmp)) {
                const int32_t c = out->cap;
                if (c == out->count || c == out->count + 1) {
                    if (c == 0) {
                        out->data = newCmds(10);
                        out->cap = 10;
                    } else {
                        fn_1000a650(out, c * 2);
                    }
                }
                const int32_t k = out->count++;
                fn_1000a260(&out->data[k], &tmp);
            }
            CString rest;
            fn_10009210(&s, &rest, pos + 1, (int32_t)s.len);
            if (&s != &rest) fn_1000a120(&s, &rest);
            fn_10009120(&rest);
            fn_10006bf0(&tmp);
            pos = fn_100091e0(&s, ';', 0);
        } while (pos < 0x80000000u);
    }
    fn_10009120(&s);
    return 1;
}

// 0x10009a70 the lines: the '\n' search result is discarded (0x10009abd..0x10009ac1 take the length instead), so
// the whole text goes to 0x10009bd0 at once and the loop ends
static int32_t fn_10009a70(CString s, IVector<Cmd>* out) {
    for (;;) {
        if (s.len == 0) {
            fn_10009120(&s);
            return 1;
        }
        (void)fn_100091e0(&s, '\n', 0);
        const uint32_t n = s.len;
        CString sub;
        fn_10009210(&s, &sub, 0, (int32_t)n);
        fn_10009bd0(sub, out);
        if ((int32_t)n < (int32_t)s.len) {
            CString rest;
            fn_10009210(&s, &rest, n + 1, (int32_t)s.len);
            if (&s != &rest) fn_1000a120(&s, &rest);
            fn_10009120(&rest);
        } else {
            std::free(s.p);
            s.len = 0;
            s.p = dupMalloc("");
        }
    }
}

// the empty helper object (vtbl 0x1003d520) 0x100048f0 keeps on its stack
static void fn_10009a30(uint32_t* o) { *o = kVtHelper; }                  // 0x10009a30 ctor
static void fn_10009a60(uint32_t* o) { *o = kVtHelper; }                  // 0x10009a60 dtor
uint32_t* fn_10009a40(uint32_t* o, uint8_t flags) {                       // 0x10009a40 scalar deleting dtor
    *o = kVtHelper;
    if (flags & 1) delete o;
    return o;
}

// 0x1000a9a0: returns 1 (called by the crt entry 0x1003c679 at 0x1003c6c4)
int32_t fn_1000a9a0() { return 1; }

// ---- Property (0x10, vtbl 0x1003d224) ----

// 0x10005a20 SetType: a new type frees the value (types 0..2), anything outside 0..2 becomes 0; 0 and 1 get 4 new
// bytes, 2 a null string
static void fn_10005a20(Property* p, int32_t t) {
    const int32_t old = p->type;
    if (t == old) return;
    if (p->value && (old == 2 || old == 0 || old == 1)) {
        if (old == 2) delete[] (char*)p->value;
        else delete (uint32_t*)p->value;
    }
    p->type = t;
    if (t != 0 && t != 1 && t != 2) p->type = 0;
    if (p->type == 0 || p->type == 1) p->value = new uint32_t(0);
    else if (p->type == 2) p->value = nullptr;
}

// 0x10005940 Property default ctor: "NEW PROPERTY", type 0 with 4 new bytes
static void fn_10005940(Property* p) {
    p->name = nullptr;
    p->type = -1;
    p->value = nullptr;
    p->vtbl = kVtProperty;
    p->name = dupNew("NEW PROPERTY");
    fn_10005a20(p, 0);
}

static void freeValue(Property* p) {
    if (p->value && (p->type == 2 || p->type == 0 || p->type == 1)) {
        if (p->type == 2) delete[] (char*)p->value;
        else delete (uint32_t*)p->value;
    }
    p->value = nullptr;
}

// 0x100059e0 Property dtor
static void fn_100059e0(Property* p) {
    p->vtbl = kVtProperty;
    freeValue(p);
    delete[] p->name;
    p->name = nullptr;
}

// 0x10006800 Property vector-deleting dtor (vtbl 0x1003d224 slot 0)
static void fn_10006800(Property* p, int32_t count, uint8_t flags) {
    if (flags & 2) {
        for (int32_t i = count - 1; i >= 0; i--) fn_100059e0(&p[i]);
        if (flags & 1) delete[] p;
        return;
    }
    fn_100059e0(p);
    if (flags & 1) delete p;
}

// 0x10005aa0 Property::operator=: name, type, value (a string copied; the source's string must be there)
static void fn_10005aa0(Property* d, const Property* s) {
    if (d == s) return;
    const char* n = s->name;
    delete[] d->name;
    d->name = dupNew(n);
    fn_10005a20(d, s->type);
    if (d->type == 0 || d->type == 1) {
        *(uint32_t*)d->value = *(const uint32_t*)s->value;
    } else if (d->type == 2) {
        if (d->value) delete[] (char*)d->value;
        if (!s->value) crash("0x10005aa0 (strlen of a null string value)");
        d->value = dupNew((const char*)s->value);
    }
}

static Property* newProps(int32_t n) {
    Property* a = new Property[(size_t)n];
    for (int32_t i = 0; i < n; i++) fn_10005940(&a[i]);
    return a;
}

// 0x10006280 IVector<Property>::ctor
static void fn_10006280(IVector<Property>* v) { *v = {kVtVecProperty, 0, 0, nullptr}; }

// 0x100062a0 IVector<Property>::dtor
static void fn_100062a0(IVector<Property>* v) {
    v->vtbl = kVtVecProperty;
    if (v->data) fn_10006800(v->data, v->cap, 3);
    v->data = nullptr;
}

// 0x10006320 IVector<Property> scalar deleting dtor (vtbl 0x1003d1b0 slot 0)
static void fn_10006320(IVector<Property>* v, uint8_t flags) {
    fn_100062a0(v);
    if (flags & 1) delete v;
}

// 0x100063e0 IVector<Property>::Reserve
static void fn_100063e0(IVector<Property>* v, int32_t n) {
    if (v->cap == 0) {
        v->data = newProps(n);
    } else {
        if (n < v->cap) return;
        Property* a = newProps(n);
        for (int32_t i = 0; i < v->count; i++) fn_10005aa0(&a[i], &v->data[i]);
        if (v->data) fn_10006800(v->data, v->cap, 3);
        v->data = a;
    }
    v->cap = n;
}

// 0x10004040 the property block's vector dtor (+0x2c). reached, EH only: reached only through the unwind funclet 0x1003c950 of the
// loader's eh map
static void fn_10004040(PropBlock* b) { fn_100062a0(&b->props); }

// a zero-ended string read a byte at a time into a 256-byte stack buffer with no bound. a byte fread cannot read is
// left as the buffer had it; past 256 bytes the original overruns its frame
static void readCString(std::FILE* f, char* buf, const char* where) {
    int i = 0;
    for (;;) {
        if (i >= 256) crash(where);
        std::fread(&buf[i], 1, 1, f);
        if (buf[i++] == 0) break;
    }
}

static bool eof(std::FILE* f) { return std::feof(f) != 0; }

// 0x10005610 the property block: id, type, position, rotation, size, then count x {name, vtype, value}: 0/1 four
// bytes, 2 a string, any other vtype taken as 0
int32_t fn_10005610(std::FILE* f, PropBlock* b) {
    std::fread(&b->id, 4, 1, f);
    std::fread(&b->type, 4, 1, f);
    std::fread(b->pos, 12, 1, f);
    std::fread(b->rot, 12, 1, f);
    std::fread(b->size, 12, 1, f);
    uint32_t count = 0;
    std::fread(&count, 4, 1, f);
    char buf[256] = {};
    for (uint32_t i = 0; i < count; i++) {
        Property* p = new Property;
        p->name = nullptr;
        p->type = -1;
        p->value = nullptr;
        p->vtbl = kVtProperty;
        p->name = dupNew("NEW PROPERTY");
        fn_10005a20(p, 0);
        readCString(f, buf, "0x10005610 (a property name past its 256-byte buffer)");
        delete[] p->name;
        p->name = dupNew(buf);
        int32_t vtype = 0;
        std::fread(&vtype, 4, 1, f);
        fn_10005a20(p, vtype);
        if (p->type == 0 || p->type == 1) {
            std::fread(p->value, 4, 1, f);
        } else if (p->type == 2) {
            readCString(f, buf, "0x10005610 (a property string past its 256-byte buffer)");
            delete[] (char*)p->value;
            p->value = dupNew(buf);
        }
        const int32_t c = b->props.cap;
        if (c == b->props.count || c == b->props.count + 1) {
            if (c == 0) {
                b->props.data = newProps(10);
                b->props.cap = 10;
            } else {
                fn_100063e0(&b->props, c * 2);
            }
        }
        const int32_t k = b->props.count++;
        fn_10005aa0(&b->props.data[k], p);
        fn_10006800(p, 1, 1);
    }
    return 0;
}

// ---- the loader's node and edge vectors ----

// 0x10004010 Node16::operator=: xyz unless self, then the tag
static void fn_10004010(Node16* d, const Node16* s) {
    if (s != d) {
        d->pos[0] = s->pos[0];
        d->pos[1] = s->pos[1];
        d->pos[2] = s->pos[2];
    }
    d->tag = s->tag;
}

// 0x10006640 IVector<Node16>::Reserve
static void fn_10006640(IVector<Node16>* v, int32_t n) {
    if (v->cap == 0) {
        v->data = new Node16[(size_t)n];
        v->cap = n;
    } else if (v->cap <= n) {
        Node16* a = new Node16[(size_t)n];
        for (int32_t i = 0; i < v->count; i++) a[i] = v->data[i];
        delete[] v->data;
        v->data = a;
        v->cap = n;
    }
}

// 0x10006710 IVector<Edge>::Reserve: new slots (0, 0, 3)
static void fn_10006710(IVector<Edge>* v, int32_t n) {
    if (v->cap == 0) {
        Edge* a = new Edge[(size_t)n];
        for (int32_t i = 0; i < n; i++) a[i] = {0, 0, 3};
        v->data = a;
        v->cap = n;
    } else if (v->cap <= n) {
        Edge* a = new Edge[(size_t)n];
        for (int32_t i = 0; i < n; i++) a[i] = {0, 0, 3};
        for (int32_t i = 0; i < v->count; i++) a[i] = v->data[i];
        delete[] v->data;
        v->data = a;
        v->cap = n;
    }
}

// 0x100062e0 IVector<Node16>::dtor and 0x10006300 IVector<Edge>::dtor. reached, EH only: reached only through the unwind funclets
// 0x1003c908/0x1003c913 of the mesh readers' eh maps
static void fn_100062e0(IVector<Node16>* v) {
    v->vtbl = kVtVecNode16;
    delete[] v->data;
    v->data = nullptr;
}
static void fn_10006300(IVector<Edge>* v) {
    v->vtbl = kVtVecEdge;
    delete[] v->data;
    v->data = nullptr;
}
// 0x10006380 / 0x100063b0 their scalar deleting dtors
void fn_10006380(IVector<Node16>* v, uint8_t flags) {
    fn_100062e0(v);
    if (flags & 1) delete v;
}
void fn_100063b0(IVector<Edge>* v, uint8_t flags) {
    fn_10006300(v);
    if (flags & 1) delete v;
}

static void pushNode(IVector<Node16>* v, const Node16* n) {
    if (v->cap == v->count || v->cap == v->count + 1) fn_10006640(v, v->cap == 0 ? 10 : v->cap * 2);
    fn_10004010(&v->data[v->count++], n);
}
static void pushEdge(IVector<Edge>* v, const Edge* e) {
    if (v->cap == v->count || v->cap == v->count + 1) fn_10006710(v, v->cap == 0 ? 10 : v->cap * 2);
    v->data[v->count++] = *e;
}

// ---- the chunk readers ----

// 0x10003a00 mesh chunk v2: meshId, nn, ne, 12-byte nodes (tag 0), 12-byte edges. an edge count of 0 or eof after the
// counts, or eof after any record, gives E_FAIL. unreachable in riwc ([S-sekver]: every shipped .sek is version 4)
int32_t fn_10003a00(World* w, std::FILE* f) {
    IVector<Node16> nodes{kVtVecNode16, 0, 0, nullptr};
    uint32_t meshId = 0, nn = 0, ne = 0;
    std::fread(&meshId, 4, 1, f);
    std::fread(&nn, 4, 1, f);
    if (eof(f) || (std::fread(&ne, 4, 1, f), ne == 0) || eof(f)) {
        fn_100062e0(&nodes);
        return kEFail;
    }
    for (uint32_t i = 0; i < nn; i++) {
        fR r[3] = {0, 0, 0};
        std::fread(r, 12, 1, f);
        Node16 n{{r[0], r[1], r[2]}, 0};
        if (nodes.cap == nodes.count || nodes.cap == nodes.count + 1)
            fn_10006640(&nodes, nodes.cap == 0 ? 10 : nodes.cap * 2);
        Node16* d = &nodes.data[nodes.count++];
        fn_10001000(d->pos, n.pos);
        d->tag = n.tag;
        if (eof(f)) {
            fn_100062e0(&nodes);
            return kEFail;
        }
    }
    IVector<Edge> edges{kVtVecEdge, 0, 0, nullptr};
    Edge e{0, 0, 3};
    for (uint32_t i = 0; i < ne; i++) {
        std::fread(&e, 12, 1, f);
        pushEdge(&edges, &e);
        if (eof(f)) {
            fn_10006300(&edges);
            fn_100062e0(&nodes);
            return kEFail;
        }
    }
    fn_10001c40(&w->meshes, meshId, &nodes, &edges);
    fn_10006300(&edges);
    fn_100062e0(&nodes);
    return 0;
}

// 0x10003cd0 mesh chunk v3: property block (meshId = block.id), nn, ne, 12-byte nodes (tag 0), edges as two u32
// with flags 3. unreachable in riwc ([S-sekver] via 0x10005be0)
int32_t fn_10003cd0(World* w, std::FILE* f) {
    PropBlock b;
    fn_10006280(&b.props);
    IVector<Node16> nodes{kVtVecNode16, 0, 0, nullptr};
    fn_10005610(f, &b);
    uint32_t nn = 0, ne = 0;
    std::fread(&nn, 4, 1, f);
    if (eof(f) || (std::fread(&ne, 4, 1, f), ne == 0) || eof(f)) {
        fn_100062e0(&nodes);
        fn_100062a0(&b.props);
        return kEFail;
    }
    for (uint32_t i = 0; i < nn; i++) {
        fR r[3] = {0, 0, 0};
        std::fread(r, 12, 1, f);
        const Node16 n{{r[0], r[1], r[2]}, 0};
        pushNode(&nodes, &n);
        if (eof(f)) {
            fn_100062e0(&nodes);
            fn_100062a0(&b.props);
            return kEFail;
        }
    }
    IVector<Edge> edges{kVtVecEdge, 0, 0, nullptr};
    for (uint32_t i = 0; i < ne; i++) {
        uint32_t from = 0, to = 0;
        std::fread(&from, 4, 1, f);
        std::fread(&to, 4, 1, f);
        const Edge e{from, to, 3};
        pushEdge(&edges, &e);
        if (eof(f)) {
            fn_10006300(&edges);
            fn_100062e0(&nodes);
            fn_100062a0(&b.props);
            return kEFail;
        }
    }
    fn_10001c40(&w->meshes, b.id, &nodes, &edges);
    fn_10006300(&edges);
    fn_100062e0(&nodes);
    fn_100062a0(&b.props);
    return 0;
}

// 0x10004060 mesh chunk v4: property block, nn, ne, 16-byte nodes (xyz and the tag), 12-byte edges
int32_t fn_10004060(World* w, std::FILE* f) {
    PropBlock b;
    fn_10006280(&b.props);
    IVector<Node16> nodes{kVtVecNode16, 0, 0, nullptr};
    fn_10005610(f, &b);
    uint32_t nn = 0, ne = 0;
    std::fread(&nn, 4, 1, f);
    if (eof(f) || (std::fread(&ne, 4, 1, f), ne == 0) || eof(f)) {
        fn_100062e0(&nodes);
        fn_100062a0(&b.props);
        return kEFail;
    }
    Node16 r{{0, 0, 0}, 0};
    for (uint32_t i = 0; i < nn; i++) {
        std::fread(&r, 16, 1, f);
        pushNode(&nodes, &r);
        if (eof(f)) {
            fn_100062e0(&nodes);
            fn_100062a0(&b.props);
            return kEFail;
        }
    }
    IVector<Edge> edges{kVtVecEdge, 0, 0, nullptr};
    Edge e{0, 0, 3};
    for (uint32_t i = 0; i < ne; i++) {
        std::fread(&e, 12, 1, f);
        pushEdge(&edges, &e);
        if (eof(f)) {
            fn_10006300(&edges);
            fn_100062e0(&nodes);
            fn_100062a0(&b.props);
            return kEFail;
        }
    }
    fn_10001c40(&w->meshes, b.id, &nodes, &edges);
    fn_10006300(&edges);
    fn_100062e0(&nodes);
    fn_100062a0(&b.props);
    return 0;
}

// the triangles of an object chunk: ntri x {material string, 3 x 32-byte vertex records (only the first three floats
// of each used), and in v4 12 more bytes}, then the buffer [u32 3*ntri][9*ntri floats] the factory's type 3 takes
static fR* readTriangles(std::FILE* f, uint32_t ntri, bool v4, const char* where) {
    fR* tmp = new fR[(size_t)ntri * 9];
    char name[256] = {};
    fR rec[24] = {};
    uint8_t tail[12] = {};
    fR* o = tmp;
    for (uint32_t i = 0; i < ntri; i++) {
        readCString(f, name, where);
        std::fread(rec, 0x20, 3, f);
        o[0] = rec[0];
        o[1] = rec[1];
        o[2] = rec[2];
        o[3] = rec[8];
        o[4] = rec[9];
        o[5] = rec[10];
        o[6] = rec[16];
        o[7] = rec[17];
        o[8] = rec[18];
        o += 9;
        if (v4) std::fread(tail, 12, 1, f);
    }
    return tmp;
}
static uint32_t* triangleBuffer(fR* tmp, uint32_t ntri) {
    // ntri * 0x6c + 4 bytes, three times what the floats need
    uint32_t* buf = new uint32_t[(size_t)ntri * 27 + 1];
    buf[0] = ntri * 3;
    std::memcpy(buf + 1, tmp, (size_t)ntri * 9 * 4);
    delete[] tmp;
    return buf;
}

// 0x10004560 object chunk v2: id, ntri, triangles -> a static trimesh; returns the id or E_FAIL. unreachable in riwc
// ([S-sekver])
int32_t fn_10004560(std::FILE* f) {
    uint32_t id = 0, ntri = 0;
    std::fread(&id, 4, 1, f);
    std::fread(&ntri, 4, 1, f);
    fR* tmp = readTriangles(f, ntri, false, "0x10004560 (a material name past its 256-byte buffer)");
    uint32_t* buf = triangleBuffer(tmp, ntri);
    Entity* e = fn_100074e0(id, 1.0f, -1.0f, 0.0f, 0, 0, 0.0f, 0, 3, reinterpret_cast<const fR*>(buf));
    const int32_t r = e ? (int32_t)id : kEFail;
    delete[] buf;
    return r;
}

// 0x100046f0 object chunk v3: property block, a u32 (returned on success), ntri, triangles -> a trimesh with the
// block's id. unreachable in riwc ([S-sekver] via 0x10005be0)
int32_t fn_100046f0(std::FILE* f) {
    PropBlock b;
    fn_10006280(&b.props);
    fn_10005610(f, &b);
    uint32_t ret = 0, ntri = 0;
    std::fread(&ret, 4, 1, f);
    std::fread(&ntri, 4, 1, f);
    fR* tmp = readTriangles(f, ntri, false, "0x100046f0 (a material name past its 256-byte buffer)");
    uint32_t* buf = triangleBuffer(tmp, ntri);
    Entity* e = fn_100074e0(b.id, 1.0f, -1.0f, 0.0f, 0, 0, 0.0f, 0, 3, reinterpret_cast<const fR*>(buf));
    const int32_t r = e ? (int32_t)ret : kEFail;
    delete[] buf;
    fn_100062a0(&b.props);
    return r;
}

// the number one argument of a keyword gives: int as float, float as is, string through atof, else 0
static fR argFloat(const Arg& a) {
    if (a.type == 0) return (fR)a.v.i;
    if (a.type == 1) return a.v.f;
    if (a.type == 2) return (fR)crtAtof()(a.v.s);
    return 0.0f;
}

// the last statement named `name` (strcmp from the end); null when there is none
static Cmd* lastCmd(IVector<Cmd>& cmds, const char* name) {
    for (int32_t i = cmds.count - 1; i >= 0; i--)
        if (std::strcmp(cmds.data[i].name.p, name) == 0) return &cmds.data[i];
    return nullptr;
}

// the entityDef value as a char*: a string property's text; an int or float property's 4 bytes read as text (the
// dll does no type check), which runs off the 4-byte block when they hold no zero
static const char* propText(const Property& p) {
    if (p.type == 2) return (const char*)p.value;
    const char* b = (const char*)p.value;
    for (int i = 0; i < 4; i++)
        if (b[i] == 0) return b;
    crash("0x100048f0 (entityDef read as text past its 4-byte value)");
}

// 0x100048f0 object chunk v4: property block; block.type 3 is an entity from the entityDef text (sphere by default,
// mass 1, mu -1 (+inf), the rest 0, limits +-100000); then always a u32, ntri and the triangles (with 12 more bytes
// each), dropped for an entity, else a static trimesh with the block's id
int32_t fn_100048f0(std::FILE* f) {
    PropBlock b;
    b.props = {kVtVecProperty, 0, 0, nullptr};
    int32_t ret = 0;
    fn_10005610(f, &b);
    if (b.type == 3) {
        int32_t geomType = 2;
        fR mass = 1.0f;
        fR mu = -1.0f;
        fR friction = 0.0f;
        fR bounce = 0.0f;
        fR bounceVel = 0.0f;
        fR maxVel = 0.0f;
        fR lmin[3] = {-100000.0f, -100000.0f, -100000.0f};
        fR lmax[3] = {100000.0f, 100000.0f, 100000.0f};
        CString text;
        fn_100090f0(&text);
        for (int32_t i = 0; i < b.props.count; i++) {
            if (std::strcmp(b.props.data[i].name, "entityDef") == 0) {
                fn_10005590(&text, propText(b.props.data[i]));
                break;
            }
        }
        fn_100093a0(&text);
        fn_10009150(&text, ' ');
        fn_10009150(&text, '\t');
        fn_10009150(&text, '\n');
        fn_10009150(&text, '\r');
        if (text.len != 0) {
            uint32_t helper = 0;
            fn_10009a30(&helper);
            IVector<Cmd> cmds{kVtVecCmd, 0, 0, nullptr};
            CString copy;
            fn_10005530(&copy, &text);
            fn_10009a70(copy, &cmds);
            if (Cmd* c = lastCmd(cmds, "geomType")) {
                if (c->args.count == 1) {
                    const char* s = c->args.data[0].type == 2 ? c->args.data[0].v.s : nullptr;
                    if (!s) crash("0x100048f0 (geomType's strcmp through a null pointer)");
                    if (std::strcmp(s, "box") == 0) geomType = 0;
                    else if (std::strcmp(s, "cylinder") == 0) geomType = 1;
                }
            }
            auto one = [&](const char* name, fR& out) {
                if (Cmd* c = lastCmd(cmds, name))
                    if (c->args.count == 1) out = argFloat(c->args.data[0]);
            };
            one("mass", mass);
            one("mu", mu);
            one("friction", friction);
            one("bounce", bounce);
            one("bounceVel", bounceVel);
            one("maxVel", maxVel);
            if (Cmd* c = lastCmd(cmds, "limit")) {
                if (c->args.count == 6) {
                    lmin[0] = argFloat(c->args.data[0]);
                    lmin[1] = argFloat(c->args.data[1]);
                    lmin[2] = argFloat(c->args.data[2]);
                    lmax[0] = argFloat(c->args.data[3]);
                    lmax[1] = argFloat(c->args.data[4]);
                    lmax[2] = argFloat(c->args.data[5]);
                }
            }
            if (cmds.data) fn_1000a940(cmds.data, cmds.cap, 3);
            cmds.data = nullptr;
            fn_10009a60(&helper);
        }
        Entity* e = fn_100074e0(b.id, mass, mu, friction, bounce, bounceVel, maxVel, 1, geomType, b.size);
        if (!e) {
            ret = kEFail;
        } else {
            Entity* o = lookup(b.id);
            if (!o) crash("0x100048f0 (vt +0x1c through a null object)");
            o->v1c(b.pos);
            o->v88(b.rot[1]);
            o->limitOn = 1;
            if (+lmax != +o->limMax) {
                o->limMax[0] = lmax[0];
                o->limMax[1] = lmax[1];
                o->limMax[2] = lmax[2];
            }
            if (+lmin != +o->limMin) {
                o->limMin[0] = lmin[0];
                o->limMin[1] = lmin[1];
                o->limMin[2] = lmin[2];
            }
            const fR* z = g().zero;
            if (c3(o->limMax[0], z[0]) && c3(o->limMax[1], z[1]) && c3(o->limMax[2], z[2]) &&
                fn_100054f0(o->limMin, z))
                o->limitOn = 0;
            else
                o->limitOn = 1;
        }
        fn_10009120(&text);
    }
    uint32_t unused = 0, ntri = 0;
    std::fread(&unused, 4, 1, f);
    std::fread(&ntri, 4, 1, f);
    fR* tmp = readTriangles(f, ntri, true, "0x100048f0 (a material name past its 256-byte buffer)");
    if (b.type == 3) {
        delete[] tmp;
    } else {
        uint32_t* buf = triangleBuffer(tmp, ntri);
        Entity* e = fn_100074e0(b.id, 1.0f, -1.0f, 0.0f, 0, 0, 0.0f, 0, 3, reinterpret_cast<const fR*>(buf));
        ret = e ? ret : kEFail;
        delete[] buf;
    }
    fn_100062a0(&b.props);
    return ret;
}

// the chunk loop of v3 and v4: count, then per chunk type and size; 1 and 4 to the readers (their results and the
// size ignored), other types skipped by the size
template <class R1, class R4>
static void chunks(World* w, std::FILE* f, R1 read1, R4 read4) {
    int32_t n = 0;
    std::fread(&n, 4, 1, f);
    for (int32_t i = 0; i < n; i++) {
        int32_t type = 0, size = 0;
        std::fread(&type, 4, 1, f);
        std::fread(&size, 4, 1, f);
        if (type == 1) read1(f);
        else if (type == 4) read4(w, f);
        else std::fseek(f, size, SEEK_CUR);
    }
}

// 0x10005be0 version 3: meshes cleared, objects deleted, the chunks. unreachable in riwc ([S-sekver])
int32_t fn_10005be0(World* w, std::FILE* f) {
    fn_10001b60(&w->meshes);
    fn_10001ac0(&w->meshes);
    fn_10007940();
    chunks(w, f, fn_100046f0, fn_10003cd0);
    w->loaded = 1;
    return 0;
}

// 0x10005c90 version 4
int32_t fn_10005c90(World* w, std::FILE* f) {
    fn_10001b60(&w->meshes);
    fn_10001ac0(&w->meshes);
    fn_10007940();
    chunks(w, f, fn_100048f0, fn_10004060);
    w->loaded = 1;
    return 0;
}

// 0x100043a0 Load: the 19-byte header (its first 16 bytes the magic), then a new simulation with gravity
// (0, -9.81, 0) before the version is even looked at; versions 2, 3, 4, else E_FAIL
int32_t fn_100043a0(World* w, const char* path) {
    w->f14 = 0;
    int32_t r = kEFail;
    std::FILE* f = openFile()(path);
    if (!f) return kEFail;
    static const char kMagic[] = "SEKAI81080701915004";
    // the stack buffer; what a short file leaves unread was the stack's
    char buf[20] = {};
    std::fread(buf, 1, std::strlen(kMagic), f);
    buf[19] = 0;
    for (int i = 0; i < 16; i++) {
        if (buf[i] != kMagic[i]) {
            std::fclose(f);
            return r;
        }
    }
    const fR gravity[3] = {0.0f, -9.81f, 0.0f};
    fn_10006d70(gravity);
    // save states: which file the simulation and this world's meshes are of (written, never read here)
    w->sekPath = path;
    g().sekOwner = w;
    char ver[4] = {buf[16], buf[17], buf[18], buf[19]};
    const int v = crtAtoi()(ver);
    if (v == 2) {
        fn_10001b60(&w->meshes);
        fn_10001ac0(&w->meshes);
        int32_t n = 0;
        std::fread(&n, 4, 1, f);
        for (int32_t i = 0; i < n; i++) {
            int32_t type = 0, size = 0;
            std::fread(&type, 4, 1, f);
            std::fread(&size, 4, 1, f);
            if (type == 1) fn_10004560(f);
            else if (type == 4) fn_10003a00(w, f);
            else std::fseek(f, size, SEEK_CUR);
        }
        w->loaded = 1;
        r = 0;
    } else if (v == 3) {
        r = fn_10005be0(w, f);
    } else if (v == 4) {
        r = fn_10005c90(w, f);
    }
    w->sekResult = r;
    std::fclose(f);
    return r;
}

// 0x100039e0 Create: nothing when a load already succeeded
int32_t fn_100039e0(World* w, const char* path) {
    if (w->loaded) return 0;
    return fn_100043a0(w, path);
}

// kept for the record: the eh-only and slot-only functions above are referenced here so the build sees them
void loaderUnused() {
    (void)fn_10004040;
    (void)fn_100062c0;
    (void)fn_10006350;
    (void)fn_10006320;
    (void)fn_10006c50;
}

BLOOMOO_NUM_END
}
