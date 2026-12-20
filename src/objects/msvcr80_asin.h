#pragma once
// msvcr80.dll's asin, the one the game ships, as the sse2 path 0x7818bc48 runs it, one line per instruction.
// the entry 0x781837f0 takes that path when the flag at 0x781c5944 is set, mxcsr & 0x1f80 == 0x1f80 and the control
// word & 0x7f == 0x7f. in a newton step both tests hold: flush to zero is not in the first mask and the precision bits
// are not in the second. asin is called only from the joint inside a step, and nothing in the game has other masks,
// so the x87 path 0x7818387f, asinX87 here, is reached only with the flag clear: cpuid without sse2 or the os check
// failing (0x7814a71a), see asinEntry.
// the constants are the bit patterns in the dll's .rdata. only sqrt comes from the platform, it rounds the same
// everywhere. the nans are made by hand, since their bits differ between x86, arm and wasm
#include <bit>
#include <cmath>
#include <cstdint>
#include "objects/x87_math.h"

#ifdef __clang__
#pragma clang fp contract(off)
#endif

namespace bloomoo::objects::msvcr80 {

inline uint64_t bits(double v) { return std::bit_cast<uint64_t>(v); }
inline double real(uint64_t v) { return std::bit_cast<double>(v); }

// the step's flush to zero (0x10035540), no denormals are zero: a result that goes denormal becomes a zero of its
// sign, a denormal operand still counts. the x86 test is on the result rounded to 53 bits with no lower bound on the
// exponent, this one on the result as rounded here, so a value just under the smallest normal that rounds up to it
// would not flush. nothing here gets there: from 2^-60 up no result goes denormal, and asinTiny's addsd on a denormal
// x is the only one that does, exact and with its result discarded
inline double fzd(double v) {
    const uint64_t i = bits(v);
    return (i & 0x7ff0000000000000ull) == 0 && (i & 0x000fffffffffffffull) != 0 ? real(i & 0x8000000000000000ull) : v;
}
inline double addsd(double a, double b) { return fzd(a + b); }
inline double subsd(double a, double b) { return fzd(a - b); }
inline double mulsd(double a, double b) { return fzd(a * b); }
inline double divsd(double a, double b) { return fzd(a / b); }
inline double sqrtsd(double a) { return fzd(std::sqrt(a)); }

// the two lanes of a register, where both are in use
struct Xmm {
    double lo = 0, hi = 0;
};
inline Xmm addpd(Xmm a, Xmm b) { return {addsd(a.lo, b.lo), addsd(a.hi, b.hi)}; }
inline Xmm subpd(Xmm a, Xmm b) { return {subsd(a.lo, b.lo), subsd(a.hi, b.hi)}; }
inline Xmm mulpd(Xmm a, Xmm b) { return {mulsd(a.lo, b.lo), mulsd(a.hi, b.hi)}; }
inline double andpd(double a, uint64_t mask) { return real(bits(a) & mask); }
inline double orpd(double a, uint64_t b) { return real(bits(a) | b); }
inline Xmm loadApd(uint64_t lo, uint64_t hi) { return {real(lo), real(hi)}; }

// 0x781aa8b0 and on
inline constexpr uint64_t PI2_LO = 0x3c91a62633145c07ull;  // 0x781aa8b0
inline constexpr uint64_t PI2_HI = 0x3ff921fb54442d18ull;  // 0x781aa8b8
inline constexpr uint64_t HI27 = 0xfffffffff8000000ull;    // 0x781aa8d0, both lanes
inline constexpr uint64_t ABS6 = 0x7fffffc000000000ull;    // 0x781aa8e0, low lane
inline constexpr uint64_t C3 = 0x3fc5555555555555ull;      // 0x781aa8e8
inline constexpr uint64_t C5 = 0x3fb3333333333333ull;      // 0x781aa8f0
inline constexpr uint64_t C7 = 0x3fa6db6db6db6db7ull;      // 0x781aa8f8
inline constexpr uint64_t P900L = 0x3f96e8ba2e8ba2e9ull;   // 0x781aa900
inline constexpr uint64_t P900H = 0x3fb3333333333333ull;   // 0x781aa908
inline constexpr uint64_t P910L = 0x3f9f1c71c71c71c7ull;   // 0x781aa910
inline constexpr uint64_t P910H = 0x3fc5555555555555ull;   // 0x781aa918
inline constexpr uint64_t P920L = 0x3f91c4ec4ec4ec4full;   // 0x781aa920
inline constexpr uint64_t P920H = 0x3fa6db6db6db6db7ull;   // 0x781aa928
inline constexpr uint64_t P930L = 0x3f87a87878787224ull;   // 0x781aa930
inline constexpr uint64_t P930H = 0x3f8c99999999999aull;   // 0x781aa938
inline constexpr uint64_t ABS = 0x7fffffffffffffffull;     // 0x781aa940
inline constexpr uint64_t HI6 = 0xffffc00000000000ull;     // 0x781aa948
inline constexpr uint64_t ONE = 0x3ff0000000000000ull;     // 0x781aa950
inline constexpr uint64_t MID = 0x0000200000000000ull;              // 0x7818bc7b, 0x2000 in word 2
inline constexpr uint64_t SIGN = 0x8000000000000000ull;

// 0x781a91b0: entry k is asin of the table point split in two, low lane then high lane. entries 0 to 238 are reached:
// 0x7818bcb6's index stops at 0x3b8 / 4, 0x7818bdd8's stays under it
inline constexpr uint64_t TBL_ASIN[239][2] = {
    {0x3ce4facce3dda158ull, 0x3fb022bc0ae53100ull},
    {0x3cc53bfc86f52717ull, 0x3fb062dd26afc300ull},
    {0x3ceefc676b1e2c99ull, 0x3fb0a2ff4a182100ull},
    {0x3ce1ee31546582c4ull, 0x3fb0e32279319d00ull},
    {0x3ce717fc8c7a10faull, 0x3fb12346b8101d00ull},
    {0x3cec61c29f168d56ull, 0x3fb1636c0ac82400ull},
    {0x3ce0b278d493a30dull, 0x3fb1a392756ed200ull},
    {0x3ce019eb3576d563ull, 0x3fb1e3b9fc19e500ull},
    {0x3ce01a4e19fd9730ull, 0x3fb223e2a2dfbe00ull},
    {0x3cd8240822c1c109ull, 0x3fb2640c6dd76200ull},
    {0x3ce1c61651af678cull, 0x3fb2a43761187c00ull},
    {0x3cdc1bbc8fbae9e8ull, 0x3fb2e46380bb6100ull},
    {0x3ce9a05f480b300dull, 0x3fb32490d0d91000ull},
    {0x3cc80f3f201d555dull, 0x3fb364bf558b3800ull},
    {0x3cd53fa3f37d7d7cull, 0x3fb3a4ef12ec3500ull},
    {0x3ce1f2dc089b2b7eull, 0x3fb3e5200d171800ull},
    {0x3ccbad42af3e3029ull, 0x3fb425524827a700ull},
    {0x3cb3264981c019abull, 0x3fb46585c83a5e00ull},
    {0x3ce8ca128eca213eull, 0x3fb4a5ba916c7300ull},
    {0x3ccf717e6263c365ull, 0x3fb4e5f0a7dbdb00ull},
    {0x3cc280cadcaa9372ull, 0x3fb526280fa74600ull},
    {0x3cd2e1046e9af65aull, 0x3fb56660ccee2700ull},
    {0x3cc0e26a3704d634ull, 0x3fb5a69ae3d0b500ull},
    {0x3cc35509ffb3692bull, 0x3fb5e6d6586fec00ull},
    {0x3cd73b4b2eef9f46ull, 0x3fb627132eed9100ull},
    {0x3ce81489c5fc6859ull, 0x3fb667516b6c3400ull},
    {0x3ce7c2559e2b3bf6ull, 0x3fb6a791120f3300ull},
    {0x3ce5386d099cd0dcull, 0x3fb6e7d226fabb00ull},
    {0x3cccf9ab98f38eebull, 0x3fb72814ae53cc00ull},
    {0x3c74df3dd959141aull, 0x3fb76858ac403a00ull},
    {0x3ced6034406ee42cull, 0x3fb7a89e24e6b000ull},
    {0x3ce705f1ef1cd1dbull, 0x3fb7e8e51c6eb600ull},
    {0x3cdfaedcf03994feull, 0x3fb8292d9700ad00ull},
    {0x3cc4bfbb9daa5c07ull, 0x3fb8697798c5d600ull},
    {0x3cef3d11e5e9a1e0ull, 0x3fb8a9c325e85200ull},
    {0x3ca5ff40d81f66fdull, 0x3fb8ea1042932a00ull},
    {0x3ceabc77d9c9ad61ull, 0x3fb92a5ef2f24700ull},
    {0x3ce6f73c93286dafull, 0x3fb96aaf3b328100ull},
    {0x3cde45a050f306a0ull, 0x3fb9ab011f819800ull},
    {0x3ceadca8832fd63cull, 0x3fb9eb54a40e3a00ull},
    {0x3ca9a717be8f7446ull, 0x3fba2ba9cd080800ull},
    {0x3cd8507a6269824eull, 0x3fba6c009e9f9200ull},
    {0x3ce658252020fcb0ull, 0x3fbaac591d066100ull},
    {0x3c9c7d5fbaec405dull, 0x3fbaecb34c6ef600ull},
    {0x3cbc09479a9cbcfbull, 0x3fbb2d0f310cca00ull},
    {0x3cef28a17fe9dc61ull, 0x3fbb6d6ccf145500ull},
    {0x3ce0913fed095469ull, 0x3fbbadcc2abb1100ull},
    {0x3cb6fad72acfe356ull, 0x3fbbee2d48377700ull},
    {0x3cb4465b588d16adull, 0x3fbc2e902bc10600ull},
    {0x3ce06e6b15208e58ull, 0x3fbc6ef4d9904500ull},
    {0x3ce52b8d28a954dbull, 0x3fbcaf5b55dec600ull},
    {0x3ce49c06d41b89d6ull, 0x3fbcefc3a4e72700ull},
    {0x3ca995b83421756aull, 0x3fbd302dcae51600ull},
    {0x3ce1efa2f7a817d6ull, 0x3fbd7099cc155100ull},
    {0x3ce28abf86e5ba05ull, 0x3fbdb107acb5ae00ull},
    {0x3cebdc7b98b60287ull, 0x3fbdf17771051800ull},
    {0x3cc9f098e4a8575full, 0x3fbe31e91d439600ull},
    {0x3c01d3fac6029027ull, 0x3fbe725cb5b24900ull},
    {0x3c6304cc44aeedd1ull, 0x3fbeb2d23e937300ull},
    {0x3cedc1d2d6abe9c7ull, 0x3fbef349bc2a7700ull},
    {0x3cc424276e93a5b2ull, 0x3fbf33c332bbe000ull},
    {0x3cd937fc12a2a77aull, 0x3fbf743ea68d5b00ull},
    {0x3cd7d469412d5605ull, 0x3fbfb4bc1be5c300ull},
    {0x3ce1625444b26007ull, 0x3fbff53b970d1e00ull},
    {0x3ce8892e889f1153ull, 0x3fc02aff52065400ull},
    {0x3cd399e6c452b129ull, 0x3fc06b84f8e03200ull},
    {0x3ce48bd9d825ac2cull, 0x3fc0ac0ed1fe7200ull},
    {0x3cdd0a3f14435314ull, 0x3fc0ec9cee9e4800ull},
    {0x3cf6e566cc67785aull, 0x3fc12d2f6006f000ull},
    {0x3cea23f388f8f708ull, 0x3fc16dc63789de00ull},
    {0x3cdf0dac810677c7ull, 0x3fc1ae618682e600ull},
    {0x3ce1fec043e0225full, 0x3fc1ef015e586c00ull},
    {0x3cf9a905409caf8eull, 0x3fc22fa5d07b9000ull},
    {0x3cf55ef21838a824ull, 0x3fc2704eee685d00ull},
    {0x3cff8f2a58bc1c62ull, 0x3fc2b0fcc9a5f300ull},
    {0x3cbecf5f977d1ca9ull, 0x3fc2f1af73c6ba00ull},
    {0x3cf474ca7008baf7ull, 0x3fc33266fe688900ull},
    {0x3cee5601b524a2b7ull, 0x3fc373237b34de00ull},
    {0x3cd70a67f9c88f55ull, 0x3fc3b3e4fbe10500ull},
    {0x3ceab3b1771fb799ull, 0x3fc3f4ab922e4a00ull},
    {0x3ce8f60c5a19a049ull, 0x3fc435774fea2a00ull},
    {0x3cf590402efd87edull, 0x3fc4764846ee8000ull},
    {0x3ce7f386e5db094eull, 0x3fc4b71e8921b800ull},
    {0x3cf3f6b5bf6a05e3ull, 0x3fc4f7fa2876fc00ull},
    {0x3ceb2216ee7a98afull, 0x3fc538db36ee6900ull},
    {0x3cfabdbd213f8900ull, 0x3fc579c1c6953c00ull},
    {0x3cf0e31e6fe1ac47ull, 0x3fc5baade9860800ull},
    {0x3cf5f7c8466578c3ull, 0x3fc5fb9fb1e8e300ull},
    {0x3ce2da54fff947d4ull, 0x3fc63c9731f39d00ull},
    {0x3cf91980da09e656ull, 0x3fc67d947be9ee00ull},
    {0x3cc2ac8330e59aa5ull, 0x3fc6be97a21daf00ull},
    {0x3cff834061fdcad9ull, 0x3fc6ffa0b6ef0500ull},
    {0x3cc19692a5301ca6ull, 0x3fc740afcccca000ull},
    {0x3cfa1d31e70d14a1ull, 0x3fc781c4f633e200ull},
    {0x3ce2551a612ea884ull, 0x3fc7c2e045b12100ull},
    {0x3cd2f488a895499dull, 0x3fc80401cddfd100ull},
    {0x3cd1e3b709c7d6f9ull, 0x3fc84529a16ac000ull},
    {0x3cfec1acb4fe144full, 0x3fc88657d30c4900ull},
    {0x3cf32965dd309857ull, 0x3fc8c78c758e8e00ull},
    {0x3cc8540ae794a2feull, 0x3fc908c79bcba900ull},
    {0x3cf8893fa4c1cfd5ull, 0x3fc94a0958ade600ull},
    {0x3cfc39374f500721ull, 0x3fc98b51bf2ffe00ull},
    {0x3cf9a458e91d3bf5ull, 0x3fc9cca0e25d4a00ull},
    {0x3cf2f1d43a653a56ull, 0x3fca0df6d551fe00ull},
    {0x3ccf60dca86d57efull, 0x3fca4f53ab3b6200ull},
    {0x3cf4a62717645434ull, 0x3fca90b777580a00ull},
    {0x3cfc0103de5980d0ull, 0x3fcad2224cf81400ull},
    {0x3cf253a9ddf4b964ull, 0x3fcb13943f7d5f00ull},
    {0x3cf478069d1854b7ull, 0x3fcb550d625bc600ull},
    {0x3cf781237ae75ca3ull, 0x3fcb968dc9195e00ull},
    {0x3ceabe97130ebc31ull, 0x3fcbd815874eb100ull},
    {0x3cfab817856177e3ull, 0x3fcc19a4b0a6f900ull},
    {0x3cfe394e1bf1eafdull, 0x3fcc5b3b58e06100ull},
    {0x3ce35d275990bd9aull, 0x3fcc9cd993cc4000ull},
    {0x3cea45ee1cc8ad1aull, 0x3fccde7f754f5600ull},
    {0x3cf45880c3975321ull, 0x3fcd202d11620f00ull},
    {0x3cf6e107923ab243ull, 0x3fcd61e27c10c000ull},
    {0x3cfb24b0af3cae42ull, 0x3fcda39fc97be700ull},
    {0x3ce94755a9ea582bull, 0x3fcde5650dd86d00ull},
    {0x3cd7078adb06553eull, 0x3fce27325d6fe500ull},
    {0x3cead949008ea106ull, 0x3fce6907cca0d000ull},
    {0x3ce1d6b310d6fd47ull, 0x3fceaae56fdee000ull},
    {0x3cc16e99cedadb20ull, 0x3fceeccb5bb33900ull},
    {0x3cc75ee47c8b09e9ull, 0x3fcf2eb9a4bcb600ull},
    {0x3cd3ac6a1a6f3e83ull, 0x3fcf70b05fb02e00ull},
    {0x3cf7c199b3f05331ull, 0x3fcfb2afa158b800ull},
    {0x3cfc6cc3ea9e931cull, 0x3fcff4b77e97f300ull},
    {0x3cf715dcb2782e6full, 0x3fd01b6406332500ull},
    {0x3d007bbd13f8869dull, 0x3fd04cf8ad203400ull},
    {0x3d06c521567fcb11ull, 0x3fd08f23ce016200ull},
    {0x3d0967401a01f08dull, 0x3fd0d1610f0c1e00ull},
    {0x3d097aa4020fe547ull, 0x3fd113b0c65d8800ull},
    {0x3d0d87369da09601ull, 0x3fd156134ada6f00ull},
    {0x3d0562b220f38e4aull, 0x3fd19888f4342700ull},
    {0x3ce13ede7490b52full, 0x3fd1db121aed7700ull},
    {0x3cf8d7d6cc60eb61ull, 0x3fd21daf185fa300ull},
    {0x3d0765ae09dd611full, 0x3fd2606046bf9500ull},
    {0x3d09661619fa2f12ull, 0x3fd2a32601231e00ull},
    {0x3cf834546d533595ull, 0x3fd2e600a3865700ull},
    {0x3cb9efaf1d7ab552ull, 0x3fd328f08ad12000ull},
    {0x3cf35976b217dee2ull, 0x3fd36bf614dcc000ull},
    {0x3d0b2eeb0e59e070ull, 0x3fd3af11a079a600ull},
    {0x3cf0819827b33885ull, 0x3fd3f2438d754b00ull},
    {0x3d0c7b3c9413fc6aull, 0x3fd4358c3ca03200ull},
    {0x3d0964bdc3d70397ull, 0x3fd478ec0fd41900ull},
    {0x3d0cdb89176122e8ull, 0x3fd4bc6369fa4000ull},
    {0x3d0839f45b8f25a7ull, 0x3fd4fff2af11e200ull},
    {0x3cc38d46d310526bull, 0x3fd5439a4436d000ull},
    {0x3cec5facdc0a9fc5ull, 0x3fd5875a8fa83500ull},
    {0x3d082a056b89a1c8ull, 0x3fd5cb33f8cf8a00ull},
    {0x3ce62869782b2a8dull, 0x3fd60f26e847b100ull},
    {0x3d04796c0a72c7caull, 0x3fd65333c7e43a00ull},
    {0x3cfd6a870a03117aull, 0x3fd6975b02b8e300ull},
    {0x3ce3d9e5812799b1ull, 0x3fd6db9d05213b00ull},
    {0x3d08c6939f846807ull, 0x3fd71ffa3cc87f00ull},
    {0x3ce39c133af39b89ull, 0x3fd7647318b1ad00ull},
    {0x3d0db033ec17a30eull, 0x3fd7a908093fc100ull},
    {0x3ce442bb6d219c7bull, 0x3fd7edb9803e3c00ull},
    {0x3d003298182a0b9aull, 0x3fd83287f0e9cf00ull},
    {0x3d0f476f79cd4d63ull, 0x3fd87773cff95600ull},
    {0x3cf5248bb71e4b38ull, 0x3fd8bc7d93a70400ull},
    {0x3cf4ffa86c03e743ull, 0x3fd901a5b3b9cf00ull},
    {0x3cdba4032d968ff1ull, 0x3fd946eca98f2700ull},
    {0x3cbe7be1ab8c95c9ull, 0x3fd98c52f024e800ull},
    {0x3cfdcb4229a88adcull, 0x3fd9d1d904239800ull},
    {0x3cd818c3c1ebfac7ull, 0x3fda177f63e8ef00ull},
    {0x3cf7d17efea8203full, 0x3fda5d468f92a500ull},
    {0x3d0ee2b526a79dbcull, 0x3fdaa32f09099800ull},
    {0x3cc545c014943439ull, 0x3fdae939540d3f00ull},
    {0x3cfd298f0bcb2a39ull, 0x3fdb2f65f63f6c00ull},
    {0x3d0f46219c3642fdull, 0x3fdb75b577307500ull},
    {0x3d0b9096eb994d88ull, 0x3fdbbc28606bab00ull},
    {0x3ce912ecb3ffdc91ull, 0x3fdc02bf3d843400ull},
    {0x3d03c102038b704bull, 0x3fdc497a9c224700ull},
    {0x3ce23577547dbe24ull, 0x3fdc905b0c10d400ull},
    {0x3cbf6217ae80aadfull, 0x3fdcd7611f4b8a00ull},
    {0x3d08b9370246611bull, 0x3fdd1e8d6a0d5600ull},
    {0x3cfe799a1caf5494ull, 0x3fdd65e082df5200ull},
    {0x3ce065d0ec2d5d4dull, 0x3fddad5b02a82400ull},
    {0x3cf9f7adea9ee333ull, 0x3fddf4fd84bbe100ull},
    {0x3d0de46f5a51f49cull, 0x3fde3cc8a6ec6e00ull},
    {0x3cdc78f6490a2d31ull, 0x3fde84bd099a6600ull},
    {0x3d0ba75db6ad4905ull, 0x3fdeccdb4fc68500ull},
    {0x3d0e881e78dacbedull, 0x3fdf15241f23b300ull},
    {0x3d06d8897a7f6e8bull, 0x3fdf5d9820299400ull},
    {0x3cf8c568e69982a7ull, 0x3fdfa637fe27bf00ull},
    {0x3d010f1ac0685d79ull, 0x3fdfef0467599500ull},
    {0x3cf20e63d153de0bull, 0x3fe01bff067d6200ull},
    {0x3d01abda24b59907ull, 0x3fe04092d1ae3b00ull},
    {0x3d1b2991b98e444full, 0x3fe0653df0fd9f00ull},
    {0x3cfb5c445db0513aull, 0x3fe08a00c1cae300ull},
    {0x3ced5941cd486e46ull, 0x3fe0aedba3221c00ull},
    {0x3d19b6701042299bull, 0x3fe0e651e8522900ull},
    {0x3cf1f1be7bb3f0ecull, 0x3fe1309cbf4cdb00ull},
    {0x3ce81dd055b792f1ull, 0x3fe17b4ee1641300ull},
    {0x3d0b31d463d6bbb9ull, 0x3fe1c66b9ffd6600ull},
    {0x3d14290186b44f69ull, 0x3fe211f66db3a500ull},
    {0x3d0052f0c90a1e8dull, 0x3fe25df2e05b6c00ull},
    {0x3d10699cc524cc1eull, 0x3fe2aa64b32f7700ull},
    {0x3d1b8343b81df8beull, 0x3fe2f74fc9289a00ull},
    {0x3d1bdde431bc8275ull, 0x3fe344b82f859a00ull},
    {0x3d1d2619ba201205ull, 0x3fe392a22087b700ull},
    {0x3cf15d0b3143fe69ull, 0x3fe3e11206694500ull},
    {0x3cf1d367143da658ull, 0x3fe4300c7e945000ull},
    {0x3d0de5f1e93b0759ull, 0x3fe47f965d201d00ull},
    {0x3cfefd6da9a38a1eull, 0x3fe4cfb4b09d1a00ull},
    {0x3ce2798b38e54193ull, 0x3fe5206cc637e000ull},
    {0x3d1cebe5ce361653ull, 0x3fe571c42e3d0b00ull},
    {0x3d06db04d58c602bull, 0x3fe5c3c0c108f900ull},
    {0x3d10352125d3c782ull, 0x3fe61668a46ffa00ull},
    {0x3d1ce7c4b779da7full, 0x3fe669c251ad6900ull},
    {0x3d19c6b29937c576ull, 0x3fe6bdd49bea0500ull},
    {0x3d123bb8de524464ull, 0x3fe712a6b76c6e00ull},
    {0x3d14ed23742a1962ull, 0x3fe7684041897800ull},
    {0x3d04ded0bb1b85f5ull, 0x3fe7bea9496d5a00ull},
    {0x3d1440eb506ff105ull, 0x3fe815ea59dab000ull},
    {0x3d0903bfcfb17fe2ull, 0x3fe86e0c84010700ull},
    {0x3d1bb33f98d0cd75ull, 0x3fe8c7196b922500ull},
    {0x3d105e272d4d455aull, 0x3fe9211b54441000ull},
    {0x3d1a3d6ecac25a3aull, 0x3fe97c1d30f5b700ull},
    {0x3d1fa7fcde4fd007ull, 0x3fe9d82ab4b5fd00ull},
    {0x3d147bd207497d6dull, 0x3fea355065f87f00ull},
    {0x3d140f495a7dfa2bull, 0x3fea939bb451e200ull},
    {0x3cf73b63186f5ef5ull, 0x3feaf31b11270200ull},
    {0x3cf1e1722fb4750aull, 0x3feb53de0bcffc00ull},
    {0x3d0c31ddd0ca6985ull, 0x3febb5f571cb0500ull},
    {0x3d1e11d7b6ab862full, 0x3fec197373bc7b00ull},
    {0x3d0d7f17f5265656ull, 0x3fec7e6bd023da00ull},
    {0x3cfd1a09a008995bull, 0x3fece4f404e29b00ull},
    {0x3cd5a7fb0d1d4276ull, 0x3fed4d2388f63600ull},
    {0x3cdbda21f01193f2ull, 0x3fedb714101e0a00ull},
    {0x3ce7231177f85f71ull, 0x3fee22e1da97bb00ull},
    {0x3cf9e452a299b1d2ull, 0x3fee90ac13b18200ull},
    {0x3d1e431faf3d196bull, 0x3fef009542b71200ull},
    {0x3cf4ca9c5fe08810ull, 0x3fef72c3d2c57500ull},
    {0x3d1aa68f14d779f2ull, 0x3fefe762b7774400ull},
    {0x3ced6e11782c28fcull, 0x3ff02f511b223c00ull},
    {0x3d2971fc71c1ffc0ull, 0x3ff06c5c6f8ce900ull},
    {0x3d2654e5a5fb29deull, 0x3ff0aaf261370000ull},
};
// 0x781aa0b0: entry k is the root the table point's asin goes with, sqrt(1 - p * p)
inline constexpr uint64_t TBL_ROOT[239] = {
    0x3fefefbb9d85b0fdull, 0x3fefef395a448f23ull, 0x3fefeeb513dad6c5ull,
    0x3fefee2eca2f8598ull, 0x3fefeda67d29363eull, 0x3fefed1c2cae202cull,
    0x3fefec8fd8a41794ull, 0x3fefec0180f08d4dull, 0x3fefeb7125788eb6ull,
    0x3fefeadec620c59full, 0x3fefea4a62cd782full, 0x3fefe9b3fb6288c8ull,
    0x3fefe91b8fc375edull, 0x3fefe8811fd35a28ull, 0x3fefe7e4ab74ebecull,
    0x3fefe746328a7d7bull, 0x3fefe6a5b4f5fcc9ull, 0x3fefe6033298f35full,
    0x3fefe55eab54863eull, 0x3fefe4b81f0975c2ull, 0x3fefe40f8d981d81ull,
    0x3fefe364f6e07434ull, 0x3fefe2b85ac20b8eull, 0x3fefe209b91c1028ull,
    0x3fefe15911cd4957ull, 0x3fefe0a664b41914ull, 0x3fefdff1b1ae7bd8ull,
    0x3fefdf3af89a087cull, 0x3fefde823953f017ull, 0x3fefddc773b8fddeull,
    0x3fefdd0aa7a59702ull, 0x3fefdc4bd4f5ba8dull, 0x3fefdb8afb85013full,
    0x3fefdac81b2e9d6cull, 0x3fefda0333cd5ad7ull, 0x3fefd93c453b9e8full,
    0x3fefd8734f5366caull, 0x3fefd7a851ee4ac4ull, 0x3fefd6db4ce57a92ull,
    0x3fefd60c4011bf04ull, 0x3fefd53b2b4b797bull, 0x3fefd4680e6aa3c3ull,
    0x3fefd392e946cfefull, 0x3fefd2bbbbb7282dull, 0x3fefd1e285926ea2ull,
    0x3fefd10746aefd40ull, 0x3fefd029fee2c59full, 0x3fefcf4aae0350d3ull,
    0x3fefce6953e5bf43ull, 0x3fefcd85f05ec87full, 0x3fefcca08342bb15ull,
    0x3fefcbb90c657c69ull, 0x3fefcacf8b9a8886ull, 0x3fefc9e400b4f1f7ull,
    0x3fefc8f66b876195ull, 0x3fefc806cbe41663ull, 0x3fefc715219ce558ull,
    0x3fefc6216c833938ull, 0x3fefc52bac681266ull, 0x3fefc433e11c06b0ull,
    0x3fefc33a0a6f4129ull, 0x3fefc23e283181f3ull, 0x3fefc1403a321e12ull,
    0x3fefc040403fff3eull, 0x3fefbebc72814922ull, 0x3fefbcb0348a8536ull,
    0x3fefba9bc34003f7ull, 0x3fefb87f1d04d3a4ull, 0x3fefb65a40353637ull,
    0x3fefb42d2b269ae4ull, 0x3fefb1f7dc279777ull, 0x3fefafba517fe194ull,
    0x3fefad74897047dcull, 0x3fefab268232aaf1ull, 0x3fefa8d039f9f658ull,
    0x3fefa671aef21942ull, 0x3fefa40adf3fff2full, 0x3fefa19bc9018876ull,
    0x3fef9f246a4d82acull, 0x3fef9ca4c133a0e7ull, 0x3fef9a1ccbbc73e4ull,
    0x3fef978c87e9620cull, 0x3fef94f3f3b49f56ull, 0x3fef92530d112508ull,
    0x3fef8fa9d1eaa956ull, 0x3fef8cf8402596dfull, 0x3fef8a3e559f0408ull,
    0x3fef877c102caa32ull, 0x3fef84b16d9cdcd0ull, 0x3fef81de6bb68056ull,
    0x3fef7f0308390106ull, 0x3fef7c1f40dc4998ull, 0x3fef79331350b9c1ull,
    0x3fef763e7d3f1c8cull, 0x3fef73417c489e96ull, 0x3fef703c0e06c423ull,
    0x3fef6d2e300b5f08ull, 0x3fef6a17dfe08474ull, 0x3fef66f91b08828full,
    0x3fef63d1defdd5efull, 0x3fef60a229331eedull, 0x3fef5d69f71316ccull,
    0x3fef5a29460084b3ull, 0x3fef56e01356328bull, 0x3fef538e5c66e1a6ull,
    0x3fef50341e7d3f42ull, 0x3fef4cd156dbd8e2ull, 0x3fef496602bd107bull,
    0x3fef45f21f531075ull, 0x3fef4275a9c7bf7cull, 0x3fef3ef09f3cb431ull,
    0x3fef3b62fccb289dull, 0x3fef37ccbf83ed86ull, 0x3fef342de46f5d88ull,
    0x3fef3086688d500eull, 0x3fef2cd648d50c0cull, 0x3fef291d82353a99ull,
    0x3fef255c1193d949ull, 0x3fef2191f3ce2c66ull, 0x3fef1dbf25b8b0eaull,
    0x3fef19e3a41f0e4eull, 0x3fef15ff6bc40824ull, 0x3fef121279616f80ull,
    0x3fef0e1cc9a8142aull, 0x3fef0a1e593fb59cull, 0x3fef061724c6f3cdull,
    0x3fef020728d33fc2ull, 0x3feefdee61f0cbeeull, 0x3feef7b8b37939f8ull,
    0x3feeef52390d1539ull, 0x3feee6c852e79225ull, 0x3feede1ae3a3af46ull,
    0x3feed549cd40b9fcull, 0x3feecc54f120186aull, 0x3feec33c300303b3ull,
    0x3feeb9ff6a08321full, 0x3feeb09e7ea970c1ull, 0x3feea7194cb92c17ull,
    0x3fee9d6fb25fe740ull, 0x3fee93a18d19a137ull, 0x3fee89aeb9b3279full,
    0x3fee7f9714475693ull, 0x3fee755a783c44e7ull, 0x3fee6af8c0405c60ull,
    0x3fee6071c6475d29ull, 0x3fee55c563874c0bull, 0x3fee4af370754aaeull,
    0x3fee3ffbc4c25943ull, 0x3fee34de375800ebull, 0x3fee299a9e54e61bull,
    0x3fee1e30cf09424bull, 0x3fee12a09df34426ull, 0x3fee06e9debb556cull,
    0x3fedfb0c643045b7ull, 0x3fedef080043594bull, 0x3fede2dc84043af9ull,
    0x3fedd689bf9cd040ull, 0x3fedca0f824cee9full, 0x3fedbd6d9a65f123ull,
    0x3fedb0a3d5462d1full, 0x3feda3b1ff5444f3ull, 0x3fed9697e3fa57ceull,
    0x3fed89554da10d2aull, 0x3fed7bea05aa7accull, 0x3fed6e55d46ce40full,
    0x3fed6098812d510aull, 0x3fed52b1d219fc3eull, 0x3fed44a18c449556ull,
    0x3fed3667739c576full, 0x3fed28034ae7f155ull, 0x3fed1974d3bf3e18ull,
    0x3fed0abbce84cc32ull, 0x3fecfbd7fa5f3181ull, 0x3fececc915322a24ull,
    0x3fecdd8edb97805bull, 0x3fecce2908d7bb4eull, 0x3fecbe9756e2929aull,
    0x3fecaed97e47246cull, 0x3fec9eef362bebd9ull, 0x3fec8ed8344674f1ull,
    0x3fec7e942cd2cc10ull, 0x3fec6e22d28aa5b5ull, 0x3fec5d83d69c3c15ull,
    0x3fec4cb6e8a0df7cull, 0x3fec3bbbb693366cull, 0x3fec2a91ecc52a36ull,
    0x3fec193935d57cbdull, 0x3fec07b13aa503caull, 0x3febf5f9a24b8648ull,
    0x3febe412120c3773ull, 0x3febd1fa2d49cbf1ull, 0x3febbfb1957a2482ull,
    0x3feba3e88e5c39edull, 0x3feb7e2e7c3ed68eull, 0x3feb57aa912de205ull,
    0x3feb3059735c5e90ull, 0x3feb0837a370523aull, 0x3feadf417a62a16dull,
    0x3feab5732734fa47ull, 0x3fea8ac8ac79d249ull, 0x3fea5f3dddaa0225ull,
    0x3fea32ce5c4305efull, 0x3fea057594a84fc8ull, 0x3fe9d72ebac16dd6ull,
    0x3fe9a7f4c64dfe16ull, 0x3fe977c26ee7878aull, 0x3fe9469227a84b4bull,
    0x3fe9145e1a6cf381ull, 0x3fe8e12022a5ab3aull, 0x3fe8acd1c7a997f1ull,
    0x3fe8776c367dda86ull, 0x3fe840e83aff1d1dull, 0x3fe8093e385a3700ull,
    0x3fe7d06620bd8524ull, 0x3fe796576c292765ull, 0x3fe75b090e40447aull,
    0x3fe71e716af8a794ull, 0x3fe6e0864a0050d6ull, 0x3fe6a13cc8a9b946ull,
    0x3fe660894a2751ccull, 0x3fe61e5f65d4d978ull, 0x3fe5dab1d341202aull,
    0x3fe59572539c229bull, 0x3fe54e91981b7778ull, 0x3fe505ff24d0e46bull,
    0x3fe4bba92f53830aull, 0x3fe46f7c7879a3bdull, 0x3fe4216420369e50ull,
    0x3fe3d14972795a11ull, 0x3fe37f13aba2fbb6ull, 0x3fe32aa7b2d3fd8full,
    0x3fe2d3e7c7da540aull, 0x3fe27ab321f3dcf1ull, 0x3fe21ee57bd01fd8ull,
    0x3fe1c0568830ae9dull, 0x3fe15ed9491d3888ull, 0x3fe0fa3b41afe8adull,
    0x3fe0924377cc95c0ull, 0x3fe026b137474acaull,
};

// 0x7818bca0, 1/16 <= |x| < 0x3febb in the top 19 bits below the sign, about 0.865
inline double asinTable(double arg, uint32_t edx) {
    double x0 = arg, x1 = arg, x7 = arg;
    double x3 = real(ONE);
    x1 = mulsd(x1, x1);       // 0x7818bca0
    edx &= 0xffff;            // 0x7818bca4
    x3 = subsd(x3, x1);       // 0x7818bcaa
    x3 = sqrtsd(x3);          // 0x7818bcae
    double x2 = andpd(x7, HI6);  // 0x7818bcb2
    edx &= 0xfffffffc;        // 0x7818bcb6
    edx -= 0xfb00;            // 0x7818bcb9
    x1 = real(TBL_ROOT[edx / 4]);  // 0x7818bcbf
    x2 = orpd(x2, MID);       // 0x7818bcc8
    Xmm x4 = loadApd(TBL_ASIN[edx / 4][0], TBL_ASIN[edx / 4][1]);  // 0x7818bccc
    double x6 = x7;           // 0x7818bcd5
    x7 = addsd(x7, x2);       // 0x7818bcd9
    x0 = subsd(x0, x2);       // 0x7818bcdd
    x0 = mulsd(x0, x7);       // 0x7818bce1
    x6 = mulsd(x6, x1);       // 0x7818bce5
    x3 = mulsd(x3, x2);       // 0x7818bce9
    x1 = x6;                  // 0x7818bced
    x6 = addsd(x6, x3);       // 0x7818bcf1
    x0 = divsd(x0, x6);       // 0x7818bcf5
    x7 = real(C7);            // 0x7818bcf9
    double x5 = real(C3);     // 0x7818bd01
    x1 = subsd(x1, x3);       // 0x7818bd09
    const uint64_t sign = bits(x2) & SIGN;  // 0x7818bd0d, 0x7818bd16, 0x7818bd1f
    x3 = x1;                  // 0x7818bd12
    x1 = mulsd(x1, x1);       // 0x7818bd1b
    x6 = real(C5);            // 0x7818bd24
    x3 = mulsd(x3, x1);       // 0x7818bd2c
    x7 = mulsd(x7, x1);       // 0x7818bd30
    x4 = {real(bits(x4.lo) ^ sign), real(bits(x4.hi) ^ sign)};  // 0x7818bd37
    x5 = mulsd(x5, x3);       // 0x7818bd3b
    x3 = mulsd(x3, x1);       // 0x7818bd3f
    x6 = addsd(x6, x7);       // 0x7818bd43
    x6 = mulsd(x6, x3);       // 0x7818bd47
    x5 = addsd(x5, x4.lo);    // 0x7818bd4b
    x6 = addsd(x6, x5);       // 0x7818bd54
    x0 = addsd(x0, x6);       // 0x7818bd58
    x0 = addsd(x0, x4.hi);    // 0x7818bd4f, 0x7818bd5c
    return x0;
}

// 0x7818bd7c, 0x3febb <= top 19 bits < 0x3fefe, about 0.865 to 0.992: the table again, on the root
inline double asinTableRoot(double arg) {
    double x0 = arg, x1 = arg, x7 = arg;
    double x3 = real(ONE), x2 = real(HI6);
    x1 = mulsd(x1, x1);       // 0x7818bd7c
    x3 = subsd(x3, x1);       // 0x7818bd80
    x3 = sqrtsd(x3);          // 0x7818bd84
    uint32_t eax = (uint32_t)(bits(x7) >> 63) << 7;  // 0x7818bd88, the low lane's sign in bit 7
    x0 = andpd(x0, ~SIGN);    // 0x7818bd8c, 0x7818bd99
    x7 = andpd(x7, ABS6);     // 0x7818bd91
    x1 = x0;                  // 0x7818bd9e
    double x4 = real(ONE);    // 0x7818bda2
    double x6 = x7;           // 0x7818bdaa
    x1 = subsd(x1, x7);       // 0x7818bdae
    x7 = mulsd(x7, x7);       // 0x7818bdb2
    x0 = addsd(x0, x6);       // 0x7818bdb6
    x4 = subsd(x4, x7);       // 0x7818bdba
    x0 = mulsd(x0, x1);       // 0x7818bdbe
    x7 = x3;                  // 0x7818bdc2
    x2 = andpd(x2, bits(x3));  // 0x7818bdc6
    uint32_t edx = (uint32_t)((bits(x3) << 2) >> 48);  // 0x7818bdca, 0x7818bdcf
    x2 = orpd(x2, MID);       // 0x7818bdd4
    edx -= 0xfec0;            // 0x7818bdd8
    edx += edx;               // 0x7818bdde
    x7 = mulsd(x7, real(TBL_ROOT[edx / 2]));  // 0x7818bde0
    x6 = mulsd(x6, x2);       // 0x7818bde9
    Xmm x3p = loadApd(PI2_LO, PI2_HI);  // 0x7818bded
    x1 = mulsd(x1, x2);       // 0x7818bdf5
    x2 = mulsd(x2, x2);       // 0x7818bdf9
    x6 = subsd(x6, x7);       // 0x7818bdfd
    x6 = addsd(x6, x1);       // 0x7818be01
    x4 = subsd(x4, x2);       // 0x7818be05
    x7 = addsd(x7, x7);       // 0x7818be09
    double x5 = real(C3);     // 0x7818be0d
    x4 = subsd(x4, x0);       // 0x7818be15
    x7 = addsd(x7, x6);       // 0x7818be19
    x0 = real(C7);            // 0x7818be1d
    x4 = divsd(x4, x7);       // 0x7818be25
    x2 = real(C5);            // 0x7818be29
    x3p = subpd(x3p, loadApd(TBL_ASIN[edx / 2][0], TBL_ASIN[edx / 2][1]));  // 0x7818be31
    x1 = x6;                  // 0x7818be3a
    x6 = mulsd(x6, x6);       // 0x7818be3e
    eax &= 0x80;              // 0x7818be42
    eax <<= 8;                // 0x7818be47
    x0 = mulsd(x0, x6);       // 0x7818be4a
    x1 = mulsd(x1, x6);       // 0x7818be4e
    x5 = mulsd(x5, x1);       // 0x7818be55
    x1 = mulsd(x1, x6);       // 0x7818be59
    x0 = addsd(x0, x2);       // 0x7818be5d
    x0 = mulsd(x0, x1);       // 0x7818be65
    x5 = addsd(x5, x3p.lo);   // 0x7818be69
    const uint64_t x6sign = (uint64_t)eax << 48;  // 0x7818be61, 0x7818be6d
    x0 = addsd(x0, x5);       // 0x7818be72
    x0 = subsd(x0, x4);       // 0x7818be7b
    x0 = addsd(x0, x3p.hi);   // 0x7818be76, 0x7818be7f
    x0 = orpd(x0, x6sign);    // 0x7818be83
    return x0;
}

// 0x7818bea1, 2^-60 <= |x| < 1/16: the series, no table
inline double asinSmall(double arg) {
    double x0 = arg;
    Xmm x7 = {arg, arg};      // 0x7818bea1
    Xmm x6 = loadApd(P900L, P900H);  // 0x7818bea5
    Xmm x1 = {arg, x7.lo};    // 0x7818bead
    Xmm x2 = loadApd(P910L, P910H);  // 0x7818beb1
    Xmm x4 = loadApd(P920L, P920H);  // 0x7818beb9
    x7 = mulpd(x7, x7);       // 0x7818bec1
    x1 = mulpd(x1, x7);       // 0x7818bec8
    x6 = mulpd(x6, x7);       // 0x7818becc
    x7 = mulpd(x7, x7);       // 0x7818bed0
    double x3 = x1.lo;        // 0x7818bed4
    x1.lo = mulsd(x1.lo, x1.lo);  // 0x7818bed8
    x6 = addpd(x6, x2);       // 0x7818bedc
    x4 = mulpd(x4, x7);       // 0x7818bee0
    x1.lo = mulsd(x1.lo, x3);  // 0x7818bee4
    x6 = addpd(x6, x4);       // 0x7818bee8
    x1 = mulpd(x1, x6);       // 0x7818beec
    const double x2d = x1.hi;  // 0x7818bef0
    x1.lo = addsd(x1.lo, x2d);  // 0x7818bef5
    x0 = addsd(x0, x1.lo);    // 0x7818bef9
    return x0;
}

// 0x7818bf19, top 19 bits 0x3fefe or 0x3feff, about 0.992 to 1: pi/2 minus the series on the root, kept in two parts
inline double asinNearOne(double arg) {
    double x0 = arg, x1 = arg;
    Xmm x7 = {arg, 0};
    double x3d = real(ONE);
    x1 = mulsd(x1, x1);       // 0x7818bf19
    x3d = subsd(x3d, x1);     // 0x7818bf1d
    x3d = sqrtsd(x3d);        // 0x7818bf21
    uint32_t eax = (uint32_t)(bits(arg) >> 48);  // 0x7818bf25
    x7.lo = andpd(x7.lo, HI27);  // 0x7818bf2a
    Xmm x5 = {x3d, x3d};      // 0x7818bf32
    Xmm x3 = {andpd(x3d, HI27), 0};  // 0x7818bf37, the high lane is overwritten at 0x7818bf87
    x1 = x7.lo;               // 0x7818bf3f
    double x4 = real(ONE);    // 0x7818bf43
    Xmm x6 = {x7.lo, 0};      // 0x7818bf4b, the high lane is overwritten at 0x7818bfa5
    x0 = subsd(x0, x7.lo);    // 0x7818bf4f
    x7.lo = mulsd(x7.lo, x7.lo);  // 0x7818bf53
    x1 = addsd(x1, x1);       // 0x7818bf57
    x1 = mulsd(x1, x0);       // 0x7818bf5b
    x4 = subsd(x4, x7.lo);    // 0x7818bf5f
    x6.lo = x3.lo;            // 0x7818bf63
    x3.lo = mulsd(x3.lo, x3.lo);  // 0x7818bf67
    x0 = mulsd(x0, x0);       // 0x7818bf6b
    x4 = subsd(x4, x1);       // 0x7818bf6f
    x6.lo = subsd(x6.lo, x5.lo);  // 0x7818bf73
    x5.lo = addsd(x5.lo, x5.lo);  // 0x7818bf77
    x4 = subsd(x4, x3.lo);    // 0x7818bf7b
    Xmm x2 = loadApd(P900L, P900H);  // 0x7818bf7f
    x3 = {x5.hi, x5.hi};      // 0x7818bf87
    x4 = subsd(x4, x0);       // 0x7818bf8c
    x5.lo = addsd(x5.lo, x6.lo);  // 0x7818bf90
    x7 = {x3.hi, x3.hi};      // 0x7818bf94
    x3.lo = addsd(x3.lo, x3.lo);  // 0x7818bf99
    x5.lo = mulsd(x5.lo, x6.lo);  // 0x7818bf9d
    x4 = addsd(x4, x5.lo);    // 0x7818bfa1
    x6 = {x7.hi, x7.hi};      // 0x7818bfa5
    x4 = divsd(x4, x3.lo);    // 0x7818bfaa
    Xmm x1p = loadApd(P930L, P930H);  // 0x7818bfae
    x5 = loadApd(P910L, P910H);  // 0x7818bfb6
    Xmm x0p = loadApd(P920L, P920H);  // 0x7818bfbe
    x7 = mulpd(x7, x7);       // 0x7818bfc6
    x3.lo = x6.lo;            // 0x7818bfca
    x2 = mulpd(x2, x7);       // 0x7818bfce
    x6 = mulpd(x6, x7);       // 0x7818bfd2
    eax &= 0x8000;            // 0x7818bfd6
    x1p.lo = mulsd(x1p.lo, x7.lo);  // 0x7818bfdb
    x7 = mulpd(x7, x7);       // 0x7818bfdf
    x5 = addpd(x5, x2);       // 0x7818bfe3
    x2 = x6;                  // 0x7818bfe7
    x6.lo = mulsd(x6.lo, x6.lo);  // 0x7818bfeb
    x7 = mulpd(x7, x0p);      // 0x7818bfef
    x0p = loadApd(PI2_LO, PI2_HI);  // 0x7818bff3
    x2.lo = mulsd(x2.lo, x6.lo);  // 0x7818bffb
    x7 = addpd(x7, x5);       // 0x7818bfff
    x5 = {x1p.hi, x1p.hi};    // 0x7818c003
    x6.lo = mulsd(x6.lo, x2.lo);  // 0x7818c008
    x7 = mulpd(x7, x2);       // 0x7818c00f
    x1p.lo = addsd(x1p.lo, x5.lo);  // 0x7818c013
    x2 = {x7.hi, x7.hi};      // 0x7818c01b
    x1p.lo = mulsd(x1p.lo, x6.lo);  // 0x7818c020
    x6 = {x0p.hi, x0p.hi};    // 0x7818c024
    x7.lo = addsd(x7.lo, x2.lo);  // 0x7818c029
    x2.lo = x3.lo;            // 0x7818c02d
    const uint64_t x5sign = (uint64_t)eax << 48;  // 0x7818c017, 0x7818c031
    x3.lo = subsd(x3.lo, x6.lo);  // 0x7818c036
    x0p.lo = addsd(x0p.lo, x1p.lo);  // 0x7818c03a
    x6.lo = addsd(x6.lo, x3.lo);  // 0x7818c03e
    x7.lo = addsd(x7.lo, x4);  // 0x7818c042
    x2.lo = subsd(x2.lo, x6.lo);  // 0x7818c046
    x0p.lo = subsd(x0p.lo, x7.lo);  // 0x7818c04a
    x0p.lo = subsd(x0p.lo, x2.lo);  // 0x7818c04e
    x0p.lo = subsd(x0p.lo, x3.lo);  // 0x7818c052
    return orpd(x0p.lo, x5sign);  // 0x7818c056
}

// 0x7818c16f, |x| < 2^-60: x itself. a normal x jumps past at 0x7818c194. for a denormal or zero the addsd at
// 0x7818c196 flushes to a zero, the orpd then leaves x as it was, and 0x7818c19e only raises flags
inline double asinTiny(double arg) {
    double x0 = arg;
    const uint32_t edx = ((uint32_t)(bits(x0) >> 48) & 0x7ff0) - 0x10;  // 0x7818c180, 0x7818c185, 0x7818c18b
    if (edx >= 0x7fe0) {                                                // 0x7818c18e
        const double x6 = addsd(0.0, x0);                               // 0x7818c15d, 0x7818c196
        x0 = orpd(x0, bits(x6));                                        // 0x7818c19a
    }
    return x0;
}

// 0x781837f0 in a newton step
inline double asin(double arg) {
    const uint64_t argBits = bits(arg);
    uint32_t edx = (uint32_t)(argBits >> 44);  // 0x7818bc6e, 0x7818bc73
    uint32_t eax = edx & 0x7ffff;              // 0x7818bc89, 0x7818bc8e
    eax -= 0x3fb00;                            // 0x7818bc90
    if (eax < 0x3bb) return asinTable(arg, edx);  // 0x7818bc95
    eax -= 0x3bb;                              // 0x7818bd6e
    if (eax < 0x43) return asinTableRoot(arg);  // 0x7818bd73
    eax += 0x3bbb;                             // 0x7818be95
    if (eax < 0x3800) return asinSmall(arg);   // 0x7818be9a
    eax -= 0x3bfe;                             // 0x7818bf0b
    if (eax < 2) return asinNearOne(arg);      // 0x7818bf10
    eax += 0x3fefe;                            // 0x7818c068
    if (eax < 0x3ff00) return asinTiny(arg);   // 0x7818c06d

    // |x| >= 1 or nan
    const uint32_t lo = (uint32_t)argBits;                   // 0x7818c078
    const uint32_t hi = (uint32_t)(argBits >> 32) & 0x7fffffff;  // 0x7818c07c to 0x7818c085
    if (((0x3ff00000 - hi) | lo) == 0) {                     // 0x7818c08b to 0x7818c097
        // 0x7818c122: pi/2 with x's sign
        const double x0 = addsd(real(PI2_HI), real(PI2_LO));  // 0x7818c13a
        return orpd(x0, argBits & ~ABS);                      // 0x7818c13e, 0x7818c142
    }
    // 0x7818c0b6: lo - 1, then hi - 0x7ff00000 less the borrow, is not negative only for a nan
    if ((int32_t)(hi - 0x7ff00000u - (lo == 0 ? 1u : 0u)) >= 0) {  // 0x7818c0b6 to 0x7818c0c2
        // 0x7818c157: x + 0 quiets a nan and keeps its sign and payload, code 0x3f1 for 0x78190443. the handler's
        // arm 0x7819062d loads x again at 0x781905d6, the same quieted bits. then the matherr, the default one: rex5's
        // __defaultmatherr 0x41902c is 1 so __setusermatherr at 0x4093bd is skipped, 0x78131199 returns 0. errno gets
        // 0x21 at 0x781906ad: the only reader in the game, bloomoodll 0x1012f6b0, sets it to 0 first, so it is not kept
        return real(argBits | 0x0008000000000000ull);
    }
    // 0x7818c0c8: |x| > 1 and infinity: 0 * inf at 0x7818c0da gives the x86's default nan, code 0x3d for 0x78190443.
    // the handler's arm 0x781905bd keeps that value, for matherr and errno see the nan arm
    return real(0xfff8000000000000ull);
}

// 0x781c5944, set at 0x7818ac12 from 0x7814a71a: cpuid's sse2 bit and the os check 0x7814a6ca. no family test here,
// unlike newton's static crt
inline bool sse2Flag = true;

// 0x7818387f. the error exits (0x7818390a, 0x78183917) go through 0x7818ba57 and 0x7819099f, which store the value to
// a double and load it back
inline x87::DD asinX87(double arg, unsigned cw) {
    const uint64_t b = bits(arg);
    const uint32_t hi = (uint32_t)(b >> 32);
    const uint32_t ex = hi & 0x7ff00000u;  // 0x7818bae5
    if (ex == 0x7ff00000u) {
        // 0x781838fc: a nan is quieted by the fadd at 0x7818bad9 or already quiet, an infinity goes on
        if ((hi & 0xfffff) != 0 || (uint32_t)b != 0) return {real(b | 0x0008000000000000ull), 0.0};
        return {real(0xfff8000000000000ull), 0.0};  // 0x7818390c, the indefinite at 0x781c3170
    }
    if (ex >= 0x3ff00000u) {  // 0x7818389c
        if (ex > 0x3ff00000u || (hi & 0xfffff) != 0 || (uint32_t)b != 0) return {real(0xfff8000000000000ull), 0.0};
        // 0x781838e9: pi/2 in 64 bits at 0x781c317a, 0xc90fdaa22168c235
        const x87::DD half = {0x1.921fb54442d18p+0, 0x1.1a8p-54};
        return (hi & 0x80000000u) ? x87::neg(half) : half;  // 0x781838f1
    }
    const double a = x87::atPrecision(x87::two(1.0, arg), cw).h;   // 0x781838a3, 0x781838a5
    const double c = x87::atPrecision(x87::two(1.0, -arg), cw).h;  // 0x781838a7, 0x781838a9
    const double m = x87::atPrecision(x87::prod(a, c), cw).h;      // 0x781838ab
    const double s = (cw & 0x300) == 0 ? (double)(float)std::sqrt(m) : std::sqrt(m);  // 0x781838ad
    return x87::fpatan(arg, s);                                    // 0x781838af
}

// 0x781837f0
inline x87::DD asinEntry(double arg, unsigned mxcsr, unsigned cw) {
    if (sse2Flag && (mxcsr & 0x1f80) == 0x1f80 && (cw & 0x7f) == 0x7f) return {asin(arg), 0.0};
    return asinX87(arg, cw);
}

}  // namespace bloomoo::objects::msvcr80
