// the dll's gap code no class can be named for (engine/dllgap.h), each from its REA decompile
#include "engine/dllgap.h"

#include "objects/behaviour.h"

namespace bloomoo::engine::dllgap {

uint32_t GapObj::call(int slot, const std::vector<uintptr_t>& args) {
    if (!vt) {
        if (objects::strictMode()) objects::strictCrash("dll gap code: a call through an object with no vtable here");
        return 0;
    }
    return vt(slot, args);
}

namespace {
void refusedWindowCall(const char* where) {
    if (objects::strictMode()) objects::strictCrash(where);
}
// a pointer field read and called through: null is a read through null
GapObj* need(GapObj* o, const char* where) {
    if (!o && objects::strictMode()) objects::strictCrash(where);
    return o;
}
}  // namespace

void windowStyleDisable(void*) { refusedWindowCall("FUN_100124a0 (GetWindowLongA / SetWindowLongA / RedrawWindow)"); }
void windowStyleEnable(void*) { refusedWindowCall("FUN_100124e0 (GetWindowLongA / SetWindowLongA / RedrawWindow)"); }

void listAddOnce(GapObj& self, int listOff, GapObj* g) {
    if (!g) return;
    GapObj* list = need(self.p(listOff), "FUN_10029210 (the list pointer null)");
    if (!list) return;
    if ((int32_t)list->call(0x48, {(uintptr_t)g}) == -1) list->call(0x2c, {(uintptr_t)g});
}

bool listRemoveNotFound(GapObj& self, int listOff, GapObj* g) {
    if (!g) return false;
    GapObj* list = need(self.p(listOff), "FUN_100292f0 (the list pointer null)");
    if (!list) return false;
    if ((int32_t)list->call(0x48, {(uintptr_t)g}) != -1) return false;
    list->call(0x40, {(uintptr_t)g});
    if (GapObj* r = need(self.p(0x10), "FUN_100292f0 (+0x10 null: CRefreshScreen::operator>> through null)"))
        r->removed.push_back(g);
    g->call(0, {1});
    return true;
}

void callWhenState4(GapObj& arg) {
    if (arg.u32(0xc4) == 4) arg.call(0x2c);
}

void recordInit(GapObj& self) {
    self.dw[0] = 0;
    self.wd[8] = 0;
    self.wd[0xa] = 0;
    self.dw[0xc] = 0xffffffffu;
    self.dw[0x10] = 0;
    self.dw[0x14] = 0;
    self.by[0x18] = 0xff;
    self.by[0x19] = 0;
    self.dw[0x1a] = 0;
}

uint32_t get14(const GapObj& self) { return self.u32(0x14); }
uint32_t get4(const GapObj& self) { return self.u32(4); }
uint8_t getByte8(const GapObj& self) { return self.u8(8); }
uint32_t get30(const GapObj& self) { return self.u32(0x30); }

uint32_t tail10vt4c(GapObj& self) {
    GapObj* o = need(self.p(0x10), "FUN_100b1230 (+0x10 null)");
    return o ? o->call(0x4c) : 0;
}
uint32_t tail10vt40(GapObj& self) {
    GapObj* o = need(self.p(0x10), "FUN_100b1270 (+0x10 null)");
    return o ? o->call(0x40) : 0;
}

bool bit0Of0c(const GapObj& self) { return (self.u32(0xc) & 1) != 0; }
void setBit0Of0c(GapObj& self) { self.dw[0xc] = self.u32(0xc) | 1; }
void clearBit0Of0c(GapObj& self) { self.dw[0xc] = self.u32(0xc) & 0xfffffffeu; }

void set3(GapObj& self, uint32_t a, uint32_t b, uint32_t c) {
    self.dw[0] = a;
    self.dw[4] = b;
    self.dw[8] = c;
}

void stringEntryInit(GapObj& self, const std::string& s, uint32_t v) {
    self.text[0] = s;
    self.dw[0x10] = v;
    self.dw[0x14] = 1;
}

uint32_t comInit(GapObj& self, uint32_t a, uint32_t b, uint32_t c, int32_t d) {
    self.dw[0] = c;
    self.dw[0x84] = a;
    self.dw[0x88] = a;
    self.dw[0x8c] = b;
    self.dw[0x80] = 1;
    return d != 1 ? 0x80004001u : 0u;
}

}  // namespace bloomoo::engine::dllgap
