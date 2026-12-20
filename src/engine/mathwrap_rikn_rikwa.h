#pragma once
// the float overloads of <math.h> and its pow(double, int) template that msvc emitted out of line into both dlls (crt
// header code, no reference at all: REA xrefs none, no stub caller, no vtable or data slot; unreachable in RiKN and
// RiKwA). ported 1:1: each loads its float argument with fld
// (a signalling nan comes out quiet), calls msvcr80 through its import thunk with st0 (the port's msvcr80 code), stores
// st0 to a float with fstp and loads that float back. N and W are the same code (REA listings:
// kn.lst, wa.lst); W has one copy of pow(float, float) where N has two.
namespace bloomoo::engine::mathwrap {

// cos: N 0x1005af00, 0x1005af40 / W 0x1005b380, 0x1005b3c0 (_CIcos N 0x1015b272 / W 0x1015bb12)
float cosF(float x);
// sin: N 0x1005af20, 0x1005af60 / W 0x1005b3a0, 0x1005b3e0 (_CIsin N 0x1015b278 / W 0x1015bb18)
float sinF(float x);
// log: N 0x1009a800, 0x100e97d0 / W 0x1009af20, 0x100e9850 (_CIlog N 0x1015b430 / W 0x1015bcd0)
float logF(float x);
// pow(x, y): N 0x1009a820, 0x100b78e0 / W 0x1009af40 (_CIpow N 0x1015b436 / W 0x1015bcd6, st1 x, st0 y)
float powF(float x, float y);
// sqrt: N 0x1009a840, 0x100b71b0 / W 0x1009af60, 0x100b7be0 (_CIsqrt N 0x1015b43c / W 0x1015bcdc)
float sqrtF(float x);
// exp: N 0x100e9710, 0x100e9760 / W 0x100e9790, 0x100e97e0 (_CIexp N 0x1015b4d2 / W 0x1015bd72)
float expF(float x);
// floor: N 0x100e9730, 0x100e97a0 / W 0x100e97b0, 0x100e9820: the float stored as a double, floor (N 0x1015b4d8 / W
// 0x1015bd78), fstp to a float
float floorF(float x);
// fabs: N 0x100e96f0, 0x100e9780 / W 0x100e9770, 0x100e9800: fabs on st0, the sign cleared, a nan's too
float fabsF(float x);
// pow(double, int), `_Pow_int`: N 0x1009e0a0, 0x1009e0e0 / W 0x1009e860, 0x1009e8a0 (the two copies keep the result
// and the square in other registers, the same products): |n| by halving, the result times x on each set bit, x
// squared, 1 / result for a negative n, every fmul and the fdiv at the precision in force; the result is st0
double powInt(double x, int n);

}  // namespace bloomoo::engine::mathwrap
