#pragma once
// the dll's gap code no class can be named for (port-rikn-2): inline members the compiler emitted out of line with no
// reference at all (REA xrefs none, no vtable slot, not exported; seeded by the rikn ledger, REA_GHIDRA_SEED_FILE),
// whose bodies name no class and whose neighbours do not decide one. each is ported on the bytes it touches: a
// GapObj is the object as such a body sees it, its dwords and bytes by offset, the objects its pointer fields hold
// and its vtable as calls. unreachable in RiKN/RiKwA: nothing calls them. N; the W twins (port-rikwa's rows) are the
// same code, masked
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace bloomoo::engine::dllgap {

struct GapObj {
    std::map<int, uint32_t> dw;          // dwords by offset
    std::map<int, uint8_t> by;           // bytes by offset
    std::map<int, uint16_t> wd;          // words by offset
    std::map<int, GapObj*> ptr;          // pointer fields
    std::map<int, std::string> text;     // CXString members (their buffer's text)
    std::vector<GapObj*> removed;        // what CRefreshScreen::operator>> took off this canvas
    // the vtable: slot offset, the arguments; what eax holds after
    std::function<uint32_t(int slot, const std::vector<uintptr_t>& args)> vt;
    uint32_t u32(int off) const {
        auto i = dw.find(off);
        return i == dw.end() ? 0 : i->second;
    }
    uint8_t u8(int off) const {
        auto i = by.find(off);
        return i == by.end() ? 0 : i->second;
    }
    GapObj* p(int off) const {
        auto i = ptr.find(off);
        return i == ptr.end() ? nullptr : i->second;
    }
    uint32_t call(int slot, const std::vector<uintptr_t>& args = {});
};

// N 0x100124a0 / 0x100124e0: GetWindowLongA(hwnd, GWL_STYLE), SetWindowLongA with WS_DISABLED (0x8000000) or'd in
// / masked out, RedrawWindow(hwnd, 0, 0, RDW_INVALIDATE): os calls, refused (a strict stop; else nothing)
void windowStyleDisable(void* hwnd);
void windowStyleEnable(void* hwnd);
// N 0x10029210 / 0x10029250: g set: the list at +0x14 (+0x18)'s vt 0x48 (find) of g; -1: its vt 0x2c (add) of g
void listAddOnce(GapObj& self, int listOff, GapObj* g);
// N 0x100292f0 / 0x10029350: g set and the list +0x14 (+0x18)'s find -1: 1, the list's vt 0x40 (remove) of g,
// CRefreshScreen::operator>> (the canvas's remove) of +0x10 with g (here: g put on +0x10's `removed`), then g's vt
// 0 (1), the deleting dtor; else 0. the find test as the code has it: the removal runs when find gives -1
bool listRemoveNotFound(GapObj& self, int listOff, GapObj* g);
// N 0x1008c5e0 (the ledger's "deleting dtor" of the dead CGraphFilterIfc subclass, vtable 0x1019aef4 no code
// stores; doc line 6505): the argument's +0xc4 == 4: its vt 0x2c.
// riwc 0x100a9c10 and ric 0x100a0ee0 are the same listing (MOV ECX, [ESP + 4]; CMP [ECX + 0xc4], 4; JNZ; CALL [vt +
// 0x2c]; RET 8) at vt 0x24 of the base CGraphStaticFilter (vtables riwc 0x10118458, ric 0x1010eb24): the kernel of a
// filter with no kind, the graphics object (CGraphicsObject::unpack) and a flag it does not read. the base ctor
// (riwc 0x100a9b80, ric 0x100a0e50) is called only where a kind's vtable is stored next, and no kind keeps this
// slot: unreachable in riwc and ric too
void callWhenState4(GapObj& arg);
// N 0x100a6780: a 0x1e byte record: +0 0, +8 / +0xa words 0, +0xc -1, +0x10 / +0x14 0, +0x18 0xff, +0x19 0, +0x1a 0
void recordInit(GapObj& self);
// N 0x100affe0: +0x14. N 0x100b1130: +4. N 0x100b1140: the byte +8. N 0x100e8c90: +0x30
uint32_t get14(const GapObj& self);
uint32_t get4(const GapObj& self);
uint8_t getByte8(const GapObj& self);
uint32_t get30(const GapObj& self);
// N 0x100b1230 / 0x100b1270: a tail call through +0x10's vt 0x4c / vt 0x40
uint32_t tail10vt4c(GapObj& self);
uint32_t tail10vt40(GapObj& self);
// N 0x100b1280: bit 0 of +0xc; N 0x100b1290: +0xc |= 1; N 0x100b12a0: +0xc &= ~1
bool bit0Of0c(const GapObj& self);
void setBit0Of0c(GapObj& self);
void clearBit0Of0c(GapObj& self);
// N 0x100d41d0: +0, +4, +8 = the three arguments
void set3(GapObj& self, uint32_t a, uint32_t b, uint32_t c);
// N 0x100debc0: the CXString at +0 a copy of the by-value argument (which is freed), +0x10 the next argument,
// +0x14 = 1
void stringEntryInit(GapObj& self, const std::string& s, uint32_t v);
// N 0x100e8a60: +0 = c, +0x84 = +0x88 = a, +0x8c = b, +0x80 = 1; E_NOTIMPL (0x80004001) unless d is 1, then 0
uint32_t comInit(GapObj& self, uint32_t a, uint32_t b, uint32_t c, int32_t d);

}  // namespace bloomoo::engine::dllgap
