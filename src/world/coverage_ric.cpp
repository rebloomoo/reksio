// ric's World.dll rows: every RiC World.dll function with its ric reach (coverage_table_ric.inc)
#include "world/coverage.h"

namespace bloomoo::riwc::world {

namespace {
const CoverageRow kRowsRic[] = {
#include "world/coverage_table_ric.inc"
};
}  // namespace

const CoverageRow* coverageRowsRic(size_t& count) {
    count = sizeof(kRowsRic) / sizeof(kRowsRic[0]);
    return kRowsRic;
}

}  // namespace bloomoo::riwc::world
