#pragma once

// the running game's dll address for a strict message (strictaddr.cpp, table in strictaddr_table.inc)
namespace bloomoo::objects {

// the lines strictCrash adds for msg when game `running` runs: each "Name 0xaddr" of the message that is another
// game's address, with the running game's address of that function (or that it has none paired). returns the
// length written into out (0: nothing to add)
int strictAddrNotes(const char* msg, const char* running, char* out, int size);
// the same for the running game, to stderr
void strictAddrPrint(const char* msg);

}
