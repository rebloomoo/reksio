#pragma once
// msvcr80.dll's atan, the one the game ships. the sse2 path is 0x7818c1ce, its _CI entry 0x7818c1b0 only moves st0 to the
// stack first. the entries 0x78183940 (atan) and 0x78183980 (_CIatan) take it when the flag at 0x781c5944 is set, mxcsr &
// 0x1f80 == 0x1f80 and the control word & 0x7f == 0x7f, so both inside a newton step and outside one. the x87 path
// 0x781839d8 is reached with the flag clear. no value here goes denormal from |x| at 2^-27 up, so flush to zero changes
// nothing: below that the arms are x87 ones, kept at the control word's precision. the constants are the dll's .rdata
#include <cstdint>
#include "objects/msvcr80_sincos.h"
#include "objects/x87_math.h"

#ifdef __clang__
#pragma clang fp contract(off)
#endif

namespace bloomoo::objects::msvcr80 {

// each pair is low lane, high lane
inline constexpr uint64_t AT_A0L = 0x3fd55555555554ebull, AT_A0H = 0x0000000000000000ull;  // 0x781aaa30
inline constexpr uint64_t AT_A1L = 0x3fc249249014497eull, AT_A1H = 0xbfc9999999976718ull;  // 0x781aaa40
inline constexpr uint64_t AT_A2L = 0x3fb7453ba342480full, AT_A2H = 0xbfbc71c4eebfb10eull;  // 0x781aaa50
inline constexpr uint64_t AT_A3L = 0x3fae9be97b0f8d08ull, AT_A3H = 0xbfb39ad683f878c6ull;  // 0x781aaa60
inline constexpr uint64_t AT_B0L = 0x3fd5555555555552ull, AT_B0H = 0x0000000000000000ull;  // 0x781aa9b0
inline constexpr uint64_t AT_B1L = 0x3fc249249246aa76ull, AT_B1H = 0xbfc99999999992acull;  // 0x781aa9c0
inline constexpr uint64_t AT_B2L = 0x3fb745d15933de8aull, AT_B2H = 0xbfbc71c71b835923ull;  // 0x781aa9d0
inline constexpr uint64_t AT_B3L = 0x3fb110f5eeb76ecaull, AT_B3H = 0xbfb3b1390a3b9899ull;  // 0x781aa9e0
inline constexpr uint64_t AT_B4L = 0x3faae4492fe3a600ull, AT_B4H = 0xbfae1c1704144b68ull;  // 0x781aa9f0
inline constexpr uint64_t AT_B5L = 0x3fa51fa164891abeull, AT_B5H = 0xbfa8171d55d53138ull;  // 0x781aaa00
inline constexpr uint64_t AT_B6L = 0x3f974721481ca2a2ull, AT_B6H = 0xbfa124ce2388f2cbull;  // 0x781aaa10
inline constexpr uint64_t AT_B7L = 0x3f66107c30e0b8a5ull, AT_B7H = 0xbf866e5652b14bbdull;  // 0x781aaa20
inline constexpr uint64_t AT_NORMAL = 0x0010000000000000ull;  // 0x781aaac0
inline constexpr uint64_t AT_HUGE = 0x434d02967c31cdb5ull;  // 0x781aaab8
inline constexpr uint64_t AT_32TH = 0x3fa0000000000000ull;  // 0x781aaaa8
inline constexpr uint64_t AT_27 = 0x3e40000000000000ull;  // 0x781aaab0
inline constexpr uint64_t AT_38 = 0x3fd8000000000000ull;  // 0x781aaaa0
inline constexpr uint64_t AT_8 = 0x4020000000000000ull;  // 0x781aaa98
inline constexpr uint64_t AT_IDX = 0x0000000000040201ull;  // 0x781aaa70
inline constexpr uint64_t AT_M1 = 0xbff0000000000000ull;  // 0x781aaa80
inline constexpr uint64_t AT_1 = 0x3ff0000000000000ull;  // 0x781aaa88
inline constexpr uint64_t AT_8B = 0x4020000000000000ull;  // 0x781aaa90
inline constexpr uint64_t AT_PI2 = 0x3ff921fb54442d18ull;  // 0x781aa9a0
inline constexpr uint64_t AT_MPI2 = 0xbff921fb54442d18ull;  // 0x781aa9a8

// 0x781b2ec8: 3 values per entry, angle high and low, then the point. the last, index 0x100, is pi / 2 for |x| from 8 up
inline constexpr uint64_t TBL_ATAN[257][3] = {
    {0x3f9ffd55b8000000ull, 0x3ded4bb12542779dull, 0x3fa0000000000000ull},
    {0x3faff55bb4000000ull, 0x3df967ef4e36cb28ull, 0x3fb0000000000000ull},
    {0x3fb7ee1824000000ull, 0x3e00178874609356ull, 0x3fb8000000000000ull},
    {0x3fbfd5ba98000000ull, 0x3e05617b6e32c898ull, 0x3fc0000000000000ull},
    {0x3fc3d6eee8000000ull, 0x3df8cc4d8b0d1d86ull, 0x3fc4000000000000ull},
    {0x3fc7b97b48000000ull, 0x3e1e72d811347b0bull, 0x3fc8000000000000ull},
    {0x3fcb90d750000000ull, 0x3e1493051022f622ull, 0x3fcc000000000000ull},
    {0x3fcf5b75f8000000ull, 0x3e02c80dd62adb8full, 0x3fd0000000000000ull},
    {0x3fd18bf5a0000000ull, 0x3e285f8bc130ca47ull, 0x3fd2000000000000ull},
    {0x3fd3627734000000ull, 0x3e283f5e5e69c5acull, 0x3fd4000000000000ull},
    {0x3fd530ad98000000ull, 0x3e151cd49db53370ull, 0x3fd6000000000000ull},
    {0x3fd6f61940000000ull, 0x3e1e4def08e71546ull, 0x3fd8000000000000ull},
    {0x3fd8b24d38000000ull, 0x3e14a1b256db42e9ull, 0x3fda000000000000ull},
    {0x3fda64eec0000000ull, 0x3e2e611fe5b6427dull, 0x3fdc000000000000ull},
    {0x3fdc0db4c8000000ull, 0x3e14ec9ef8cf8c64ull, 0x3fde000000000000ull},
    {0x3fddac6704000000ull, 0x3e161bb4f68adfc9ull, 0x3fe0000000000000ull},
    {0x3fdf40dd08000000ull, 0x3e2aa0a0be5c66d2ull, 0x3fe1000000000000ull},
    {0x3fe0657e94000000ull, 0x3e1b6619f8a92da8ull, 0x3fe2000000000000ull},
    {0x3fe1255d98000000ull, 0x3e3fde9547b50944ull, 0x3fe3000000000000ull},
    {0x3fe1e00ba8000000ull, 0x3e3ef7f59f9b5c83ull, 0x3fe4000000000000ull},
    {0x3fe2958e58000000ull, 0x3e2308e30dec318aull, 0x3fe5000000000000ull},
    {0x3fe345f01c000000ull, 0x3e19c6f76881089cull, 0x3fe6000000000000ull},
    {0x3fe3f13fb8000000ull, 0x3e13d2de87b3e2d2ull, 0x3fe7000000000000ull},
    {0x3fe4978fa0000000ull, 0x3e3934f7092419a8ull, 0x3fe8000000000000ull},
    {0x3fe538f578000000ull, 0x3e3c4830f5c8916bull, 0x3fe9000000000000ull},
    {0x3fe5d58984000000ull, 0x3e38b4d8c0801472ull, 0x3fea000000000000ull},
    {0x3fe66d6638000000ull, 0x3e223e086d22b203ull, 0x3feb000000000000ull},
    {0x3fe700a7c4000000ull, 0x3e2784633ce7965bull, 0x3fec000000000000ull},
    {0x3fe78f6bbc000000ull, 0x3e25d315e501a822ull, 0x3fed000000000000ull},
    {0x3fe819d0b4000000ull, 0x3e38ac52664089ddull, 0x3fee000000000000ull},
    {0x3fe89ff5fc000000ull, 0x3e3abf8fbd548cb4ull, 0x3fef000000000000ull},
    {0x3fe921fb54000000ull, 0x3e010b4611a62633ull, 0x3ff0000000000000ull},
    {0x3fe9a000a8000000ull, 0x3e235bd8e2b2823cull, 0x3ff0800000000000ull},
    {0x3fea1a25f0000000ull, 0x3e3641282f3a59e5ull, 0x3ff1000000000000ull},
    {0x3fea908af8000000ull, 0x3e32d8ea4ea2841aull, 0x3ff1800000000000ull},
    {0x3feb034f38000000ull, 0x3e092721e4177297ull, 0x3ff2000000000000ull},
    {0x3feb7291b4000000ull, 0x3e1c4b7b38ed8cf6ull, 0x3ff2800000000000ull},
    {0x3febde70ec000000ull, 0x3e2439fe6cba9539ull, 0x3ff3000000000000ull},
    {0x3fec470abc000000ull, 0x3e3969e8096a61dcull, 0x3ff3800000000000ull},
    {0x3fecac7c54000000ull, 0x3e3c237cf21b5c27ull, 0x3ff4000000000000ull},
    {0x3fed0ee224000000ull, 0x3e23886a64b27dceull, 0x3ff4800000000000ull},
    {0x3fed6e57cc000000ull, 0x3e3a78564d1388d7ull, 0x3ff5000000000000ull},
    {0x3fedcaf82c000000ull, 0x3e2c1a6f38198d31ull, 0x3ff5800000000000ull},
    {0x3fee24dd44000000ull, 0x3e190aba2fbd6309ull, 0x3ff6000000000000ull},
    {0x3fee7c2040000000ull, 0x3e31a87c3778f594ull, 0x3ff6800000000000ull},
    {0x3feed0d97c000000ull, 0x3e1208391ed9d61cull, 0x3ff7000000000000ull},
    {0x3fef232070000000ull, 0x3e3d758b8d41498cull, 0x3ff7800000000000ull},
    {0x3fef730bd0000000ull, 0x3e340fb4d9007888ull, 0x3ff8000000000000ull},
    {0x3fefc0b170000000ull, 0x3e2ec926bf666465ull, 0x3ff8800000000000ull},
    {0x3ff006132c000000ull, 0x3e41a6b0bb6687bfull, 0x3ff9000000000000ull},
    {0x3ff02abf68000000ull, 0x3e32f6d0ba07f176ull, 0x3ff9800000000000ull},
    {0x3ff04e6724000000ull, 0x3e4bd00eb85c4552ull, 0x3ffa000000000000ull},
    {0x3ff07113c4000000ull, 0x3e4549d108e15e27ull, 0x3ffa800000000000ull},
    {0x3ff092ce44000000ull, 0x3e48c29e61269f9bull, 0x3ffb000000000000ull},
    {0x3ff0b39f4c000000ull, 0x3e46511d724b268bull, 0x3ffb800000000000ull},
    {0x3ff0d38f2c000000ull, 0x3e16e827a42f23ddull, 0x3ffc000000000000ull},
    {0x3ff0f2a5d8000000ull, 0x3e3fff0263cd585dull, 0x3ffc800000000000ull},
    {0x3ff110eb00000000ull, 0x3e1fce7daed4d008ull, 0x3ffd000000000000ull},
    {0x3ff12e65f8000000ull, 0x3e419557641b49efull, 0x3ffd800000000000ull},
    {0x3ff14b1dd4000000ull, 0x3e3f90ce0eded2a9ull, 0x3ffe000000000000ull},
    {0x3ff1671958000000ull, 0x3e4101932a34b594ull, 0x3ffe800000000000ull},
    {0x3ff1825f04000000ull, 0x3e4a0186c7cd5b82ull, 0x3fff000000000000ull},
    {0x3ff19cf518000000ull, 0x3e48301ee6b48631ull, 0x3fff800000000000ull},
    {0x3ff1b6e190000000ull, 0x3e475df2236368cdull, 0x4000000000000000ull},
    {0x3ff1d02a2c000000ull, 0x3e46e70a78e851d9ull, 0x4000400000000000ull},
    {0x3ff1e8d470000000ull, 0x3e4e2eae52816b65ull, 0x4000800000000000ull},
    {0x3ff200e5ac000000ull, 0x3e406eb0e9bed3ceull, 0x4000c00000000000ull},
    {0x3ff21862f0000000ull, 0x3e4fd6f1b2910ec5ull, 0x4001000000000000ull},
    {0x3ff22f5124000000ull, 0x3e4ffb85a94a430eull, 0x4001400000000000ull},
    {0x3ff245b4f8000000ull, 0x3e4791888486a48cull, 0x4001800000000000ull},
    {0x3ff25b92ec000000ull, 0x3e417bd24514338eull, 0x4001c00000000000ull},
    {0x3ff270ef54000000ull, 0x3e3a53a249665394ull, 0x4002000000000000ull},
    {0x3ff285ce58000000ull, 0x3e3c9731fa293642ull, 0x4002400000000000ull},
    {0x3ff29a33f8000000ull, 0x3e37bdbea481da3eull, 0x4002800000000000ull},
    {0x3ff2ae2408000000ull, 0x3e4e991ca4052873ull, 0x4002c00000000000ull},
    {0x3ff2c1a240000000ull, 0x3e3d66dc360acb56ull, 0x4003000000000000ull},
    {0x3ff2d4b228000000ull, 0x3e01d1ae0e7bd892ull, 0x4003400000000000ull},
    {0x3ff2e75728000000ull, 0x3e20674a822dc7dfull, 0x4003800000000000ull},
    {0x3ff2f99488000000ull, 0x3e4b50da6122febcull, 0x4003c00000000000ull},
    {0x3ff30b6d78000000ull, 0x3e36a4da8589532cull, 0x4004000000000000ull},
    {0x3ff31ce4fc000000ull, 0x3e226268e9cd3682ull, 0x4004400000000000ull},
    {0x3ff32dfe00000000ull, 0x3e3c11c2172c6bceull, 0x4004800000000000ull},
    {0x3ff33ebb58000000ull, 0x3e3df782abf530b1ull, 0x4004c00000000000ull},
    {0x3ff34f1fb8000000ull, 0x3e48cf584980d79bull, 0x4005000000000000ull},
    {0x3ff35f2dc0000000ull, 0x3e400a0dd417c1d8ull, 0x4005400000000000ull},
    {0x3ff36ee7f0000000ull, 0x3e4512321da6fbedull, 0x4005800000000000ull},
    {0x3ff37e50b8000000ull, 0x3e38fe91c5f13d98ull, 0x4005c00000000000ull},
    {0x3ff38d6a6c000000ull, 0x3e2c266a5bb4e206ull, 0x4006000000000000ull},
    {0x3ff39c374c000000ull, 0x3e3238f7af78f7a2ull, 0x4006400000000000ull},
    {0x3ff3aab984000000ull, 0x3e420f935623cb63ull, 0x4006800000000000ull},
    {0x3ff3b8f330000000ull, 0x3e1859ea2ea8da37ull, 0x4006c00000000000ull},
    {0x3ff3c6e650000000ull, 0x3e267008eb5b1d9bull, 0x4007000000000000ull},
    {0x3ff3d494d8000000ull, 0x3e41f8ee4d8c3468ull, 0x4007400000000000ull},
    {0x3ff3e200ac000000ull, 0x3e45006cc570d645ull, 0x4007800000000000ull},
    {0x3ff3ef2b9c000000ull, 0x3e45ef249a156fa4ull, 0x4007c00000000000ull},
    {0x3ff3fc1768000000ull, 0x3e4bd42affebbe5cull, 0x4008000000000000ull},
    {0x3ff408c5c4000000ull, 0x3e42c5bb163f992dull, 0x4008400000000000ull},
    {0x3ff4153850000000ull, 0x3e40d97cc06c2894ull, 0x4008800000000000ull},
    {0x3ff42170a0000000ull, 0x3e4ae340d1e5c775ull, 0x4008c00000000000ull},
    {0x3ff42d7040000000ull, 0x3e31f9ec125611b7ull, 0x4009000000000000ull},
    {0x3ff43938a4000000ull, 0x3e35b4f1d47fe5a1ull, 0x4009400000000000ull},
    {0x3ff444cb3c000000ull, 0x3e37d780c613b6f7ull, 0x4009800000000000ull},
    {0x3ff4502968000000ull, 0x3e474fca44605208ull, 0x4009c00000000000ull},
    {0x3ff45b5480000000ull, 0x3e4b9a8d00cf2539ull, 0x400a000000000000ull},
    {0x3ff4664dd0000000ull, 0x3e3ce02f94e3b319ull, 0x400a400000000000ull},
    {0x3ff4711694000000ull, 0x3e3fedde1d92c3bcull, 0x400a800000000000ull},
    {0x3ff47bb004000000ull, 0x3e3c4732d68be634ull, 0x400ac00000000000ull},
    {0x3ff4861b4c000000ull, 0x3e2f7ce1fea982c3ull, 0x400b000000000000ull},
    {0x3ff490598c000000ull, 0x3e400af173c0fbdfull, 0x400b400000000000ull},
    {0x3ff49a6be0000000ull, 0x3e4061d292c3f0d9ull, 0x400b800000000000ull},
    {0x3ff4a45358000000ull, 0x3e38759bfd332878ull, 0x400bc00000000000ull},
    {0x3ff4ae10fc000000ull, 0x3e1962692c4fc176ull, 0x400c000000000000ull},
    {0x3ff4b7a5c8000000ull, 0x3e4392cd4c26fe1bull, 0x400c400000000000ull},
    {0x3ff4c112b8000000ull, 0x3e4cfbe3187dd199ull, 0x400c800000000000ull},
    {0x3ff4ca58c0000000ull, 0x3e13b78c88a26f4cull, 0x400cc00000000000ull},
    {0x3ff4d378c0000000ull, 0x3e3999a0cf1bd42dull, 0x400d000000000000ull},
    {0x3ff4dc73a0000000ull, 0x3e393f1b44494636ull, 0x400d400000000000ull},
    {0x3ff4e54a38000000ull, 0x3e4c7367beab998cull, 0x400d800000000000ull},
    {0x3ff4edfd64000000ull, 0x3e151079a0981511ull, 0x400dc00000000000ull},
    {0x3ff4f68de8000000ull, 0x3e433930bb269f3eull, 0x400e000000000000ull},
    {0x3ff4fefc94000000ull, 0x3e41c53cfb940a04ull, 0x400e400000000000ull},
    {0x3ff5074a28000000ull, 0x3e430956168f4910ull, 0x400e800000000000ull},
    {0x3ff50f7760000000ull, 0x3e4ea540045e84bbull, 0x400ec00000000000ull},
    {0x3ff51784f8000000ull, 0x3e40aa25cdb92387ull, 0x400f000000000000ull},
    {0x3ff51f739c000000ull, 0x3e4b1efb4d960003ull, 0x400f400000000000ull},
    {0x3ff5274400000000ull, 0x3e2dd4e551b9aeceull, 0x400f800000000000ull},
    {0x3ff52ef6c4000000ull, 0x3e47eea8b4210b39ull, 0x400fc00000000000ull},
    {0x3ff5368c94000000ull, 0x3e31e9cfc9a42e1bull, 0x4010000000000000ull},
    {0x3ff53e0608000000ull, 0x3e42634e9107312eull, 0x4010200000000000ull},
    {0x3ff54563c0000000ull, 0x3e318794c773e215ull, 0x4010400000000000ull},
    {0x3ff54ca64c000000ull, 0x3e4e7f48e86e8702ull, 0x4010600000000000ull},
    {0x3ff553ce48000000ull, 0x3e2408ec981357a9ull, 0x4010800000000000ull},
    {0x3ff55adc38000000ull, 0x3e3bab71a782c80aull, 0x4010a00000000000ull},
    {0x3ff561d0ac000000ull, 0x3e375b852ff61d4eull, 0x4010c00000000000ull},
    {0x3ff568ac28000000ull, 0x3e436d1ca43d8916ull, 0x4010e00000000000ull},
    {0x3ff56f6f30000000ull, 0x3e4d1f3537104891ull, 0x4011000000000000ull},
    {0x3ff5761a48000000ull, 0x3e23a2142ec6b750ull, 0x4011200000000000ull},
    {0x3ff57cade4000000ull, 0x3e37dba50fe7479aull, 0x4011400000000000ull},
    {0x3ff5832a80000000ull, 0x3e4932bb843423edull, 0x4011600000000000ull},
    {0x3ff5899094000000ull, 0x3e4a6fe4d58f1b6full, 0x4011800000000000ull},
    {0x3ff58fe094000000ull, 0x3e2384a92ddbf7f0ull, 0x4011a00000000000ull},
    {0x3ff5961ae8000000ull, 0x3e460c2594a368d4ull, 0x4011c00000000000ull},
    {0x3ff59c4004000000ull, 0x3e447f5e78ab521eull, 0x4011e00000000000ull},
    {0x3ff5a25050000000ull, 0x3e408a7300c61686ull, 0x4012000000000000ull},
    {0x3ff5a84c34000000ull, 0x3e23be0a215f8f50ull, 0x4012200000000000ull},
    {0x3ff5ae3410000000ull, 0x3e478e233a83e4acull, 0x4012400000000000ull},
    {0x3ff5b4084c000000ull, 0x3e4a08263a8e6771ull, 0x4012600000000000ull},
    {0x3ff5b9c948000000ull, 0x3e34c0d72e244c35ull, 0x4012800000000000ull},
    {0x3ff5bf775c000000ull, 0x3e43940431bd210bull, 0x4012a00000000000ull},
    {0x3ff5c512e8000000ull, 0x3e3c5bb9e8c1c10cull, 0x4012c00000000000ull},
    {0x3ff5ca9c44000000ull, 0x3dfaa57fd53cbaaeull, 0x4012e00000000000ull},
    {0x3ff5d013c4000000ull, 0x3dfadabd7e0aee86ull, 0x4013000000000000ull},
    {0x3ff5d579bc000000ull, 0x3e42a9fee487fcabull, 0x4013200000000000ull},
    {0x3ff5dace84000000ull, 0x3e34dff1c02e7eb5ull, 0x4013400000000000ull},
    {0x3ff5e01268000000ull, 0x3e38df7c9a75fae2ull, 0x4013600000000000ull},
    {0x3ff5e545b8000000ull, 0x3e3b1a4c79381d41ull, 0x4013800000000000ull},
    {0x3ff5ea68c0000000ull, 0x3e43bbfd3134acc0ull, 0x4013a00000000000ull},
    {0x3ff5ef7bcc000000ull, 0x3e466f2bd383f92dull, 0x4013c00000000000ull},
    {0x3ff5f47f24000000ull, 0x3e4f0412f8939478ull, 0x4013e00000000000ull},
    {0x3ff5f97314000000ull, 0x3e3254856d9dd5cbull, 0x4014000000000000ull},
    {0x3ff5fe57dc000000ull, 0x3e1a3d8504f0de87ull, 0x4014200000000000ull},
    {0x3ff6032dc0000000ull, 0x3e3db31f5cdeaec3ull, 0x4014400000000000ull},
    {0x3ff607f508000000ull, 0x3dfa3d5ccafdcb05ull, 0x4014600000000000ull},
    {0x3ff60cadf0000000ull, 0x3e0f22265c6a071cull, 0x4014800000000000ull},
    {0x3ff61158b8000000ull, 0x3e3e44d231f90cbeull, 0x4014a00000000000ull},
    {0x3ff615f5a0000000ull, 0x3e49c660234f23f5ull, 0x4014c00000000000ull},
    {0x3ff61a84e8000000ull, 0x3e301dd7838c7d99ull, 0x4014e00000000000ull},
    {0x3ff61f06c4000000ull, 0x3e45495c46b782afull, 0x4015000000000000ull},
    {0x3ff6237b74000000ull, 0x3e422c04afd7a5ffull, 0x4015200000000000ull},
    {0x3ff627e330000000ull, 0x3e24815d20954589ull, 0x4015400000000000ull},
    {0x3ff62c3e2c000000ull, 0x3e35153f86deec92ull, 0x4015600000000000ull},
    {0x3ff6308ca0000000ull, 0x3e450f714969afbbull, 0x4015800000000000ull},
    {0x3ff634cec4000000ull, 0x3e3badbbf36168e6ull, 0x4015a00000000000ull},
    {0x3ff63904c8000000ull, 0x3e44cd8c90418df9ull, 0x4015c00000000000ull},
    {0x3ff63d2ee4000000ull, 0x3dfc77ff464ba4ccull, 0x4015e00000000000ull},
    {0x3ff6414d44000000ull, 0x3de298f71d04facdull, 0x4016000000000000ull},
    {0x3ff6456018000000ull, 0x3e48ae3049917061ull, 0x4016200000000000ull},
    {0x3ff6496798000000ull, 0x3e2dc3d89d3a99a4ull, 0x4016400000000000ull},
    {0x3ff64d63ec000000ull, 0x3e0e12511525f2a5ull, 0x4016600000000000ull},
    {0x3ff6515540000000ull, 0x3e456f9ada35794cull, 0x4016800000000000ull},
    {0x3ff6553bc8000000ull, 0x3e2f8f30a067da76ull, 0x4016a00000000000ull},
    {0x3ff65917a8000000ull, 0x3e478e550cde766aull, 0x4016c00000000000ull},
    {0x3ff65ce910000000ull, 0x3e4b79ffe3d2e7d0ull, 0x4016e00000000000ull},
    {0x3ff660b02c000000ull, 0x3e1cda81794d2541ull, 0x4017000000000000ull},
    {0x3ff6646d1c000000ull, 0x3e48fe9ea5eefbf0ull, 0x4017200000000000ull},
    {0x3ff6682010000000ull, 0x3e4df4d31fcd70c1ull, 0x4017400000000000ull},
    {0x3ff66bc930000000ull, 0x3e3c7d911c0eee6bull, 0x4017600000000000ull},
    {0x3ff66f689c000000ull, 0x3e4f3766b894b59dull, 0x4017800000000000ull},
    {0x3ff672fe80000000ull, 0x3e4ffc7d02f89b98ull, 0x4017a00000000000ull},
    {0x3ff6768b00000000ull, 0x3e4996690df5852bull, 0x4017c00000000000ull},
    {0x3ff67a0e40000000ull, 0x3e3e3d2742f162ebull, 0x4017e00000000000ull},
    {0x3ff67d8860000000ull, 0x3e4de4cde4c9085aull, 0x4018000000000000ull},
    {0x3ff680f988000000ull, 0x3e4d939889f0ae31ull, 0x4018200000000000ull},
    {0x3ff68461dc000000ull, 0x3de4d78d157ee252ull, 0x4018400000000000ull},
    {0x3ff687c174000000ull, 0x3e42ecaa09544e51ull, 0x4018600000000000ull},
    {0x3ff68b1878000000ull, 0x3e4ce963043357d6ull, 0x4018800000000000ull},
    {0x3ff68e670c000000ull, 0x3df6a28a9e282be5ull, 0x4018a00000000000ull},
    {0x3ff691ad44000000ull, 0x3e4bbc4ac2c88d71ull, 0x4018c00000000000ull},
    {0x3ff694eb4c000000ull, 0x3e2a2c3b001d18c8ull, 0x4018e00000000000ull},
    {0x3ff6982138000000ull, 0x3e44ea82948cf8dfull, 0x4019000000000000ull},
    {0x3ff69b4f2c000000ull, 0x3e45fdabbef520cbull, 0x4019200000000000ull},
    {0x3ff69e7544000000ull, 0x3e445d6e69f296efull, 0x4019400000000000ull},
    {0x3ff6a1939c000000ull, 0x3e4633c1938e9425ull, 0x4019600000000000ull},
    {0x3ff6a4aa50000000ull, 0x3e4d562246bc8e5eull, 0x4019800000000000ull},
    {0x3ff6a7b980000000ull, 0x3e2d7d30339b7d85ull, 0x4019a00000000000ull},
    {0x3ff6aac140000000ull, 0x3e3b907909467e87ull, 0x4019c00000000000ull},
    {0x3ff6adc1b0000000ull, 0x3e28021f521e096cull, 0x4019e00000000000ull},
    {0x3ff6b0bae8000000ull, 0x3e086037d05ca8faull, 0x401a000000000000ull},
    {0x3ff6b3ad00000000ull, 0x3e3bf799b4676489ull, 0x401a200000000000ull},
    {0x3ff6b69814000000ull, 0x3e4540b076533be1ull, 0x401a400000000000ull},
    {0x3ff6b97c3c000000ull, 0x3e4d84f71fc8ea98ull, 0x401a600000000000ull},
    {0x3ff6bc5994000000ull, 0x3e32bf3b11977d7cull, 0x401a800000000000ull},
    {0x3ff6bf302c000000ull, 0x3e47e2fb0c763ca6ull, 0x401aa00000000000ull},
    {0x3ff6c20024000000ull, 0x3e22c3702f81afccull, 0x401ac00000000000ull},
    {0x3ff6c4c98c000000ull, 0x3e301c285cfffb93ull, 0x401ae00000000000ull},
    {0x3ff6c78c7c000000ull, 0x3e46f58cab24735bull, 0x401b000000000000ull},
    {0x3ff6ca4910000000ull, 0x3e195694d38764abull, 0x401b200000000000ull},
    {0x3ff6ccff54000000ull, 0x3e4b4c2930a4adbaull, 0x401b400000000000ull},
    {0x3ff6cfaf68000000ull, 0x3e35c847358f29f7ull, 0x401b600000000000ull},
    {0x3ff6d25958000000ull, 0x3e4a7aca1ada7c8aull, 0x401b800000000000ull},
    {0x3ff6d4fd40000000ull, 0x3e3f4c9bbedeb557ull, 0x401ba00000000000ull},
    {0x3ff6d79b30000000ull, 0x3e3a369de9f9da8dull, 0x401bc00000000000ull},
    {0x3ff6da333c000000ull, 0x3e42bcb7925188a0ull, 0x401be00000000000ull},
    {0x3ff6dcc578000000ull, 0x3e4dab2fe5ac6f37ull, 0x401c000000000000ull},
    {0x3ff6df51fc000000ull, 0x3e30a85ada634ba7ull, 0x401c200000000000ull},
    {0x3ff6e1d8d4000000ull, 0x3e350141972d7afbull, 0x401c400000000000ull},
    {0x3ff6e45a14000000ull, 0x3e496344f1054222ull, 0x401c600000000000ull},
    {0x3ff6e6d5d4000000ull, 0x3e2e9a4960de1ed7ull, 0x401c800000000000ull},
    {0x3ff6e94c20000000ull, 0x3e25e96402f41f4cull, 0x401ca00000000000ull},
    {0x3ff6ebbd0c000000ull, 0x3df42077226cd722ull, 0x401cc00000000000ull},
    {0x3ff6ee28a8000000ull, 0x3e21f21cd73fb01aull, 0x401ce00000000000ull},
    {0x3ff6f08f04000000ull, 0x3e4a1aff5e6a858full, 0x401d000000000000ull},
    {0x3ff6f2f038000000ull, 0x3e3085fa489ecf00ull, 0x401d200000000000ull},
    {0x3ff6f54c4c000000ull, 0x3e437f8725a7829aull, 0x401d400000000000ull},
    {0x3ff6f7a354000000ull, 0x3e4e2bcf4ac31fa1ull, 0x401d600000000000ull},
    {0x3ff6f9f564000000ull, 0x3e30fd3ef66c1c3bull, 0x401d800000000000ull},
    {0x3ff6fc4284000000ull, 0x3e40957f767b5ea8ull, 0x401da00000000000ull},
    {0x3ff6fe8ac8000000ull, 0x3e427f95cb5940faull, 0x401dc00000000000ull},
    {0x3ff700ce40000000ull, 0x3e30908bb26c8754ull, 0x401de00000000000ull},
    {0x3ff7030cf8000000ull, 0x3e3403196e341e77ull, 0x401e000000000000ull},
    {0x3ff7054700000000ull, 0x3e3b9c3d9a4e6f96ull, 0x401e200000000000ull},
    {0x3ff7077c68000000ull, 0x3e2fad1f7bd24cfeull, 0x401e400000000000ull},
    {0x3ff709ad3c000000ull, 0x3e35751e6e8b1342ull, 0x401e600000000000ull},
    {0x3ff70bd98c000000ull, 0x3e2b2c8660d4b2fdull, 0x401e800000000000ull},
    {0x3ff70e0164000000ull, 0x3e35c6050be5b49aull, 0x401ea00000000000ull},
    {0x3ff71024d4000000ull, 0x3e202019d6b1016cull, 0x401ec00000000000ull},
    {0x3ff71243e4000000ull, 0x3e4d88975e2b7f7eull, 0x401ee00000000000ull},
    {0x3ff7145eac000000ull, 0x3e004451c04b50d1ull, 0x401f000000000000ull},
    {0x3ff716752c000000ull, 0x3e4674230fe87b5eull, 0x401f200000000000ull},
    {0x3ff718877c000000ull, 0x3e20cbd14b345ee3ull, 0x401f400000000000ull},
    {0x3ff71a95a0000000ull, 0x3e3e0a4fa234ee85ull, 0x401f600000000000ull},
    {0x3ff71c9fa8000000ull, 0x3e4a20a593da4558ull, 0x401f800000000000ull},
    {0x3ff71ea5a4000000ull, 0x3e2cd1b9d467c728ull, 0x401fa00000000000ull},
    {0x3ff720a798000000ull, 0x3e46700f732d3334ull, 0x401fc00000000000ull},
    {0x3ff722a598000000ull, 0x3e2a2ba735456050ull, 0x401fe00000000000ull},
    {0x3ff7249fa8000000ull, 0x3e44cb510b51983dull, 0x4020000000000000ull},
    {0x3ff921fb54442d18ull, 0x3c91a62633145c07ull, 0x0000000000000048ull},
};

inline double atanPolyA(double t2, double t4) {
    Xmm x5 = loadApd(AT_A3L, AT_A3H);
    x5 = {x5.lo * t4, x5.hi * t4};
    x5 = {x5.lo + real(AT_A2L), x5.hi + real(AT_A2H)};
    x5 = {x5.lo * t4, x5.hi * t4};
    x5 = {x5.lo + real(AT_A1L), x5.hi + real(AT_A1H)};
    x5 = {x5.lo * t4, x5.hi * t4};
    x5 = {x5.lo + real(AT_A0L), x5.hi + real(AT_A0H)};
    return x5.lo * t2 + x5.hi;  // the mulsd leaves the high lane out, then the addsd of the swapped copy
}

inline double atanPolyB(double t2, double t4) {
    Xmm x5 = loadApd(AT_B7L, AT_B7H);
    const uint64_t c[7][2] = {{AT_B6L, AT_B6H}, {AT_B5L, AT_B5H}, {AT_B4L, AT_B4H}, {AT_B3L, AT_B3H},
                              {AT_B2L, AT_B2H}, {AT_B1L, AT_B1H}, {AT_B0L, AT_B0H}};
    for (auto& k : c) {
        x5 = {x5.lo * t4, x5.hi * t4};
        x5 = {x5.lo + real(k[0]), x5.hi + real(k[1])};
    }
    return x5.lo * t2 + x5.hi;
}

// 0x7818c1ce. the arms that leave through x87 arithmetic round at cw
inline x87::DD atanSse2(double arg, unsigned cw) {
    const double x2 = real(bits(arg) & 0x7fffffffffffffffull);  // 0x7818c1d6
    if (x2 != x2) return {real(bits(arg) | 0x0008000000000000ull), 0.0};  // 0x7818c472: 0x3eb to the error support, x back
    if (x2 >= real(AT_HUGE)) {
        // 0x7818c45d: pi / 2 by the sign plus a tiny, at the precision in force
        return x87::atPrecision({(bits(arg) >> 63) ? real(AT_MPI2) : real(AT_PI2), 0.0}, cw);
    }
    if (x2 < real(AT_32TH)) {
        if (x2 < real(AT_27)) {
            // 0x7818c400: a zero as it is. a denormal (0x7818c419): the product goes through a double, is 0, x itself at
            // the precision in force. from the smallest normal up (0x7818c436) the product stays in extended, 2^-1982 and
            // positive, so a tie at 24 bits goes up for a positive x and down in magnitude for a negative one
            if (x2 == 0.0) return {arg, 0.0};
            if (x2 < real(AT_NORMAL)) return x87::atPrecision({arg, 0.0}, cw);
            if ((cw & 0x300) == 0 && (bits(arg) & 0x1fffffffull) == 0x10000000ull) {
                const uint64_t down = bits(arg) & ~0x1fffffffull;
                return {real((bits(arg) >> 63) ? down : down + 0x20000000ull), 0.0};
            }
            return x87::atPrecision({arg, 0.0}, cw);
        }
        const double t2 = x2 * x2, t4 = t2 * t2;  // 0x7818c20a
        const double p = atanPolyA(t2, t4) * arg;  // 0x7818c246 to 0x7818c257
        return {arg - p, 0.0};
    }
    if (x2 < real(AT_38)) {
        const double t2 = x2 * x2, t4 = t2 * t2;  // 0x7818c278
        const double p = atanPolyB(t2, t4) * arg;  // 0x7818c2e4 to 0x7818c2f5
        return {arg - p, 0.0};
    }
    const uint64_t sign = bits(arg) ^ bits(x2);  // 0x7818c30c
    uint32_t idx = 0x100;
    double r;
    if (x2 < real(AT_8)) {
        // 0x7818c32a: x + 8's exponent and 8 bits less 0x40201
        idx = (uint32_t)(bits(x2 + real(AT_8B)) >> 44) - (uint32_t)AT_IDX;
        const double p = real(TBL_ATAN[idx][2]);
        r = (x2 - p) / (x2 * p + real(AT_1));  // 0x7818c34b to 0x7818c35f
    } else {
        r = real(AT_M1) / x2;  // 0x7818c369
    }
    const double t2 = r * r, t4 = t2 * t2;
    double x5 = atanPolyA(t2, t4) * r;   // 0x7818c3d0 to 0x7818c3e1
    x5 = x5 - real(TBL_ATAN[idx][1]);    // 0x7818c3e5
    x5 = x5 - r;                         // 0x7818c3e9
    const double x0 = real(TBL_ATAN[idx][0]) - x5;  // 0x7818c3ed
    return {real(bits(x0) | sign), 0.0};  // 0x7818c3f1
}

// 0x781839d8: a nan is quieted, an infinity gives +-pi/2 from 0x781c317a; 1 and fpatan at 64 bits, the old control word
// back on the way out through 0x7818ba57
inline x87::DD atanX87(double arg, unsigned cw) {
    const uint64_t b = bits(arg);
    if ((b >> 52 & 0x7ff) == 0x7ff) {
        if ((b & 0x000fffffffffffffull) != 0) return {real(b | 0x0008000000000000ull), 0.0};
        // 0x78183a23: pi / 2 from 0x781c317a, fchs for -infinity at 0x78183a32
        const x87::DD half = x87::round64({1.5707963267948966, 6.123233995736766e-17});
        return x87Out((b >> 63) ? x87::neg(half) : half, cw);
    }
    return x87Out(x87::fpatan(arg, 1.0), cw);
}

// 0x78183940, 0x78183980
inline x87::DD atanEntry(double arg, unsigned mxcsr, unsigned cw) {
    if (sse2Flag && (mxcsr & 0x1f80) == 0x1f80 && (cw & 0x7f) == 0x7f) return atanSse2(arg, cw);
    return atanX87(arg, cw);
}

// 0x78183a6a, _CIatan2: __cintrindisp2 0x7818c550 and the classifier 0x7818b8d7, table at 0x781c31a0 by the class of y and x
// (0x781c318c: normal, zero, nan, infinity; a double's denormal is normal in a register). 64 bits (0x133f), the old control
// word back at 0x7818c672 with st0 as it is. the error path 0x7818c6ff through _87except was read at its head only
inline x87::DD atan2Entry(double y, double x) {
    const uint64_t by = bits(y), bx = bits(x);
    const auto isNan = [](uint64_t b) { return (b >> 52 & 0x7ff) == 0x7ff && (b & 0x000fffffffffffffull) != 0; };
    const auto isInf = [](uint64_t b) { return (b & 0x7fffffffffffffffull) == 0x7ff0000000000000ull; };
    // fldpi: 0xc90fdaa22168c235 at 64 bits
    const x87::DD pi = x87::round64({3.141592653589793, 1.2246467991473532e-16});
    const bool ny = by >> 63, nx = bx >> 63;
    if (isNan(by) || isNan(bx)) {
        // 0x7818b9ad, 0x7818b9af, 0x7818b9d7: faddp quiets, of two the larger significand, on a tie the positive
        if (!isNan(bx)) return {real(by | 0x0008000000000000ull), 0.0};
        if (!isNan(by)) return {real(bx | 0x0008000000000000ull), 0.0};
        const uint64_t qy = by | 0x0008000000000000ull, qx = bx | 0x0008000000000000ull;
        const uint64_t my = qy & 0x7fffffffffffffffull, mx = qx & 0x7fffffffffffffffull;
        if (my != mx) return {real(my > mx ? qy : qx), 0.0};
        return {real(ny ? qx : qy), 0.0};
    }
    if (isInf(by) && isInf(bx)) return {real(0xfff8000000000000ull), 0.0};  // 0x7818ba16: the indefinite of 0x781c3170
    if (isInf(by) || x == 0.0) {
        if (y == 0.0) {
            // 0x7818c515 below: both zero
        } else {
            // 0x7818c538: pi / 2 from 0x781c317a by y's sign
            const x87::DD half = x87::round64({1.5707963267948966, 6.123233995736766e-17});
            return ny ? x87::neg(half) : half;
        }
    }
    if (y == 0.0 || isInf(bx)) {
        // 0x7818c515: x's sign gives pi or 0, y's sign the result's
        if (nx) return ny ? x87::neg(pi) : pi;
        return {ny ? -0.0 : 0.0, 0.0};
    }
    // 0x7818c4bc: fpatan of the magnitudes, pi less it for a negative x, fchs for a negative y
    x87::DD a = x87::fpatan(real(by & 0x7fffffffffffffffull), real(bx & 0x7fffffffffffffffull));
    if (nx) a = x87::round64(x87::add(pi, x87::neg(a)));
    return ny ? x87::neg(a) : a;
}

// 0x78184310: a control word other than 0x27f gets (cw & 0x300) | 0x7f at 0x7818bab5, which keeps the precision, so fsqrt
// rounds at the precision in force: 24 bits inside a newton step. a negative other than -0, and -infinity, give the
// indefinite of 0x781c3170, x86's negative quiet nan; a nan is quieted, +-0 and +infinity as they are
inline double sqrtEntry(double arg, unsigned cw) {
    const uint64_t b = bits(arg);
    if ((b >> 52 & 0x7ff) == 0x7ff && (b & 0x000fffffffffffffull) != 0) return real(b | 0x0008000000000000ull);
    if (b == 0x8000000000000000ull) return arg;
    if (b >> 63) return real(0xfff8000000000000ull);
    const double r = std::sqrt(arg);
    if ((cw & 0x300) != 0 || r == 0.0 || !(r < 1e300)) return r;
    // 24 bits from the 53 bit root and what is left of the square
    const x87::DD sq = x87::prod(r, r);
    const double rest = ((arg - sq.h) - sq.l) / (2.0 * r);
    return x87::round24({r, rest});
}

}  // namespace bloomoo::objects::msvcr80
