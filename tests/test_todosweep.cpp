// todosweep (2026-11-12): the per-game address lines of the strict messages
#include <doctest.h>

#include <string>

#include "objects/strictaddr.h"

using namespace bloomoo;

namespace {
std::string notes(const char* msg, const char* game) {
    char buf[2048];
    objects::strictAddrNotes(msg, game, buf, sizeof buf);
    return buf;
}
}

TEST_CASE("todosweep: a strict message of shared code names the running game's address of its function") {
    // N 0x100705e0 (the body of the ilt stub 0x10001523); riwc's CMC_MultiArray::get is 0x100861f0, ric's 0x1007ef70
    const char* msg = "CMC_MultiArray::get 0x100705e0 (a negative index read at 0x100705f7)";
    CHECK(notes(msg, "rikn").empty());
    CHECK(notes(msg, "riwc").find("in riwc's dll: CMC_MultiArray::get 0x100861f0") != std::string::npos);
    CHECK(notes(msg, "ric").find("in ric's dll: CMC_MultiArray::get 0x1007ef70") != std::string::npos);
    CHECK(notes(msg, "rikwa").find("in rikwa's dll: 0x10070a70") != std::string::npos);
    // riu's PIKLIB71 has no row paired with it
    CHECK(notes(msg, "riu").find("riu's dll has no row paired with it") != std::string::npos);
    // CXRandom::random_vector N 0x100fb560: ric 0x100c60c0
    CHECK(notes("CXRandom::random_vector 0x100fb560", "ric").find("0x100c60c0") != std::string::npos);
    // an address that only starts like a key is not it
    CHECK(notes("CMC_MultiArray::get 0x100705e01", "riwc").empty());
}
