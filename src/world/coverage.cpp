#include "world/coverage.h"

#include <cstring>

namespace bloomoo::riwc::world {

namespace {
const CoverageRow kRows[] = {
#include "world/coverage_table_riwc.inc"
};
}  // namespace

const CoverageRow* coverageRows(size_t& count) {
    count = sizeof(kRows) / sizeof(kRows[0]);
    return kRows;
}

const char* coveragePort(const CoverageRow& row) {
    const char* k = row.kind;
    if (std::strcmp(k, "CMC_World") == 0 || std::strcmp(k, "Runner") == 0 || std::strcmp(k, "Camera") == 0 ||
        std::strcmp(k, "CWorld") == 0)
        return "world";
    // CMC_Object::doneFirst 0x10002730 is World's own vtable entry (it returns false where BlooMoo's does not)
    if (row.addr == 0x10002730) return "world";
    if (std::strcmp(k, "CRT") == 0) {
        if (row.addr == 0x10010b3b || row.addr == 0x10010a90 || row.addr == 0x1000faa0) return "crt";
        return "c++ runtime";
    }
    return "engine";
}

}  // namespace bloomoo::riwc::world
