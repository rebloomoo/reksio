// riwc's CCommandLine6 (RiWC-Patched/BlooMooDLL.dll, read with rea ghidra, decompile and listing): 4 dwords, 17 flag
// bytes +0x10 .. +0x20 and one CXString (+0x24, the path). the flags are ric's too (commandLineRiwcRic, cmdline.cpp)
#include "engine/cmdline.h"
#include "engine/game_riwc.h"

namespace bloomoo::engine {

// the flags and res as ric's has them too (cmdline.cpp), then "path" into +0x24 (parse 0x10018cf0)
void commandLineRiwc(CommandLine6& cl, const std::string& text) {
    commandLineRiwcRic(cl, text);
    if (cl.findToken("path")) cl.path = cl.getNextToken("path");
}

}
