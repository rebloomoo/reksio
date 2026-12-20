// the plain build's side of sekai/num.h: which build the world is in, and the variant the x87 nan build follows.
// not part of the x87 nan build
#include "sekai/num.h"
#include "sekai/sekai_ric.h"
#include "sekai/variant.h"

namespace bloomoo::riwc {

bool& sekaiX87() {
    static bool v = false;
    return v;
}

bool sekaiVariantRic() {
#ifdef BLOOMOO_HAS_ric
    return sekai::variant() != nullptr && sekai::variant() == &sekai::variantRic();
#else
    return false;
#endif
}

}  // namespace bloomoo::riwc
