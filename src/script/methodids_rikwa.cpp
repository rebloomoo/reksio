#include "script/methodids.h"

#include <cstring>

namespace bloomoo::script {

// what W's prepareMthHashSet tables have that N's do not
const char* methodByIdRikwa(const char* runner, int id) {
    struct Row {
        const char* runner;
        int id;
        const char* name;
    };
    static const Row rows[] = {
        {"Animo", 72, "ROTATERZ"},  // 0x10033bb0
        {"System", 33, "GETPRODUCTPATH"},  // 0x10094170
        {"System", 34, "GETROOTPATH"},  // 0x10094170
    };
    for (const Row& r : rows)
        if (r.id == id && std::strcmp(r.runner, runner) == 0) return r.name;
    return nullptr;
}

}
