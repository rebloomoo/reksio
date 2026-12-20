#pragma once
// RiKwA's own CGraphicsObject statics: the MMX word table of __copy_alpha16 W 0x100b5090 and the
// ReleaseGraphics that frees it with the mul array. N has none of the mmx functions; its
// ReleaseGraphics N 0x100bcd20 frees the mul array only
#include "gfx/gobject.h"

namespace bloomoo::gfx {

// the mmx table (W 0x10249240): 0x100 qwords, entry a the alpha in all four words
HeapPtr& mmxArray();
// __initialize_mmx_array W 0x100badf0 (called by initialize W 0x100bd1f0): set already, nothing;
// else new[](0x800) and every entry 0..0xff its index in the four words
void initializeMmxArray();
// __get_mmx_array W 0x100bad80 (read by __copy_alpha16 W 0x100b5090): the table
HeapPtr getMmxArray();
// __done_mmx_array W 0x100baea0: the table deleted, set to 0. unreachable in RiKwA: no reference
// but the export table
void doneMmxArray();
// ReleaseGraphics W 0x100bd1a0 (from W 0x101034e0, CWindow's release at exit): the mul array
// (W 0x1024923c) deleted and 0, then the mmx table deleted and 0
void releaseGraphicsRikwa();
// __copy_alpha16 W 0x100b5090's per pixel blend (surface_rikwa.cpp), the multiplier from the table
uint16_t blendAlpha16Rikwa(uint16_t d, uint16_t s, uint8_t a);

}
