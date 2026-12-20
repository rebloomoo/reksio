#pragma once
// the properties reader N 0x1002b630 / W 0x1002b980 (N and W the same code): name=value lines
// into a CMProperties. unreachable in RiKN/RiKwA: no reference at all (not exported, no code or
// data xref)
#include "formats/textcoder.h"
#include "script/cnv.h"

#include <vector>

namespace bloomoo::script {

// f(window, reader): a new CMProperties; until the reader's eof: getLine, a CStringTokenizer on
// the line with "=\n" (0x10197c0c, no empty token), two nextToken (an exhausted one is ""): a
// new CMProperty(name, value) added (vt 0x2c, duplicates kept), the tokenizer deleted. the window
// is not read
std::vector<CnvProperty> readProperties(formats::TextFileReader& reader);

}
