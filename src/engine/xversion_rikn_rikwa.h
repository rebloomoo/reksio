#pragma once
// CXVersion::current_version, the static the dll's initializer (__xc_a) makes: W 0x1018ec00, N
// 0x1018e0c0, the same code. getCurrentVersion (W 0x10104100, N 0x10103860) hands it to the
// CMC_Application ctor (W 0x10037010), whose only use of it is getType == 3 for the BlooMooWeb
// registry branch: this one is type 2, so the branch never runs in RiKN or RiKwA. riwc's and ric's
// dlls make no CXVersion. the port keeps the static's value here; nothing else reads it, so no
// engine path calls this (tests/test_port_rikwa_statics.cpp checks it)
#include "engine/xversion.h"

namespace bloomoo::engine {

// new(0x10); null: the static 0; else +0 2, +4 1, +8 0, +0xc 9
XVersion* initCurrentVersion();

}
