// risp-scene2b's fields of risp's row (the second half of the scene group's wave 2: textcoder, CMElement /
// CMElements / CMProperty, CXString, CHashtable), applied by
// applyRispScene
#include "engine/game.h"
#include "formats/textcoder.h"
#include "script/xstring.h"

namespace bloomoo::engine {

void applyRispScene2b(GameProfile& g) {
    // CMElementsLoader::load 0x10042df0: CTextCoder 0x1005a7c0 over a CFile
    g.textLinesRisp = formats::readTextLinesRisp;
    // CMProperty::getDoubleValue / CXString::toDouble 0x10043570: FLD 0.0, RET
    g.cnvDouble = script::toDoubleRisp;
}

}
