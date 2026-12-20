#pragma once
// RANDOM object (CMC_Rand_Runner)
#include "objects/object.h"

namespace bloomoo::objects {

class RandomObj : public Object {
public:
    RandomObj(Container* c) : Object(c, "RANDOM", TRandom) {}
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;
};

}
