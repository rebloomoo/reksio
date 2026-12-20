#include "objects/structure.h"

namespace bloomoo::objects {

// CXString::operator+=(CXString&) 0x100fd130 (RiKWA): strcat, the other's text goes at the first
// NUL, so a padded string's padding moves to the end (+4 still grows by the other's +4)
int cxAppendAtRikwa(const CxBuf& acc) {
    for (int i = 0; i < (int)acc.block.size(); i++) {
        if (acc.block[i] == 0) return i;
        if (acc.block[i] < 0) return -i - 1;
    }
    return -(int)acc.block.size() - 1;
}

}
