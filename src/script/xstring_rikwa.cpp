// rikwa's side of the CXString helpers (script/xstring.cpp), where W's code is not N's
#include "script/xstring.h"

namespace bloomoo::script {

// operator+=(CXString&) W 0x100fd130 (ILT 0x10001d2f): below the capacity (+4 + other +4 < +8) strcat of the other's
// text onto +0xc, so behind a padding NUL the text is seen (N 0x100fc8e0 copies to +0xc + +4); else +8 the sum +
// 0x20, malloc(+8 + 1), strcpy of the old text, strcat of the other's, the old block freed. +4 grows by the other +4
void xAppendRikwa(XStr& a, const XStr& b) {
    const int sum = a.len + b.len;
    if (sum >= a.cap) a.cap = sum + 0x20;
    a.text += b.text;
    a.len = sum;
}

}
