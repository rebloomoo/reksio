// the wasm side of tests/test_newton_replay.cpp: run by tools/newton_wasm_check.sh under node
#include "../msvcr80_sincos_sweep.h"
#include "../newton_replay.h"

#include <cstdio>
#include <fstream>
#include <sstream>

static std::string slurp(const char* p) {
    std::ifstream f(p, std::ios::binary);
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

int main(int argc, char** argv) {
    int bad = 0;
    for (int i = 1; i + 1 < argc; i += 2) {
        auto r = bloomoo::objects::newton::replayOps(slurp(argv[i]), slurp(argv[i + 1]));
        std::printf("%s lines %llu checked %llu first bad %llu\n", argv[i], (unsigned long long)r.lines, (unsigned long long)r.checked,
                    (unsigned long long)r.firstBad);
        if (r.firstBad || !r.checked) bad = 1;
    }
    const uint64_t digest = bloomoo::objects::msvcr80::sweepDigest();
    std::printf("msvcr80 sin and cos digest %016llx\n", (unsigned long long)digest);
    if (digest != bloomoo::objects::msvcr80::kSweepDigest) bad = 1;
    return bad;
}
