// newton's crt pow 0x10046bc0 and msvcr80's asin x87 path, by bases and arguments. no value here is from running the
// dll. the sse2 column is that path's listing run text line by line by a small interpreter over the dll's own tables,
// separately from the port; the x87 column is the listing's operations worked out by hand in exact arithmetic
#include <doctest.h>

#include "objects/newton_crt_pow.h"
#include "objects/x87_math.h"
#include <limits>

#include <cstring>

using namespace bloomoo::objects;

namespace {
uint32_t fbits(float f) {
    uint32_t u;
    std::memcpy(&u, &f, 4);
    return u;
}
const uint64_t kSse2[601] = {
    0x0000000000000000ull, 0x3ff0000000000000ull, 0x400125fbf2e62fe0ull,
    0x400ac976018846c1ull, 0x4012611190ebf1b8ull, 0x40177e0c99a432b0ull,
    0x401cb5a511980759ull, 0x402101e4cbdf15a0ull, 0x4023b2c48c61f7f3ull,
    0x40266c5416a3de3full, 0x40292db2ce6be4a4ull, 0x402bf62b3acf0058ull,
    0x402ec52785d02518ull, 0x4030cd14e204fb94ull, 0x40323a63499b0bc0ull,
    0x4033aa509de8eb26ull, 0x40351cb46b2355c6ull, 0x4036916b11bc5173ull,
    0x40380854f252aa67ull, 0x40398155c7d85b15ull, 0x403afc5423f26f60ull,
    0x403c79390523fecbull, 0x403df7ef80b7add0ull, 0x403f78647bfc9d8bull,
    0x40407d4338c79ff1ull, 0x40413f22a01aec08ull, 0x404201c900b722aeull,
    0x4042c52f731c4df5ull, 0x4043894f8c7de14full, 0x40444e2351cf651cull,
    0x404513a52c904021ull, 0x4045d9cfe10d60a0ull, 0x4046a09e85dd8236ull,
    0x4047680c7c67c2c1ull, 0x404830156a4ce198ull, 0x4048f8b5339269efull,
    0x4049c1e7f5749228ull, 0x404a8baa01c81221ull, 0x404b55f7dad8d51cull,
    0x404c20ce2fb56519ull, 0x404cec29d8d95f7bull, 0x404db807d52b48e9ull,
    0x404e84654743c4cfull, 0x404f513f72f59ca2ull, 0x40500f49dd879875ull,
    0x4050762fcfa77635ull, 0x4050dd505d42949full, 0x405144aa606f574dull,
    0x4051ac3cbf29c506ull, 0x405214066a9b4652ull, 0x40527c065e711394ull,
    0x4052e43ba03fe1b9ull, 0x40534ca53ef38748ull, 0x4053b5425249789dull,
    0x40541e11fa551a76ull, 0x405487135f0d05f7ull, 0x4054f045afe071eeull,
    0x405559a823540aaaull, 0x4055c339f6a594a1ull, 0x40562cfa6d75c6d1ull,
    0x405696e8d177d888ull, 0x4057010472264b3dull, 0x40576b4ca47c84b6ull,
    0x4057d5c0c2b4d801ull, 0x405840602c0aa4deull, 0x4058ab2a44803d66ull,
    0x4059161e74a84912ull, 0x4059813c297262a6ull, 0x4059ec82d3fab48dull,
    0x405a57f1e95c5c56ull, 0x405ac388e28662bdull, 0x405b2f473c131a0cull,
    0x405b9b2c7621b84bull, 0x405c073814320663ull, 0x405c73699d020054ull,
    0x405cdfc09a6d459dull, 0x405d4c3c994e3b69ull, 0x405db8dd2960c493ull,
    0x405e25a1dd2675a2ull, 0x405e928a49cc2cdbull, 0x405eff960710f846ull,
    0x405f6cc4af2e353eull, 0x405fda15dec0d67dull, 0x406023c49a59df8full,
    0x40605a8f29159110ull, 0x4060916a6d386ba3ull, 0x4060c8563970cb92ull,
    0x4060ff52616d889dull, 0x4061365eb9d567d7ull, 0x40616d7b183eeeb1ull,
    0x4061a4a7532891c3ull, 0x4061dbe341f13a60ull, 0x4062132ebcd11e41ull,
    0x40624a899cd2e4edull, 0x406281f3bbcd16beull, 0x4062b96cf45bd1b0ull,
    0x4062f0f521dac064ull, 0x4063288c205f4fe9ull, 0x40636031ccb3212full,
    0x406397e6044eb314ull, 0x4063cfa8a5544258ull, 0x406407798e8adcb2ull,
    0x40643f589f59a4b1ull, 0x40647745b7c343e7ull, 0x4064af40b8618951ull,
    0x4064e749826131c9ull, 0x40651f5ff77dd89dull, 0x40655783f9fe0e66ull,
    0x40658fb56caf9461ull, 0x4065c7f432e3baa9ull, 0x40660040306bdfb1ull,
    0x4066389949960f92ull, 0x406670ff6329c1baull, 0x4066a9726264b3b3ull,
    0x4066e1f22cf7dfaeull, 0x40671a7ea9048db3ull, 0x40675317bd197e4bull,
    0x40678bbd50302d83ull, 0x4067c46f49aa2d64ull, 0x4067fd2d914e96c1ull,
    0x406835f80f478f89ull, 0x40686eceac1fe5b2ull, 0x4068a7b150c0bdecull,
    0x4068e09fe66f5544ull, 0x4069199a56cad50full, 0x406952a08bca3843ull,
    0x40698bb26fba41b0ull, 0x4069c4cfed3b8254ull, 0x4069fdf8ef406f42ull,
    0x406a372d610b8675ull, 0x406a706d2e2d8203ull, 0x406aa9b842839924ull,
    0x406ae30e8a35ce88ull, 0x406b1c6ff1b54b83ull, 0x406b55dc65bac78cull,
    0x406b8f53d344fba5ull, 0x406bc8d627972136ull, 0x406c026350377bf5ull,
    0x406c3bfb3aedee7cull, 0x406c759dd5c29919ull, 0x406caf4b0efc8291ull,
    0x406ce902d5204a75ull, 0x406d22c516eee4a9ull, 0x406d5c91c3645de1ull,
    0x406d9668c9b6a8b0ull, 0x406dd04a195472ecull, 0x406e0a35a1e4031eull,
    0x406e442b53421db1ull, 0x406e7e2b1d80f1a1ull, 0x406eb834f0e70c74ull,
    0x406ef248bdee5531ull, 0x406f2c6675430e21ull, 0x406f668e07c2dd25ull,
    0x406fa0bf667bda66ull, 0x406fdafa82aba52dull, 0x40700a9fa6df3f56ull,
    0x407027c6dca7354aull, 0x407044f2db912a9cull, 0x407062239c969f8full,
    0x40707f5918c6b6ecull, 0x40709c934945d0eeull, 0x4070b9d2274d28b2ull,
    0x4070d715ac2a73ffull, 0x4070f45dd13f856aull, 0x407111aa9001f0adull,
    0x40712efbe1fab136ull, 0x40714c51c0c5d2d3ull, 0x407169ac26121c62ull,
    0x4071870b0ba0bc8aull, 0x4071a46e6b44f85cull, 0x4071c1d63ee3dbdcull,
    0x4071df428073ec53ull, 0x4071fcb329fcdc70ull, 0x40721a283597421aull,
    0x407237a19d6c4df7ull, 0x4072551f5bb58489ull, 0x407272a16abc78e6ull,
    0x40729027c4da88f8ull, 0x4072adb264789b3dull, 0x4072cb41440eddf3ull,
    0x4072e8d45e2487b7ull, 0x4073066bad4f9980ull, 0x407324072c34a1eeull,
    0x407341a6d58681ebull, 0x40735f4aa4063289ull, 0x40737cf292828c25ull,
    0x40739a9e9bd80eb3ull, 0x4073b84ebaf0ab3bull, 0x4073d602eac38e79ull,
    0x4073f3bb2654ec95ull, 0x4074117768b5cdf5ull, 0x40742f37ad03dd17ull,
    0x40744cfbee693570ull, 0x40746ac4281c3352ull, 0x40748890555f44c4ull,
    0x4074a6607180bb4eull, 0x4074c43477da9eb7ull, 0x4074e20c63d2809eull,
    0x4074ffe830d95103ull, 0x40751dc7da6b339eull, 0x40753bab5c0f5615ull,
    0x40755992b157c6fdull, 0x4075777dd5e14dacull, 0x4075956cc55342ccull,
    0x4075b35f7b5f69b1ull, 0x4075d155f3c1ca75ull, 0x4075ef502a408cbdull,
    0x40760d4e1aabd340ull, 0x40762b4fc0dd97faull, 0x4076495518b98904ull,
    0x4076675e1e2ce61full, 0x4076856acd2e5eddull, 0x4076a37b21bdf16aull,
    0x4076c18f17e4c9efull, 0x4076dfa6abb5229aull, 0x4076fdc1d94a2427ull,
    0x40771be09cc7c711ull, 0x40773a02f25ab540ull, 0x40775828d6382c4dull,
    0x40777652449de048ull, 0x4077947f39d1df0aull, 0x4077b2afb2227402ull,
    0x4077d0e3a9e60c83ull, 0x4077ef1b1d7b1c98ull, 0x40780d560948043full,
    0x40782b9469baf52full, 0x407849d63b49d905ull, 0x4078681b7a7237ebull,
    0x4078866423b91fa8ull, 0x4078a4b033ab0b22ull, 0x4078c2ffa6dbca49ull,
    0x4078e15279e66a6bull, 0x4078ffa8a96d1ef0ull, 0x40791e0232192a74ull,
    0x40793c5f109ac84bull, 0x40795abf41a91662ull, 0x40797922c201ff79ull,
    0x407997898e6a25c3ull, 0x4079b5f3a3accdd7ull, 0x4079d460fe9bc9feull,
    0x4079f2d19c0f65d7ull, 0x407a114578e6524dull, 0x407a2fbc920591e7ull,
    0x407a4e36e458655full, 0x407a6cb46cd03892ull, 0x407a8b3528648fb7ull,
    0x407aa9b91412f4e9ull, 0x407ac8402cdee5f7ull, 0x407ae6ca6fd1c281ull,
    0x407b0557d9faba58ull, 0x407b23e8686ebc2aull, 0x407b427c18486473ull,
    0x407b6112e6a7ecacull, 0x407b7facd0b31ac5ull, 0x407b9e49d39530d8ull,
    0x407bbce9ec7edd24ull, 0x407bdb8d18a62a3dull, 0x407bfa3355466f88ull,
    0x407c18dc9fa041e2ull, 0x407c3788f4f96490ull, 0x407c5638529cba63ull,
    0x407c74eab5da3717ull, 0x407c93a01c06d0e7ull, 0x407cb258827c725full,
    0x407cd113e699ec59ull, 0x407cefd245c2e838ull, 0x407d0e939d5fda56ull,
    0x407d2d57eaddf49eull, 0x407d4c1f2baf1963ull, 0x407d6ae95d49ce5bull,
    0x407d89b67d292fd7ull, 0x407da88688cce425ull, 0x407dc7597db90f19ull,
    0x407de62f597645d5ull, 0x407e0508199182aaull, 0x407e23e3bb9c1937ull,
    0x407e42c23d2baaa3ull, 0x407e61a39bda1a10ull, 0x407e8087d545812full,
    0x407e9f6ee71024feull, 0x407ebe58cee06ab0ull, 0x407edd458a60ccbcull,
    0x407efc35173fd015ull, 0x407f1b27732ff982ull, 0x407f3a1c9be7c323ull,
    0x407f59148f219217ull, 0x407f780f4a9bac45ull, 0x407f970ccc182e4dull,
    0x407fb60d115d0198ull, 0x407fd5101833d28bull, 0x407ff415de6a06dfull,
    0x4080098f30e85a0cull, 0x40801914d01e4b0cull, 0x4080289bcbc302efull,
    0x4080382422c4782cull, 0x408047add41266b0ull, 0x40805738de9e4b64ull,
    0x408066c5415b5fcbull, 0x40807652fb3e95a9ull, 0x408085e20b3e92b7ull,
    0x408095727053ac6eull, 0x4080a5042977e3d6ull, 0x4080b49735a6e16bull,
    0x4080c42b93ddf105ull, 0x4080d3c1431bfddeull, 0x4080e35842618e93ull,
    0x4080f2f090b0c13full, 0x4081028a2d0d479dull, 0x40811225167c6337ull,
    0x408121c14c04e1a4ull, 0x4081315eccaf18d0ull, 0x408140fd9784e34cull,
    0x4081509dab919cb5ull, 0x4081603f07e21e1aull, 0x40816fe1ab84ba78ull,
    0x40817f8595893b37ull, 0x40818f2ac500dcbbull, 0x40819ed138fe4afaull,
    0x4081ae78f0959e24ull, 0x4081be21eadc5749ull, 0x4081cdcc26e95d16ull,
    0x4081dd77a3d4f897ull, 0x4081ed2460b8d201ull, 0x4081fcd25cafed8cull,
    0x40820c8196d6a84dull, 0x40821c320e4ab526ull, 0x40822be3c22b19b7ull,
    0x40823b96b1982b56ull, 0x40824b4adbb38c1cull, 0x40825b003fa027eeull,
    0x40826ab6dc82319aull, 0x40827a6eb17f1ff1ull, 0x40828a27bdbdaaf5ull,
    0x408299e20065c909ull, 0x4082a99d78a0ac2bull, 0x4082b95a2598bf37ull,
    0x4082c9180679a331ull, 0x4082d8d71a702c97ull, 0x4082e89760aa60beull,
    0x4082f858d8577332ull, 0x4083081b80a7c31eull, 0x408317df58ccd8c5ull,
    0x408327a45ff962f3ull, 0x4083376a95613482ull, 0x40834731f83941e0ull,
    0x408356fa87b79ea1ull, 0x408366c443137b11ull, 0x4083768f298521d1ull,
    0x4083865b3a45f581ull, 0x4083962874906e61ull, 0x4083a5f6d7a0180cull,
    0x4083b5c662b18f28ull, 0x4083c59715027f2aull, 0x4083d568edd1a017ull,
    0x4083e53bec5eb452ull, 0x4083f5100fea866aull, 0x408404e557b6e6f4ull,
    0x408414bbc306aa6aull, 0x40842493511da709ull, 0x4084346c0140b2bfull,
    0x40844445d2b5a11bull, 0x40845420c4c3413cull, 0x408463fcd6b15bd2ull,
    0x408473da07c8b11aull, 0x408483b85752f6e7ull, 0x40849397c49ad6a8ull,
    0x4084a3784eebeb7eull, 0x4084b359f592c050ull, 0x4084c33cb7dccde1ull,
    0x4084d320951878f9ull, 0x4084e3058c951083ull, 0x4084f2eb9da2cbb9ull,
    0x408502d2c792c854ull, 0x408512bb09b708c0ull, 0x408522a463627253ull,
    0x4085328ed3e8cb8eull, 0x4085427a5a9eba59ull, 0x40855266f6d9c251ull,
    0x40856254a7f0430full, 0x408572436d397679ull, 0x40858233460d6f16ull,
    0x4085922431c51667ull, 0x4085a2162fba2b43ull, 0x4085b2093f47403cull,
    0x4085c1fd5fc7b9ffull, 0x4085d1f29097cdc3ull, 0x4085e1e8d1147fb2ull,
    0x4085f1e0209ba160ull, 0x408601d87e8bd03dull, 0x408611d1ea44740eull,
    0x408621cc6325bd71ull, 0x408631c7e890a458ull, 0x408641c479e6e691ull,
    0x408651c2168b0651ull, 0x408661c0bde048bcull, 0x408671c06f4ab47dull,
    0x408681c12a2f1052ull, 0x408691c2edf2e1abull, 0x4086a1c5b9fc6b41ull,
    0x4086b1c98db2abb6ull, 0x4086c1ce687d5c37ull, 0x4086d1d449c4ef23ull,
    0x4086e1db30f28eb4ull, 0x4086f1e31d701ba9ull, 0x408701ec0ea82bf9ull,
    0x408711f604060983ull, 0x40872200fcf5b0c7ull, 0x4087320cf8e3cf9cull,
    0x40874219f73dc3efull, 0x40875227f7719a84ull, 0x40876236f8ee0db4ull,
    0x40877246fb228435ull, 0x40878257fd7f0fe5ull, 0x40879269ff746c91ull,
    0x4087a27d0073fec7ull, 0x4087b290ffefd2a6ull, 0x4087c2a5fd5a9ab3ull,
    0x4087d2bbf827aeadull, 0x4087e2d2efcb0a6cull, 0x4087f2eae3b94cbaull,
    0x40880303d367b631ull, 0x4088131dbe4c2820ull, 0x40882338a3dd2370ull,
    0x408833548391c788ull, 0x408843715ce1d138ull, 0x4088538f2f4599a7ull,
    0x408863adfa361540ull, 0x408873cdbd2cd2a5ull, 0x408883ee77a3f9a0ull,
    0x4088941029164a1cull, 0x4088a432d0ff1b1dull, 0x4088b4566eda59bcull,
    0x4088c47b02248823ull, 0x4088d4a08a5abc8bull, 0x4088e4c706faa042ull,
    0x4088f4ee77826eb0ull, 0x40890516db70f457ull, 0x4089154032458de3ull,
    0x4089256a7b802731ull, 0x40893595b6a13a5full, 0x408945c1e329ced9ull,
    0x408955ef009b786cull, 0x4089661d0e785658ull, 0x4089764c0c431267ull,
    0x4089867bf97ee007ull, 0x408996acd5af7b60ull, 0x4089a6dea0592870ull,
    0x4089b7115900b22dull, 0x4089c744ff2b69a0ull, 0x4089d779925f2509ull,
    0x4089e7af12223f05ull, 0x4089f7e57dfb95aeull, 0x408a081cd57289c8ull,
    0x408a1855180efde6ull, 0x408a288e4559559aull, 0x408a38c85cda749eull,
    0x408a49035e1bbe03ull, 0x408a593f48a71364ull, 0x408a697c1c06d419ull,
    0x408a79b9d7c5dc66ull, 0x408a89f87b6f84b8ull, 0x408a9a38068fa0d6ull,
    0x408aaa7878b27f1full, 0x408abab9d164e7c2ull, 0x408acafc10341bffull,
    0x408adb3f34add55eull, 0x408aeb833e6044f5ull, 0x408afbc82cda12aaull,
    0x408b0c0dffaa5c70ull, 0x408b1c54b660b592ull, 0x408b2c9c508d25f5ull,
    0x408b3ce4cdc02963ull, 0x408b4d2e2d8aaed2ull, 0x408b5d786f7e17b0ull,
    0x408b6dc3932c372full, 0x408b7e0f98275193ull, 0x408b8e5c7e021b80ull,
    0x408b9eaa444fb94dull, 0x408baef8eaa3be54ull, 0x408bbf4870922c47ull,
    0x408bcf98d5af7284ull, 0x408bdfea19906d6bull, 0x408bf03c3bca65b9ull,
    0x408c008f3bf30fdcull, 0x408c10e319a08b51ull, 0x408c2137d46961ffull,
    0x408c318d6be48794ull, 0x408c41e3dfa958e2ull, 0x408c523b2f4f9b41ull,
    0x408c62935a6f7bf0ull, 0x408c72ec60a18f74ull, 0x408c8346417ed0ffull,
    0x408c93a0fca0a1d4ull, 0x408ca3fc91a0c8aaull, 0x408cb45900197118ull,
    0x408cc4b647a52afbull, 0x408cd51467dee9deull, 0x408ce57360620467ull,
    0x408cf5d330ca33c4ull, 0x408d0633d8b39313ull, 0x408d169557ba9ed7ull,
    0x408d26f7ad7c3463ull, 0x408d375ad995914bull, 0x408d47bedba452d6ull,
    0x408d5823b3467572ull, 0x408d6889601a5427ull, 0x408d78efe1bea80aull,
    0x408d895737d287b8ull, 0x408d99bf61f566c5ull, 0x408daa285fc7153dull,
    0x408dba9230e7bf17ull, 0x408dcafcd4f7ebb2ull, 0x408ddb684b987d4eull,
    0x408debd4946ab08cull, 0x408dfc41af101be6ull, 0x408e0caf9b2aaf33ull,
    0x408e1d1e585cb31full, 0x408e2d8de648c8b4ull, 0x408e3dfe4491e8d2ull,
    0x408e4e6f72db63baull, 0x408e5ee170c8e088ull, 0x408e6f543dfe5cc0ull,
    0x408e7fc7da202bcaull, 0x408e903c44d2f67full, 0x408ea0b17dbbbaacull,
    0x408eb127847fca9bull, 0x408ec19e58c4cc9aull, 0x408ed215fa30ba87ull,
    0x408ee28e6869e158ull, 0x408ef307a316e0a6ull, 0x408f0381a9deaa3bull,
    0x408f13fc7c68819dull, 0x408f24781a5bfb9dull, 0x408f34f48360fde4ull,
    0x408f4571b71fbe86ull, 0x408f55efb540c38dull, 0x408f666e7d6ce28eull,
    0x408f76ee0f4d4037ull, 0x408f876e6a8b4fe7ull, 0x408f97ef8ed0d33eull,
    0x408fa8717bc7d9b1ull, 0x408fb8f4311ac01eull, 0x408fc977ae743067ull,
    0x408fd9fbf37f2102ull, 0x408fea80ffe6d494ull, 0x408ffb06d356d98aull,
    0x409005c6b6bd84d6ull, 0x40900e0a66ffc4e0ull, 0x4090164e7a48648cull,
    0x40901e92f06dc09eull, 0x409026d7c9465abaull, 0x40902f1d04a8d93bull,
    0x40903762a26c06fbull, 0x40903fa8a266d325ull, 0x409047ef04705105ull,
    0x40905035c85fb7d2ull, 0x4090587cee0c6288ull, 0x409060c4754dcfadull,
    0x4090690c5dfba12aull, 0x40907154a7ed9c18ull, 0x4090799d52fba893ull,
    0x409081e65efdd189ull, 0x40908a2fcbcc4490ull, 0x40909279993f51b3ull,
    0x40909ac3c72f6b49ull, 0x4090a30e557525c8ull, 0x4090ab5943e93792ull,
    0x4090b3a4926478d2ull, 0x4090bbf040bfe347ull, 0x4090c43c4ed4921dull,
    0x4090cc88bc7bc1c1ull, 0x4090d4d5898ecfb4ull, 0x4090dd22b5e73a60ull,
    0x4090e570415ea0f0ull, 0x4090edbe2bcec323ull, 0x4090f60c75118122ull,
    0x4090fe5b1d00db57ull, 0x409106aa2376f244ull, 0x40910ef9884e0657ull,
    0x409117494b6077c4ull, 0x40911f996c88c65cull, 0x409127e9eba19162ull,
    0x4091303ac8859765ull, 0x4091388c030fb617ull, 0x409140dd9b1aea27ull,
    0x4091492f90824f19ull, 0x40915181e3211f1bull, 0x409159d492d2b2e5ull,
    0x409162279f72818dull, 0x40916a7b08dc2063ull, 0x409172ceceeb42caull,
    0x40917b22f17bba15ull, 0x409183777069755aull, 0x40918bcc4b908157ull,
    0x4091942182cd0843ull, 0x40919c7715fb51b1ull, 0x4091a4cd04f7c266ull,
    0x4091ad234f9edc38ull, 0x4091b579f5cd3de8ull, 0x4091bdd0f75fa2fdull,
    0x4091c6285432e3a4ull,
};
const uint32_t kX87At24[601] = {
    0x00000000u, 0x3f800000u, 0x40092fe0u, 0x40564bb0u, 0x4093088du, 0x40bbf065u, 0x40e5ad29u, 0x41080f26u,
    0x411d9624u, 0x413362a1u, 0x41496d96u, 0x415fb15au, 0x4176293cu, 0x418668a7u, 0x4191d31au, 0x419d5285u,
    0x41a8e5a3u, 0x41b48b59u, 0x41c042a8u, 0x41cc0aaeu, 0x41d7e2a1u, 0x41e3c9c8u, 0x41efbf7cu, 0x41fbc324u,
    0x4203ea1au, 0x4209f915u, 0x42100e48u, 0x4216297cu, 0x421c4a7cu, 0x4222711bu, 0x42289d29u, 0x422ece7fu,
    0x423504f4u, 0x423b4064u, 0x424180abu, 0x4247c5aau, 0x424e0f40u, 0x42545d50u, 0x425aafbfu, 0x42610671u,
    0x4267614fu, 0x426dc03fu, 0x4274232au, 0x427a89fcu, 0x42807a4fu, 0x4283b17eu, 0x4286ea83u, 0x428a2553u,
    0x428d61e6u, 0x4290a033u, 0x4293e033u, 0x429721ddu, 0x429a652au, 0x429daa13u, 0x42a0f090u, 0x42a4389bu,
    0x42a7822du, 0x42aacd41u, 0x42ae19d0u, 0x42b167d4u, 0x42b4b746u, 0x42b80824u, 0x42bb5a65u, 0x42beae06u,
    0x42c20301u, 0x42c55952u, 0x42c8b0f4u, 0x42cc09e1u, 0x42cf6417u, 0x42d2bf8fu, 0x42d61c47u, 0x42d97a3au,
    0x42dcd964u, 0x42e039c1u, 0x42e39b4du, 0x42e6fe05u, 0x42ea61e5u, 0x42edc6e9u, 0x42f12d0fu, 0x42f49452u,
    0x42f7fcb0u, 0x42fb6625u, 0x42fed0afu, 0x43011e25u, 0x4302d479u, 0x43048b53u, 0x430642b2u, 0x4307fa93u,
    0x4309b2f6u, 0x430b6bd9u, 0x430d253bu, 0x430edf1au, 0x43109976u, 0x4312544du, 0x43140f9eu, 0x4315cb68u,
    0x431787a9u, 0x43194461u, 0x431b018eu, 0x431cbf30u, 0x431e7d45u, 0x43203bccu, 0x4321fac5u, 0x4323ba2eu,
    0x43257a06u, 0x43273a4cu, 0x4328fb00u, 0x432abc20u, 0x432c7dabu, 0x432e3fa2u, 0x43300201u, 0x4331c4cau,
    0x433387fbu, 0x43354b93u, 0x43370f91u, 0x4338d3f5u, 0x433a98beu, 0x433c5debu, 0x433e237au, 0x433fe96du,
    0x4341afc0u, 0x43437675u, 0x43453d8bu, 0x434704ffu, 0x4348ccd3u, 0x434a9504u, 0x434c5d94u, 0x434e267fu,
    0x434fefc7u, 0x4351b96bu, 0x43538369u, 0x43554dc2u, 0x43571874u, 0x4358e380u, 0x435aaee3u, 0x435c7a9fu,
    0x435e46b1u, 0x4360131au, 0x4361dfdau, 0x4363acefu, 0x43657a58u, 0x43674817u, 0x43691629u, 0x436ae48eu,
    0x436cb346u, 0x436e8251u, 0x437051adu, 0x4372215bu, 0x4373f159u, 0x4375c1a8u, 0x43779246u, 0x43796334u,
    0x437b3470u, 0x437d05fbu, 0x437ed7d4u, 0x438054fdu, 0x43813e37u, 0x43822797u, 0x4383111du, 0x4383fac9u,
    0x4384e49au, 0x4385ce91u, 0x4386b8adu, 0x4387a2efu, 0x43888d55u, 0x438977dfu, 0x438a628eu, 0x438b4d61u,
    0x438c3858u, 0x438d2373u, 0x438e0eb2u, 0x438efa14u, 0x438fe599u, 0x4390d142u, 0x4391bd0du, 0x4392a8fbu,
    0x4393950bu, 0x4394813eu, 0x43956d93u, 0x43965a0au, 0x439746a3u, 0x4398335du, 0x43992039u, 0x439a0d37u,
    0x439afa55u, 0x439be795u, 0x439cd4f5u, 0x439dc276u, 0x439eb017u, 0x439f9dd9u, 0x43a08bbbu, 0x43a179bdu,
    0x43a267dfu, 0x43a35621u, 0x43a44483u, 0x43a53304u, 0x43a621a4u, 0x43a71063u, 0x43a7ff42u, 0x43a8ee3fu,
    0x43a9dd5bu, 0x43aacc95u, 0x43abbbefu, 0x43acab66u, 0x43ad9afcu, 0x43ae8ab0u, 0x43af7a81u, 0x43b06a71u,
    0x43b15a7eu, 0x43b24aa9u, 0x43b33af1u, 0x43b42b56u, 0x43b51bd9u, 0x43b60c79u, 0x43b6fd35u, 0x43b7ee0fu,
    0x43b8df05u, 0x43b9d018u, 0x43bac147u, 0x43bbb292u, 0x43bca3fau, 0x43bd957eu, 0x43be871du, 0x43bf78d9u,
    0x43c06ab0u, 0x43c15ca3u, 0x43c24eb2u, 0x43c340dcu, 0x43c43321u, 0x43c52582u, 0x43c617fdu, 0x43c70a94u,
    0x43c7fd45u, 0x43c8f011u, 0x43c9e2f9u, 0x43cad5fau, 0x43cbc916u, 0x43ccbc4cu, 0x43cdaf9du, 0x43cea308u,
    0x43cf968du, 0x43d08a2cu, 0x43d17de5u, 0x43d271b7u, 0x43d365a3u, 0x43d459a9u, 0x43d54dc9u, 0x43d64201u,
    0x43d73653u, 0x43d82abfu, 0x43d91f43u, 0x43da13e1u, 0x43db0897u, 0x43dbfd67u, 0x43dcf24fu, 0x43dde74fu,
    0x43dedc69u, 0x43dfd19bu, 0x43e0c6e5u, 0x43e1bc48u, 0x43e2b1c3u, 0x43e3a756u, 0x43e49d01u, 0x43e592c4u,
    0x43e6889fu, 0x43e77e92u, 0x43e8749du, 0x43e96abfu, 0x43ea60f9u, 0x43eb574bu, 0x43ec4db4u, 0x43ed4434u,
    0x43ee3accu, 0x43ef317bu, 0x43f02841u, 0x43f11f1eu, 0x43f21612u, 0x43f30d1du, 0x43f4043fu, 0x43f4fb77u,
    0x43f5f2c6u, 0x43f6ea2cu, 0x43f7e1a9u, 0x43f8d93cu, 0x43f9d0e5u, 0x43fac8a4u, 0x43fbc07au, 0x43fcb866u,
    0x43fdb069u, 0x43fea881u, 0x43ffa0afu, 0x44004c7au, 0x4400c8a7u, 0x440144deu, 0x4401c121u, 0x44023d6fu,
    0x4402b9c7u, 0x4403362au, 0x4403b298u, 0x44042f10u, 0x4404ab94u, 0x44052821u, 0x4405a4bau, 0x4406215du,
    0x44069e0au, 0x44071ac2u, 0x44079785u, 0x44081451u, 0x44089129u, 0x44090e0au, 0x44098af6u, 0x440a07edu,
    0x440a84edu, 0x440b01f8u, 0x440b7f0du, 0x440bfc2du, 0x440c7956u, 0x440cf68au, 0x440d73c8u, 0x440df10fu,
    0x440e6e61u, 0x440eebbdu, 0x440f6923u, 0x440fe693u, 0x4410640du, 0x4410e190u, 0x44115f1eu, 0x4411dcb6u,
    0x44125a57u, 0x4412d802u, 0x441355b7u, 0x4413d376u, 0x4414513eu, 0x4414cf10u, 0x44154cecu, 0x4415cad1u,
    0x441648c0u, 0x4416c6b9u, 0x441744bbu, 0x4417c2c7u, 0x441840dcu, 0x4418befbu, 0x44193d23u, 0x4419bb55u,
    0x441a3990u, 0x441ab7d4u, 0x441b3622u, 0x441bb479u, 0x441c32dau, 0x441cb144u, 0x441d2fb7u, 0x441dae33u,
    0x441e2cb9u, 0x441eab47u, 0x441f29dfu, 0x441fa881u, 0x4420272bu, 0x4420a5deu, 0x4421249au, 0x4421a360u,
    0x4422222fu, 0x4422a106u, 0x44231fe7u, 0x44239ed0u, 0x44241dc3u, 0x44249cbeu, 0x44251bc2u, 0x44259ad0u,
    0x442619e6u, 0x44269905u, 0x4427182cu, 0x4427975du, 0x44281696u, 0x442895d8u, 0x44291523u, 0x44299477u,
    0x442a13d3u, 0x442a9338u, 0x442b12a5u, 0x442b921bu, 0x442c119au, 0x442c9122u, 0x442d10b1u, 0x442d904au,
    0x442e0febu, 0x442e8f94u, 0x442f0f47u, 0x442f8f01u, 0x44300ec4u, 0x44308e8fu, 0x44310e63u, 0x44318e3fu,
    0x44320e24u, 0x44328e11u, 0x44330e06u, 0x44338e04u, 0x44340e09u, 0x44348e17u, 0x44350e2eu, 0x44358e4cu,
    0x44360e73u, 0x44368ea2u, 0x44370ed9u, 0x44378f19u, 0x44380f60u, 0x44388fb0u, 0x44391008u, 0x44399068u,
    0x443a10d0u, 0x443a9140u, 0x443b11b8u, 0x443b9238u, 0x443c12c0u, 0x443c9350u, 0x443d13e8u, 0x443d9488u,
    0x443e1530u, 0x443e95e0u, 0x443f1698u, 0x443f9757u, 0x4440181eu, 0x444098eeu, 0x444119c5u, 0x44419aa4u,
    0x44421b8bu, 0x44429c7au, 0x44431d70u, 0x44439e6eu, 0x44441f74u, 0x4444a081u, 0x44452196u, 0x4445a2b3u,
    0x444623d8u, 0x4446a504u, 0x44472638u, 0x4447a774u, 0x444828b7u, 0x4448aa02u, 0x44492b54u, 0x4449acaeu,
    0x444a2e0fu, 0x444aaf78u, 0x444b30e9u, 0x444bb260u, 0x444c33e0u, 0x444cb567u, 0x444d36f5u, 0x444db88bu,
    0x444e3a28u, 0x444ebbcdu, 0x444f3d79u, 0x444fbf2cu, 0x445040e7u, 0x4450c2a9u, 0x44514472u, 0x4451c643u,
    0x4452481bu, 0x4452c9fau, 0x44534be1u, 0x4453cdcfu, 0x44544fc4u, 0x4454d1c0u, 0x445553c4u, 0x4455d5cfu,
    0x445657e0u, 0x4456d9fau, 0x44575c1au, 0x4457de41u, 0x44586070u, 0x4458e2a6u, 0x445964e3u, 0x4459e726u,
    0x445a6971u, 0x445aebc4u, 0x445b6e1du, 0x445bf07du, 0x445c72e4u, 0x445cf552u, 0x445d77c7u, 0x445dfa44u,
    0x445e7cc7u, 0x445eff51u, 0x445f81e2u, 0x4460047au, 0x44608719u, 0x446109bfu, 0x44618c6bu, 0x44620f1fu,
    0x446291d9u, 0x4463149bu, 0x44639763u, 0x44641a32u, 0x44649d08u, 0x44651fe5u, 0x4465a2c8u, 0x446625b2u,
    0x4466a8a3u, 0x44672b9bu, 0x4467ae9au, 0x4468319fu, 0x4468b4abu, 0x446937bdu, 0x4469bad7u, 0x446a3df7u,
    0x446ac11eu, 0x446b444bu, 0x446bc77fu, 0x446c4abau, 0x446ccdfbu, 0x446d5143u, 0x446dd492u, 0x446e57e7u,
    0x446edb42u, 0x446f5ea5u, 0x446fe20du, 0x4470657du, 0x4470e8f3u, 0x44716c6fu, 0x4471eff2u, 0x4472737cu,
    0x4472f70cu, 0x44737aa2u, 0x4473fe3fu, 0x447481e2u, 0x4475058cu, 0x4475893cu, 0x44760cf3u, 0x447690b0u,
    0x44771473u, 0x4477983du, 0x44781c0du, 0x44789fe4u, 0x447923c1u, 0x4479a7a4u, 0x447a2b8eu, 0x447aaf7eu,
    0x447b3374u, 0x447bb770u, 0x447c3b73u, 0x447cbf7cu, 0x447d438cu, 0x447dc7a2u, 0x447e4bbdu, 0x447ecfe0u,
    0x447f5408u, 0x447fd837u, 0x44802e36u, 0x44807053u, 0x4480b274u, 0x4480f498u, 0x448136beu, 0x448178e8u,
    0x4481bb15u, 0x4481fd45u, 0x44823f78u, 0x448281aeu, 0x4482c3e7u, 0x44830624u, 0x44834863u, 0x44838aa5u,
    0x4483ccebu, 0x44840f33u, 0x4484517eu, 0x448493cdu, 0x4484d61eu, 0x44851873u, 0x44855acau, 0x44859d25u,
    0x4485df82u, 0x448621e2u, 0x44866446u, 0x4486a6acu, 0x4486e916u, 0x44872b82u, 0x44876df1u, 0x4487b064u,
    0x4487f2d9u, 0x44883551u, 0x448877ccu, 0x4488ba4au, 0x4488fccbu, 0x44893f4fu, 0x448981d6u, 0x4489c460u,
    0x448a06edu, 0x448a497du, 0x448a8c0fu, 0x448acea5u, 0x448b113du, 0x448b53d8u, 0x448b9676u, 0x448bd918u,
    0x448c1bbcu, 0x448c5e62u, 0x448ca10cu, 0x448ce3b9u, 0x448d2668u, 0x448d691au, 0x448dabd0u, 0x448dee88u,
    0x448e3143u,
};
const struct { double arg; uint32_t x87At24; } kAsin[] = {
    {0x0.0p+0, 0x00000000u},
    {0x1.56e1fc2f8f359p-997, 0x00000000u},
    {0x1.0624ddfffffffp-10, 0x3a831270u},
    {0x1.0000000000000p-2, 0x3e815f4eu},
    {0x1.0000000000000p-1, 0x3f060a92u},
    {-0x1.0000000000000p-1, 0xbf060a92u},
    {0x1.6a09e667f3bcdp-1, 0x3f490fdau},
    {0x1.fffffe0000000p-1, 0x3fc9048au},
    {-0x1.fffffe0000000p-1, 0xbfc9048au},
    {0x1.fffffffffffffp-1, 0x3fc90fdbu},
};
const struct { float div; uint32_t cs, sn; } kSphere[] = {
    {128.0f, 0x3f7fb10fu, 0x3d48fb25u},
    {256.0f, 0x3f7fec43u, 0x3cc90aa5u},
    {320.0f, 0x3f7ff35eu, 0x3ca0d6ceu},
    {1024.0f, 0x3f7ffec4u, 0x3bc90f7du},
};
}  // namespace

TEST_CASE("newton crt pow: the sse2 path by the listing, every base") {
    for (int i = 0; i <= 600; i++) CHECK(msvcr80::bits(newton_crt::powSse2(i)) == kSse2[i]);
}

TEST_CASE("newton crt pow: the x87 path at 24 bits, worked from the listing") {
    for (int i = 0; i <= 600; i++) CHECK(fbits(x87::toFloat(newton_crt::powX87(i, 0x7f))) == kX87At24[i]);
}

TEST_CASE("newton crt pow: the entry's tests") {
    // step state with the flag: sse2. flag clear, or an exception unmasked: x87
    CHECK(msvcr80::bits(newton_crt::pow(7, x87::kStepMxcsr, x87::kStepCw).h) == kSse2[7]);
    CHECK(fbits(x87::toFloat(newton_crt::pow(7, 0x1f00, x87::kStepCw))) == kX87At24[7]);
    CHECK(fbits(x87::toFloat(newton_crt::pow(7, x87::kStepMxcsr, 0x7e))) == kX87At24[7]);
    newton_crt::sse2Flag = false;
    CHECK(fbits(x87::toFloat(newton_crt::pow(7, x87::kStepMxcsr, x87::kStepCw))) == kX87At24[7]);
    newton_crt::sse2Flag = true;
}

TEST_CASE("msvcr80 asin: the x87 path at 24 bits, worked from the listing") {
    for (const auto& a : kAsin) CHECK(fbits(x87::toFloat(msvcr80::asinX87(a.arg, 0x7f))) == a.x87At24);
    // 0x781838e9 and the arms past it
    CHECK(fbits(x87::toFloat(msvcr80::asinX87(1.0, 0x7f))) == 0x3fc90fdbu);
    CHECK(fbits(x87::toFloat(msvcr80::asinX87(-1.0, 0x7f))) == 0xbfc90fdbu);
    CHECK(msvcr80::bits(msvcr80::asinX87(2.0, 0x7f).h) == 0xfff8000000000000ull);
    CHECK(msvcr80::bits(msvcr80::asinX87(1.5, 0x7f).h) == 0xfff8000000000000ull);
    CHECK(msvcr80::bits(msvcr80::asinX87(msvcr80::real(0x7ff0000000000000ull), 0x7f).h) == 0xfff8000000000000ull);
    CHECK(msvcr80::bits(msvcr80::asinX87(msvcr80::real(0x7ff0000000000123ull), 0x7f).h) == 0x7ff8000000000123ull);
    // the entry
    msvcr80::sse2Flag = false;
    CHECK(fbits(x87::toFloat(msvcr80::asinEntry(0.25, x87::kStepMxcsr, x87::kStepCw))) ==
          fbits(x87::toFloat(msvcr80::asinX87(0.25, 0x7f))));
    msvcr80::sse2Flag = true;
    CHECK(msvcr80::bits(msvcr80::asinEntry(0.25, x87::kStepMxcsr, x87::kStepCw).h) == msvcr80::bits(msvcr80::asin(0.25)));
}

TEST_CASE("sphere step: fcos and fsin of the register at 53 bits, 0x1002a461") {
    for (const auto& s : kSphere) {
        const double st = (double)0x1.921fa0p+2f / (double)s.div;
        CHECK(fbits(x87::toFloat(x87::fcos(st))) == s.cs);
        CHECK(fbits(x87::toFloat(x87::fsin(st))) == s.sn);
    }
}

TEST_CASE("script doubles in a step: each operation rounded to 24 bits from all the bits") {
    x87::inStep = false;
    CHECK(x87::fmul(0.1, 3.0) == 0.1 * 3.0);
    x87::inStep = true;
    // 1 + 2^-24 is a tie, even goes down; 1 + 3 * 2^-25 rounds up: a double's sum would be the same, a product not
    CHECK(x87::fadd(1.0, 0x1p-24) == 1.0);
    CHECK(x87::fadd(1.0, 0x3p-25) == 1.0 + 0x1p-23);
    CHECK(x87::fsub(1.0 + 0x1p-23, 0x1p-24) == 1.0);
    // a product just past a tie: (1 + 2^-24) (1 + 2^-52): in a double it rounds onto the tie and would go even
    CHECK(x87::fmul(1.0 + 0x1p-24, 1.0 + 0x1p-52) == 1.0 + 0x1p-23);
    CHECK(x87::fdiv(1.0, 3.0) == (double)(1.0f / 3.0f));
    // the register's range, past a float's
    CHECK(x87::fmul(0x1p100, 0x1p100) == 0x1p200);
    x87::inStep = false;
}

TEST_CASE("x87 arithmetic: an invalid operation gives the indefinite, a nan operand passes on quieted") {
    namespace xx = bloomoo::objects::x87;
    auto bits = [](double v) { uint64_t u; std::memcpy(&u, &v, 8); return u; };
    const double inf = std::numeric_limits<double>::infinity();
    // 0 / 0, inf - inf, 0 * inf, inf / inf: x86's negative quiet nan, which msvcr80 prints 1.#IND (wine: 1.#IND0)
    CHECK(bits(xx::fdiv(0.0, 0.0)) == 0xfff8000000000000ull);
    CHECK(bits(xx::fsub(inf, inf)) == 0xfff8000000000000ull);
    CHECK(bits(xx::fadd(inf, -inf)) == 0xfff8000000000000ull);
    CHECK(bits(xx::fmul(0.0, inf)) == 0xfff8000000000000ull);
    CHECK(bits(xx::fdiv(inf, inf)) == 0xfff8000000000000ull);
    // a nan operand: passed on, quieted; of two, the larger significand
    double q;
    uint64_t u = 0x7ff8000000000123ull;
    std::memcpy(&q, &u, 8);
    CHECK(bits(xx::fadd(q, 1.0)) == u);
    CHECK(bits(xx::fdiv(1.0, q)) == u);
    uint64_t s = 0x7ff0000000000001ull;  // signalling
    double sn;
    std::memcpy(&sn, &s, 8);
    CHECK(bits(xx::fmul(sn, 2.0)) == (s | 0x0008000000000000ull));
    // ordinary results are untouched
    CHECK(xx::fdiv(1.0, 0.0) == inf);
    CHECK(xx::fdiv(6.0, 3.0) == 2.0);
}
