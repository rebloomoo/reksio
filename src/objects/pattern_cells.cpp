// CPattern's dead cell exports: get, getEntryAtCell, _switch (port wave 9c)
#include "objects/pattern.h"

namespace bloomoo::objects {

PatternObject::Entry* PatternObject::get(int col, int row, int layer) {
    if (!inGrid(col, row, layer)) {
        if (strictMode()) strictCrash("CPattern::get 0x1001af80 (a cell outside the grid arrays)");
        return nullptr;
    }
    return cell(col, row, layer);
}

PatternObject::Entry* PatternObject::getEntryAtCell(int layer, int col, int row) {
    if (!inGrid(col, row, layer)) {
        if (strictMode()) strictCrash("CPattern::getEntryAtCell 0x1001afb0 (a cell outside the grid arrays)");
        return nullptr;
    }
    return cell(col, row, layer);
}

void PatternObject::switchCells(int c1, int r1, int c2, int r2) {
    if (!inGrid(c1, r1, 0) || !inGrid(c2, r2, 0)) {
        if (strictMode()) strictCrash("CPattern::_switch 0x100c7bb0 (a cell outside layer 0's arrays)");
        return;
    }
    // the grid holds one entry per cell; the port finds it by the entry's own cell
    Entry* a = cell(c1, r1, 0);
    Entry* b = cell(c2, r2, 0);
    // after the exchange (c1, r1) holds b
    if (!b) {
        if (strictMode()) strictCrash("CPattern::_switch 0x100c7bb0 (an empty cell: +0x10 written through null)");
        return;
    }
    b->col = c1;
    b->row = r1;
    if (!a) {
        if (strictMode()) strictCrash("CPattern::_switch 0x100c7bb0 (an empty cell: +0x10 written through null)");
        return;
    }
    a->col = c2;
    a->row = r2;
}

}
