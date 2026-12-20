#pragma once
// every World.dll function with its riwc reach and where its port is. the rows are in
// coverage_table_riwc.inc; tests/test_riwc_world.cpp checks the counts and that every
// World-own function has its address in this folder's sources, with "unreachable in riwc" when it is unreachable
#include <cstddef>
#include <cstdint>

namespace bloomoo::riwc::world {

struct CoverageRow {
    enum Status { Reached, ReachedEhOnly, Unreachable, Undetermined };
    uint32_t addr;
    const char* name;
    const char* kind;  // CMC_World, Runner, Camera, CWorld, CRT, inline, inline(used)
    Status status;
    const char* proof;
};

const CoverageRow* coverageRows(size_t& count);
// ric's World.dll (coverage_ric.cpp, coverage_table_ric.inc): RiC addresses, ric reach, the riwc twin's proof
const CoverageRow* coverageRowsRic(size_t& count);

// where a row's port lives:
// - "world": CMC_World, the runner, the camera and CWorld, ported 1:1 in src/world
// - "crt": the dll entry, _CRT_INIT and DllMain, ported in cworld.cpp
// - "c++ runtime": the eh vector destructor iterator and its unwind helpers, which delete[] and c++ unwinding are
// - "engine": a BlooMoo header class's inline member compiled into World.dll (dllexport, ICF-folded). it is BlooMooDLL's
//   own code; the engine holds that class once (the one engine rule), so World does not copy it
const char* coveragePort(const CoverageRow& row);

}  // namespace bloomoo::riwc::world
