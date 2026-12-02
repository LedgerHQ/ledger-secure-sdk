#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "unity.h"

#include "rlp_item.h"
#include "os_utils.h"

typedef struct {
    const char *encoded;
    const char *payload;
} string_case_t;

typedef struct {
    const char *encoded;
    const char *reason;
} invalid_case_t;

typedef struct {
    const char *encoded;
    uint64_t    value;
} uint_case_t;

// clang-format off
static const string_case_t string_cases[] = {
    {"80", ""},
    {"00", "00"},
    {"7f", "7f"},
    {"8180", "80"},
    {"81ff", "ff"},
    {"83646f67", "646f67"},
    {"b7000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f202122232425262728292a2b2c2d2e2f30313233343536", "000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f202122232425262728292a2b2c2d2e2f30313233343536"},
    {"b838000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f202122232425262728292a2b2c2d2e2f3031323334353637", "000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f202122232425262728292a2b2c2d2e2f3031323334353637"},
    {"b8c8000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f202122232425262728292a2b2c2d2e2f303132333435363738393a3b3c3d3e3f404142434445464748494a4b4c4d4e4f505152535455565758595a5b5c5d5e5f606162636465666768696a6b6c6d6e6f707172737475767778797a7b7c7d7e7f808182838485868788898a8b8c8d8e8f909192939495969798999a9b9c9d9e9fa0a1a2a3a4a5a6a7a8a9aaabacadaeafb0b1b2b3b4b5b6b7b8b9babbbcbdbebfc0c1c2c3c4c5c6c7", "000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f202122232425262728292a2b2c2d2e2f303132333435363738393a3b3c3d3e3f404142434445464748494a4b4c4d4e4f505152535455565758595a5b5c5d5e5f606162636465666768696a6b6c6d6e6f707172737475767778797a7b7c7d7e7f808182838485868788898a8b8c8d8e8f909192939495969798999a9b9c9d9e9fa0a1a2a3a4a5a6a7a8a9aaabacadaeafb0b1b2b3b4b5b6b7b8b9babbbcbdbebfc0c1c2c3c4c5c6c7"},
    {"b9012c000306090c0f1215181b1e2124272a2d303336393c3f4245484b4e5154575a5d606366696c6f7275787b7e8184878a8d909396999c9fa2a5a8abaeb1b4b7babdc0c3c6c9cccfd2d5d8dbdee1e4e7eaedf0f3f6f9fcff0205080b0e1114171a1d202326292c2f3235383b3e4144474a4d505356595c5f6265686b6e7174777a7d808386898c8f9295989b9ea1a4a7aaadb0b3b6b9bcbfc2c5c8cbced1d4d7dadde0e3e6e9eceff2f5f8fbfe0104070a0d101316191c1f2225282b2e3134373a3d404346494c4f5255585b5e6164676a6d707376797c7f8285888b8e9194979a9da0a3a6a9acafb2b5b8bbbec1c4c7cacdd0d3d6d9dcdfe2e5e8ebeef1f4f7fafd000306090c0f1215181b1e2124272a2d303336393c3f4245484b4e5154575a5d606366696c6f7275787b7e81", "000306090c0f1215181b1e2124272a2d303336393c3f4245484b4e5154575a5d606366696c6f7275787b7e8184878a8d909396999c9fa2a5a8abaeb1b4b7babdc0c3c6c9cccfd2d5d8dbdee1e4e7eaedf0f3f6f9fcff0205080b0e1114171a1d202326292c2f3235383b3e4144474a4d505356595c5f6265686b6e7174777a7d808386898c8f9295989b9ea1a4a7aaadb0b3b6b9bcbfc2c5c8cbced1d4d7dadde0e3e6e9eceff2f5f8fbfe0104070a0d101316191c1f2225282b2e3134373a3d404346494c4f5255585b5e6164676a6d707376797c7f8285888b8e9194979a9da0a3a6a9acafb2b5b8bbbec1c4c7cacdd0d3d6d9dcdfe2e5e8ebeef1f4f7fafd000306090c0f1215181b1e2124272a2d303336393c3f4245484b4e5154575a5d606366696c6f7275787b7e81"},
};

static const invalid_case_t invalid_cases[] = {
    {"8100", "single byte below 0x80 in a string of one byte"},
    {"8105", "idem"},
    {"817f", "idem"},
    {"b800", "long form for length 0"},
    {"b837aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", "long form for length 55"},
    {"b90001aa", "leading zero in the length"},
    {"b9003caaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", "leading zero in the length"},
    {"f800", "long list form for length 0"},
    {"f837aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", "long list form for length 55"},
    {"fa00010000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000", "leading zero in the length"},
    {"83646f", "truncated payload"},
    {"b838aaaaaaaaaaaaaaaaaaaa", "truncated long payload"},
    {"c30102", "truncated list payload"},
    {"b9", "truncated length"},
    {"ba0100", "truncated length"},
    {"bb01000000", "truncated length"},
    {"f9", "truncated list length"},
    {"", "empty"},
};

static const string_case_t struct_cases[] = {
    {"c88363617483646f67", "[x636174,x646f67]"},
    {"c0", "[]"},
    {"c7c0c1c0c3c0c1c0", "[[],[[]],[[],[[]]]]"},
    {"c6827a77c10401", "[x7a77,[x04],x01]"},
    {"c4c2c0c0c0", "[[[],[]],[]]"},
    {"c3808080", "[x,x,x]"},
    {"f8629e000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1df83fb83c000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f202122232425262728292a2b2c2d2e2f303132333435363738393a3b7881ff", "[x000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d,[x000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f202122232425262728292a2b2c2d2e2f303132333435363738393a3b,x78],xff]"},
    {"f86c098504a817c80082520894000102030405060708090a0b0c0d0e0f10111213880de0b6b3a76400008025a0000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1fa0202122232425262728292a2b2c2d2e2f303132333435363738393a3b3c3d3e3f", "[x09,x04a817c800,x5208,x000102030405060708090a0b0c0d0e0f10111213,x0de0b6b3a7640000,x,x25,x000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f,x202122232425262728292a2b2c2d2e2f303132333435363738393a3b3c3d3e3f]"},
    {"b8383472d7fbe17a0129389332e605fba06bcb80b2b6c027ae2d9593ea489e0cbcbaecd82eccff3bd9fbcb84d7f50c72421934dbf048f6753ee9", "x3472d7fbe17a0129389332e605fba06bcb80b2b6c027ae2d9593ea489e0cbcbaecd82eccff3bd9fbcb84d7f50c72421934dbf048f6753ee9"},
    {"f90116949df5cddd67968904104ceafab86685f8eefede11f83bc0b83884e75dd9f52088ffbd3163d24ae6072f00e72a657e3d1689b64f02a0fb4572f243942bd551459cd2c74c64c00736c7251ab1b40d0df3a79bc0f8c1f83ab83869deacea7723cc1164581718e760f70a426f46525fc78bd9d428c49c5fb05986edfed493ef5aa6f6e33d8c306d76022fe8a9d05d0db450b4f882c2818ff8428196b83c8943338731df57361eb65e36a08d2095a15285832007d283d4071d31780b9e3e30b3a1e913cea16eecda3dbf80c795b61ddf0c90a9943e98d5a30aaf1c53c0b838b59a0ed940b6d4c4c17ad770405d0ecb824b740b088df5d587a1462d5b1387aea21c057cf01d714dccb8778daf66bfb7ebeaf29f6051d24ec0", "[x9df5cddd67968904104ceafab86685f8eefede11,[[],x84e75dd9f52088ffbd3163d24ae6072f00e72a657e3d1689b64f02a0fb4572f243942bd551459cd2c74c64c00736c7251ab1b40d0df3a79b],[],[[x69deacea7723cc1164581718e760f70a426f46525fc78bd9d428c49c5fb05986edfed493ef5aa6f6e33d8c306d76022fe8a9d05d0db450b4],[[x8f],[x96,x8943338731df57361eb65e36a08d2095a15285832007d283d4071d31780b9e3e30b3a1e913cea16eecda3dbf80c795b61ddf0c90a9943e98d5a30aaf,x1c,x53],[],xb59a0ed940b6d4c4c17ad770405d0ecb824b740b088df5d587a1462d5b1387aea21c057cf01d714dccb8778daf66bfb7ebeaf29f6051d24e],[]]]"},
    {"f9023bc0c0b838874633096f9d16c9c250352b48c7aa859e156153959792b644c66004f5d8b6570f5ba14a530e3b01bf20bc9a6e4e7f4036a7f83625c3869af901fcf9013bb8387eb7e9b02a232cfd9f877356a6dda9a5fccea05a64ed70b2b3d1c36c4fe241dc89a83ca388e3864a8977a9493f8996eacdcc0ba8d1ac30fdf879b8386bd9b4a91ecc5805888142abd4f3f7ad0613703d89a7096bea8dbd286005304fa870ed69579e2bd544370e8ad6165e76f1aeafb1a2f582fa858012fa440bb7bb81ee65bc8ccc9b6f1bd22198f72ea6faa2adb85c275983c4366d0eed7b6bdb406c8afa45a6bac8604d4e49431f118f995b4788b641ea5ff884b8824ed3fa0e9971ba2feed04fa64a14f1031d30b483a80e53612ed8dd66577b73fd6cbe51d8d8ebb96b9ee1f62e6c643b28b5503a5868dd60db0f4a8993bacb04f4eb8bb5f946374971b7e9c118a78228ecefb1328d9713291523e737c5e9f50b4ea3440d35c82f56820917243dab4e9df17ba4ef7ccc7aa0d615fa7f5ee0603af3c3f7f8bcf87580b838ee47967ba088dd0db4553ebc6f2657eacf3836d4cd027d641a865688bf2b8255126f3be512b6ef1161f618952e56218e68039216f1842455b83879fd1bb474c9ed2c7c1007d3c52de15b57795466accc8e56ef2f09b026427cf24ca559fd3b4700c22dfed6adb62a0a81793bc17d9b5b9d05f84081eab83c317cf151f4392241029f4bd0810ae3974dc302e33e3174a6e322c58ce0e39880e4d2f097a056340f686d96ce73a6543375c541abca6a9bc186b1e77c821364", "[[],[],x874633096f9d16c9c250352b48c7aa859e156153959792b644c66004f5d8b6570f5ba14a530e3b01bf20bc9a6e4e7f4036a7f83625c3869a,[[x7eb7e9b02a232cfd9f877356a6dda9a5fccea05a64ed70b2b3d1c36c4fe241dc89a83ca388e3864a8977a9493f8996eacdcc0ba8d1ac30fd,[x6bd9b4a91ecc5805888142abd4f3f7ad0613703d89a7096bea8dbd286005304fa870ed69579e2bd544370e8ad6165e76f1aeafb1a2f582fa,x8012fa440b,xbb81ee65bc8ccc9b6f1bd22198f72ea6faa2adb85c275983c4366d0eed7b6bdb406c8afa45a6bac8604d4e49431f118f995b4788b641ea,x5f],[x4ed3fa0e9971ba2feed04fa64a14f1031d30b483a80e53612ed8dd66577b73fd6cbe51d8d8ebb96b9ee1f62e6c643b28b5503a5868dd60db0f4a8993bacb04f4eb8bb5f946374971b7e9c118a78228ecefb1328d9713291523e737c5e9f50b4ea3440d35c82f56820917243dab4e9df17ba4ef7ccc7aa0d615fa7f5ee0603af3c3f7]],[[x,xee47967ba088dd0db4553ebc6f2657eacf3836d4cd027d641a865688bf2b8255126f3be512b6ef1161f618952e56218e68039216f1842455,x79fd1bb474c9ed2c7c1007d3c52de15b57795466accc8e56ef2f09b026427cf24ca559fd3b4700c22dfed6adb62a0a81793bc17d9b5b9d05],[xea,x317cf151f4392241029f4bd0810ae3974dc302e33e3174a6e322c58ce0e39880e4d2f097a056340f686d96ce73a6543375c541abca6a9bc186b1e77c],x1364]]]"},
    {"9440e3c0fe1e9d12ac98d37392b3b3c77006d7dbc6", "x40e3c0fe1e9d12ac98d37392b3b3c77006d7dbc6"},
    {"f8fef8c4f8c28059f8beb750de61bf0f2b333b6fcb3feab132d578a49f013121ae4debd3323661f8ae5c3f2cb1794ce3ee32d8432e0aedd820e2fe1fe5f3b33218d081dbb88223827fd937b35605489d84de3473ba26d22a87a3da9f775cd6811180eb94d3856ae253b79e879f387e0065aca23eaccfd9ecc036bedce7a6c1b707b6c5b380f505b8d3ee160b961b3ba9dd85c4998301696f1d27755a19bbe9341b944037d6753b223524c61246e10c92d1bde1611ad49f4c8854cb1823e8d3f4e14b00933041dc62b74d69a451970f3462eec527b8c82605bb2f8d7063ae832f9b382573edb246574c63813dc780f1b961605bb8f221459219b0738df2119c4d", "[[[x,x59,[x50de61bf0f2b333b6fcb3feab132d578a49f013121ae4debd3323661f8ae5c3f2cb1794ce3ee32d8432e0aedd820e2fe1fe5f3b33218d0,xdb,x23827fd937b35605489d84de3473ba26d22a87a3da9f775cd6811180eb94d3856ae253b79e879f387e0065aca23eaccfd9ecc036bedce7a6c1b707b6c5b380f505b8d3ee160b961b3ba9dd85c4998301696f1d27755a19bbe9341b944037d6753b223524c61246e10c92d1bde1611ad49f4c8854cb1823e8d3f4e14b00933041dc62]]],x4d69a451970f3462eec527b8c82605bb2f8d7063ae832f9b382573edb246574c63813dc780f1b961605bb8f221459219b0738df2119c4d]"},
    {"94346a9d3f84d424f5a1919843182295de2e676705", "x346a9d3f84d424f5a1919843182295de2e676705"},
    {"85670ea33081", "x670ea33081"},
    {"f8bdf8b7f87b85fcfadb1faff83ab83882b0ce290addee1a14f14af2ce3db63e873c7cd8736a8e6deb043e13f3b358c943659a5b9ddc92d8dfdd662dcbc0bc6efa86a27aa92d6389b75a70739ed0eee8158c942e178dedac22c6dca0d62e3d8f3d1c427ea6a273878a0691578cf68eeb26418888cb045bc82fbdce0300231c08c0f838b71a0937e31a654ffc667013bfe71066129ff4e531d7cc27359ccd7ab62a29025f0e7d7b13199c026901039e55c764e22cdcfc32acb35b7dc0c180c0", "[[[xfcfadb1faf,[x82b0ce290addee1a14f14af2ce3db63e873c7cd8736a8e6deb043e13f3b358c943659a5b9ddc92d8dfdd662dcbc0bc6efa86a27aa92d6389],x5a70739ed0eee8158c942e178dedac22c6dca0d62e3d8f3d1c427ea6a273878a0691578cf68eeb26418888cb045bc82fbdce0300231c08,[]],[x1a0937e31a654ffc667013bfe71066129ff4e531d7cc27359ccd7ab62a29025f0e7d7b13199c026901039e55c764e22cdcfc32acb35b7d]],[],[x],[]]"},
    {"f90239f901e3f83ef83b562264b71f41f933d63ebc3d453695fa0bcef1aea085a01cd8ca75a831caffd44ba2ed64822e46883ce952c08772d0ca4d570c5907449e4f4f0d9672c0f9019fd680941e3de605983ea03dec1b35777649af5bc4badf63f8fcb83847efca104430ce37593061b0cd1fe9150a55416dcfc9ab68857140fb97caa3a4112167b93d1a1bdf63f824f2253f568a7378bb25d5adbb12b83cd00835a6816f37c62715630c4a5ab3005037b55100bc3c2b8b46803b6c933b09446dce2174bf433a425e596ec168faedf8ca179406b89c5792c6a692b8824d8347e4dc892450fa9e82e3cecd148def2d7274c81ab9ae0a91c9bae805d318acda87707468ee55c7f7ed3705cd908292cc9c167ceb5b0da0d57d41d7c702f4adc7c3b528d19a1dff59167fdc575c11e2d1aa7ffe2d39030dffd00b0f5a415506fc082cd94a859f5fff491ac24e8d886f20efe08bd9c58a6b546a39ddf2e1e5512b856e9499e2c9b882b35820126b6e562541ddcad55055ee2d70603c588bfa2ebe0e41bf4c5c1cfb9657acc5a4fd60f031f9ce6f97a74ddc11da84a101242795bf92d210dcb891a8170eea89a53b913b00396a7920bedb15840e65ed24a9d72107241f3aac92869ec121bb34b5f9b27e44231957b3941354211e91a97f26995b71f8756ec3e3a331d5a793b79b8705aa8817c1bdbbb5df46a75c8ba5de26d76d850eb0cc296ebefdb90bd29250d4c53d9d6b7e26ee298b710efb8cebe6e3c563ce25058226dcd7d694a0d874358a60b88dce381ee4b3c3e039fd4a8fc657", "[[[[x56,x22,x64,x1f41f933d63ebc3d453695fa0bcef1aea085a01cd8ca75a831caffd44ba2ed64822e46883ce952c08772d0ca4d570c5907449e4f4f0d96],x72],[],[[x,x1e3de605983ea03dec1b35777649af5bc4badf63],[x47efca104430ce37593061b0cd1fe9150a55416dcfc9ab68857140fb97caa3a4112167b93d1a1bdf63f824f2253f568a7378bb25d5adbb12,xd00835a6816f37c62715630c4a5ab3005037b55100bc3c2b8b46803b6c933b09446dce2174bf433a425e596ec168faedf8ca179406b89c5792c6a692,x4d8347e4dc892450fa9e82e3cecd148def2d7274c81ab9ae0a91c9bae805d318acda87707468ee55c7f7ed3705cd908292cc9c167ceb5b0da0d57d41d7c702f4adc7c3b528d19a1dff59167fdc575c11e2d1aa7ffe2d39030dffd00b0f5a415506fc082cd94a859f5fff491ac24e8d886f20efe08bd9c58a6b546a39ddf2e1e5512b],x6e9499e2c9,xb35820126b6e562541ddcad55055ee2d70603c588bfa2ebe0e41bf4c5c1cfb9657acc5a4fd60f031f9ce6f97a74ddc11da84a101242795bf92d210dcb891a8170eea89a53b913b00396a7920bedb15840e65ed24a9d72107241f3aac92869ec121bb34b5f9b27e44231957b3941354211e91a97f26995b71f8756ec3e3a331d5a793]],x9b8705aa8817c1bdbbb5df46a75c8ba5de26d76d850eb0cc296ebefdb90bd29250d4c53d9d6b7e26ee298b710efb8cebe6e3c563ce2505,x26dc,[[xa0d874358a60b88dce381ee4b3c3e039fd4a8fc6,x57]]]"},
    {"c0", "[]"},
    {"82ac41", "xac41"},
    {"f888c0f885f882f875b83820f8c1fc81ce3dfaeab0a2fbadd2db05beb89561d2fa1efcad6023c85f859be922fae78566d08e15664706242ce257461b68a7e9ae10a015b7fbefac9ab4f32c0f38c55b6d6147e42df68fa03f8c6ca33d3ca66affe760cecff69cf7269def6446722e548abd45f9f53a7358e58a8006827214c982585182693e826c6469c0", "[[],[[[x20f8c1fc81ce3dfaeab0a2fbadd2db05beb89561d2fa1efcad6023c85f859be922fae78566d08e15664706242ce257461b68a7e9ae10a015,xfbefac9ab4f32c0f38c55b6d6147e42df68fa03f8c6ca33d3ca66affe760cecff69cf7269def6446722e548abd45f9f53a7358e58a8006,x7214],[x5851,x693e,x6c64],x69],[]]]"},
    {"f901c9f8c98225a7f888b882f12645ba4c0c9849cabc2328c65cc9ad78b71e5af12618b84acbb59cdb0aa5b12f711a0912e7229fc5a7baa8e65b5669887618574cccaf8311577078886a00ae01d93a4149e1bda677a89f7a8691ff899db328a3b861542ced1763d02e61e26c057ee5ba49d303a1fcd01aa73a6ff2cf3a4aae7a5eaff2a679e812f1620d0418c4504382a751f83ab8380588693d179434fa50cf2d8d4556ab34a44c26caadf7cce4b74ed00aba2cb16370500ee4f31330722ce5afff0ec7183dcac1f7c59b89e5e7f8faf8f8c0f89c941f60944061c7a0d6c1165cdf7ee0ab88eb8e33a882fcf3b882606f60ea9077d8c760079c83c9302f3d786c32f35e1aa39f039e39be6f5c34d4f60aef9386662be876d6f5b32d5ffe51bfb3a5dba639e19eff41d4141a2b471e59c7c75fe2ec6ad6e4dac8daf625c1f76424db8b328e0f6bf1ef94c052459bb7051781e43a9f0ffe52d2b0b7129b6efd8198074cb35533d817f4df7dd8a06eb2381780f856942c78f6ac1681f936cb5644c75c935d3ae40de7fd82ad86b83c4386a5414454af0c8376a72be0d8168a64926a2de24f2acf62adc533de5a270885391c78a65f91f4e6bb671310b4165dfbe8bee79df72a1225063316441e", "[[x25a7,[xf12645ba4c0c9849cabc2328c65cc9ad78b71e5af12618b84acbb59cdb0aa5b12f711a0912e7229fc5a7baa8e65b5669887618574cccaf8311577078886a00ae01d93a4149e1bda677a89f7a8691ff899db328a3b861542ced1763d02e61e26c057ee5ba49d303a1fcd01aa73a6ff2cf3a4aae7a5eaff2a679e812f1620d0418c450,x43,xa751],[x0588693d179434fa50cf2d8d4556ab34a44c26caadf7cce4b74ed00aba2cb16370500ee4f31330722ce5afff0ec7183dcac1f7c59b89e5e7]],[[[],[x1f60944061c7a0d6c1165cdf7ee0ab88eb8e33a8,xfcf3,x606f60ea9077d8c760079c83c9302f3d786c32f35e1aa39f039e39be6f5c34d4f60aef9386662be876d6f5b32d5ffe51bfb3a5dba639e19eff41d4141a2b471e59c7c75fe2ec6ad6e4dac8daf625c1f76424db8b328e0f6bf1ef94c052459bb7051781e43a9f0ffe52d2b0b7129b6efd8198074cb35533d817f4df7dd8a06eb23817],x,[x2c78f6ac1681f936cb5644c75c935d3ae40de7fd,xad86,x4386a5414454af0c8376a72be0d8168a64926a2de24f2acf62adc533de5a270885391c78a65f91f4e6bb671310b4165dfbe8bee79df72a1225063316]]],x44,x1e]"},
    {"82ffff", "xffff"},
    {"81fe", "xfe"},
    {"f843f841c382b37f81cdb83830869f6560e3cb08102e522a5d19c2c4db3a4b05a6ab774d43a90afc182d80d1bae4d52041d9b544802d67333e8ac458166a56ac7d45f33268", "[[[xb37f],xcd,x30869f6560e3cb08102e522a5d19c2c4db3a4b05a6ab774d43a90afc182d80d1bae4d52041d9b544802d67333e8ac458166a56ac7d45f332,x68]]"},
    {"c1c0", "[[]]"},
    {"80", "x"},
    {"825e91", "x5e91"},
    {"818e", "x8e"},
    {"81a2", "xa2"},
    {"f87e80f87af874f872b7cb3ea6631badb9493c342a39d2f947a7861136a4d1ec5d36d838255e333bc98791b3b28222a9fa1b608c0e709a709d203401fa0c2286f5b838864111950f91200bb077ad102135c7a1491e157e96cc8c4f01679f10ebc39232ba4099f2e80bab7676c4a8c14a1f1e39310ae2a57316ff06c0c081fec0", "[x,[[[xcb3ea6631badb9493c342a39d2f947a7861136a4d1ec5d36d838255e333bc98791b3b28222a9fa1b608c0e709a709d203401fa0c2286f5,x864111950f91200bb077ad102135c7a1491e157e96cc8c4f01679f10ebc39232ba4099f2e80bab7676c4a8c14a1f1e39310ae2a57316ff06]],[],[],xfe],[]]"},
    {"b744f53fef56439aa3911c8ebf487d2d602e640f024fda8989133bd8a869c912c2c93c6d5a88c2b6d5f9b832eb8cd8967c413814ffef41a3", "x44f53fef56439aa3911c8ebf487d2d602e640f024fda8989133bd8a869c912c2c93c6d5a88c2b6d5f9b832eb8cd8967c413814ffef41a3"},
    {"c2c0c0", "[[],[]]"},
    {"f89a8194b83c70a84de4af15fbefe3648a8c08b83e986e34aece8b2612608b12f1ab33544e0daedc1f79c17993bc94dc4dd2acea41386a1abf36db39d0ebc1ad03acf85081e181daf84ac581cb824561f83db838a96e9244feacb9c8156a81d412516cfb4dc4267834f7a0f827178656833c89fabeac5746aa60aa645c47c16d351aae3323e30547e8f8b24881d22e82d73281a2c782d64dc082a5d5", "[x94,x70a84de4af15fbefe3648a8c08b83e986e34aece8b2612608b12f1ab33544e0daedc1f79c17993bc94dc4dd2acea41386a1abf36db39d0ebc1ad03ac,[xe1,xda,[[xcb,x4561],[xa96e9244feacb9c8156a81d412516cfb4dc4267834f7a0f827178656833c89fabeac5746aa60aa645c47c16d351aae3323e30547e8f8b248,xd2,x2e],xd732,xa2]],[xd64d,[],xa5d5]]"},
    {"43", "x43"},
    {"b838c633d35da9c2c399a105e92768b87b9e7fc6cf77cde91819d99f3ced7ab4dc9fb74bc73e2a460fdb8926f42c350d06a74b8a0d16efa63e85", "xc633d35da9c2c399a105e92768b87b9e7fc6cf77cde91819d99f3ced7ab4dc9fb74bc73e2a460fdb8926f42c350d06a74b8a0d16efa63e85"},
    {"c1c0", "[[]]"},
    {"c1c0", "[[]]"},
    {"80", "x"},
    {"85fa909791c5", "xfa909791c5"},
    {"81c5", "xc5"},
    {"b773378db87e318aa474034eae9b99295f2b31f09006bda38cab4f049055148ad7f907263e44a137adf4ed84c084195accf239d5842dd9bf", "x73378db87e318aa474034eae9b99295f2b31f09006bda38cab4f049055148ad7f907263e44a137adf4ed84c084195accf239d5842dd9bf"},
    {"f83cc0b78f2bfaae2f140bb68fd2a6ceab9cc82ab0ff6580366548eca7663a55cf7b8ae9cfc50a8a1e3b84d22b5c8b20baee8a7c106c5cfd1cd1741281ff", "[[],x8f2bfaae2f140bb68fd2a6ceab9cc82ab0ff6580366548eca7663a55cf7b8ae9cfc50a8a1e3b84d22b5c8b20baee8a7c106c5cfd1cd174,x12,xff]"},
    {"f8738185f86cf86af85a94d6f01278c68742f512bbfaa1a68c0a2cad01fd75b83c5949763f3b6824ff1418b6f886f835d7d5653c88b0016b82596e0d9109a59a21e773b75696d76b2956244be6f65ad959f7182f2bfbf38d81d9bd34565085fa1d2bec73c28184c78584db0d0f4c5282a0d7808186", "[x85,[[[xd6f01278c68742f512bbfaa1a68c0a2cad01fd75,x5949763f3b6824ff1418b6f886f835d7d5653c88b0016b82596e0d9109a59a21e773b75696d76b2956244be6f65ad959f7182f2bfbf38d81d9bd3456,x50,xfa1d2bec73],[x84],[x84db0d0f4c,x52],xa0d7]],x,x86]"},
    {"857f3058033a", "x7f3058033a"},
    {"c4c0826c52", "[[],x6c52]"},
    {"eb94ae626049695270faf399bf192a595b4a4755921bd594a552741461af06aea78be2169cb6807d6d790e9e", "[xae626049695270faf399bf192a595b4a4755921b,[xa552741461af06aea78be2169cb6807d6d790e9e]]"},
    {"949f9e246d5b06e3dbbf7ec683c91997d32ef58713", "x9f9e246d5b06e3dbbf7ec683c91997d32ef58713"},
    {"f9021bf901dad894bd8e47d52bfd63b27b36c430e1a53d3dac1adc0f6c8185b83c9ba6f83223de95e4697105cb816854968481c2ab79f802a90504c34e003069379e33437b4fb01d24f0794ec47f63cfe8c99f1df1cc267e9e510bffe0f90148b882c0b3a4fe42b28ef4c9dffee0c2778e863e0d566870b226d776bf9b91d8828f64675997710e7d1a859c3dfd7cb5f95107f13f0e206ec657fa0066139ec225d9d59e2aa0b265d366ac9e5edf9812cf5736a099f1f33247fd99c94d493a115141aeb32c0c457d4ca3807aa0963a9ad3bf4ba967598078de71239cf2c381548f21aa2921c0f88781fbb882fc3b2eed449b4abdc6817361bb84b1bdd45e02ec6864e282a345d91c457250ad65aa3ba46e8045d988c29e549e5df5747e60ddd8570654495611124ef629a499f5be1b96552e0761efedbaf27e49ed210c1538e63fab95d163b6179f06d122eb4ab242840fd6d7790476fc9685aa6d2b06ba29639227fb177e216fd64b967447f9c680b838b4e1c97163efbcb8fff2004ca14c8c2c694c8a6e991aed6097439d30b08bdc5ee25bbcb79313bf76e269f7860a01479a1095931cfe8f312eb79223a30ca1063eff269f33e8d1ab122f85849b54afb64ad0843cd56eec1d7cde9949a4e15db196fd1c50deaa9b7e4385aa33bdbbfbc51eb83cc2815bfae7b13db324f28af15af1ebb1724b4dd6b23b76b20d9cf15670ea7b60bcb3749e6f3f41b6a9175a4342feffe3e6c3afcfbdbc96ea5753b5dd", "[[[xbd8e47d52bfd63b27b36c430e1a53d3dac1adc0f,x6c,x85],x9ba6f83223de95e4697105cb816854968481c2ab79f802a90504c34e003069379e33437b4fb01d24f0794ec47f63cfe8c99f1df1cc267e9e510bffe0,[xc0b3a4fe42b28ef4c9dffee0c2778e863e0d566870b226d776bf9b91d8828f64675997710e7d1a859c3dfd7cb5f95107f13f0e206ec657fa0066139ec225d9d59e2aa0b265d366ac9e5edf9812cf5736a099f1f33247fd99c94d493a115141aeb32c0c457d4ca3807aa0963a9ad3bf4ba967598078de71239cf2c381548f21aa2921,[],[xfb,xfc3b2eed449b4abdc6817361bb84b1bdd45e02ec6864e282a345d91c457250ad65aa3ba46e8045d988c29e549e5df5747e60ddd8570654495611124ef629a499f5be1b96552e0761efedbaf27e49ed210c1538e63fab95d163b6179f06d122eb4ab242840fd6d7790476fc9685aa6d2b06ba29639227fb177e216fd64b967447f9c6,x],xb4e1c97163efbcb8fff2004ca14c8c2c694c8a6e991aed6097439d30b08bdc5ee25bbcb79313bf76e269f7860a01479a1095931cfe8f312e],x9223a30ca1063eff269f33e8d1ab122f85849b54afb64ad0843cd56eec1d7cde9949a4e15db196fd1c50deaa9b7e4385aa33bdbbfbc51e],xc2815bfae7b13db324f28af15af1ebb1724b4dd6b23b76b20d9cf15670ea7b60bcb3749e6f3f41b6a9175a4342feffe3e6c3afcfbdbc96ea5753b5dd]"},
    {"f9014a8aaaaaaaaaaaaaaaaaaaaa8aaaaaaaaaaaaaaaaaaaaa8aaaaaaaaaaaaaaaaaaaaa8aaaaaaaaaaaaaaaaaaaaa8aaaaaaaaaaaaaaaaaaaaa8aaaaaaaaaaaaaaaaaaaaa8aaaaaaaaaaaaaaaaaaaaa8aaaaaaaaaaaaaaaaaaaaa8aaaaaaaaaaaaaaaaaaaaa8aaaaaaaaaaaaaaaaaaaaa8aaaaaaaaaaaaaaaaaaaaa8aaaaaaaaaaaaaaaaaaaaa8aaaaaaaaaaaaaaaaaaaaa8aaaaaaaaaaaaaaaaaaaaa8aaaaaaaaaaaaaaaaaaaaa8aaaaaaaaaaaaaaaaaaaaa8aaaaaaaaaaaaaaaaaaaaa8aaaaaaaaaaaaaaaaaaaaa8aaaaaaaaaaaaaaaaaaaaa8aaaaaaaaaaaaaaaaaaaaa8aaaaaaaaaaaaaaaaaaaaa8aaaaaaaaaaaaaaaaaaaaa8aaaaaaaaaaaaaaaaaaaaa8aaaaaaaaaaaaaaaaaaaaa8aaaaaaaaaaaaaaaaaaaaa8aaaaaaaaaaaaaaaaaaaaa8aaaaaaaaaaaaaaaaaaaaa8aaaaaaaaaaaaaaaaaaaaa8aaaaaaaaaaaaaaaaaaaaa8aaaaaaaaaaaaaaaaaaaaa", "[xaaaaaaaaaaaaaaaaaaaa,xaaaaaaaaaaaaaaaaaaaa,xaaaaaaaaaaaaaaaaaaaa,xaaaaaaaaaaaaaaaaaaaa,xaaaaaaaaaaaaaaaaaaaa,xaaaaaaaaaaaaaaaaaaaa,xaaaaaaaaaaaaaaaaaaaa,xaaaaaaaaaaaaaaaaaaaa,xaaaaaaaaaaaaaaaaaaaa,xaaaaaaaaaaaaaaaaaaaa,xaaaaaaaaaaaaaaaaaaaa,xaaaaaaaaaaaaaaaaaaaa,xaaaaaaaaaaaaaaaaaaaa,xaaaaaaaaaaaaaaaaaaaa,xaaaaaaaaaaaaaaaaaaaa,xaaaaaaaaaaaaaaaaaaaa,xaaaaaaaaaaaaaaaaaaaa,xaaaaaaaaaaaaaaaaaaaa,xaaaaaaaaaaaaaaaaaaaa,xaaaaaaaaaaaaaaaaaaaa,xaaaaaaaaaaaaaaaaaaaa,xaaaaaaaaaaaaaaaaaaaa,xaaaaaaaaaaaaaaaaaaaa,xaaaaaaaaaaaaaaaaaaaa,xaaaaaaaaaaaaaaaaaaaa,xaaaaaaaaaaaaaaaaaaaa,xaaaaaaaaaaaaaaaaaaaa,xaaaaaaaaaaaaaaaaaaaa,xaaaaaaaaaaaaaaaaaaaa,xaaaaaaaaaaaaaaaaaaaa]"},
    {"c9c8c7c6c58464656570", "[[[[[x64656570]]]]]"},
};

static const uint_case_t uint_cases[] = {
    {"80", 0ULL},
    {"01", 1ULL},
    {"37", 55ULL},
    {"7f", 127ULL},
    {"8180", 128ULL},
    {"81ff", 255ULL},
    {"820100", 256ULL},
    {"8203e8", 1000ULL},
    {"82ffff", 65535ULL},
    {"83010000", 65536ULL},
    {"83ffffff", 16777215ULL},
    {"8401000000", 16777216ULL},
    {"84ffffffff", 4294967295ULL},
    {"850100000000", 4294967296ULL},
    {"880100000000000000", 72057594037927936ULL},
    {"888000000000000000", 9223372036854775808ULL},
    {"88ffffffffffffffff", 18446744073709551615ULL},
};

static const char *const not_uint_cases[] = {
    "00",
    "820001",
    "8200ff",
    "89010101010101010101",
    "c0",
    "c101",
};

static const string_case_t big_uint_cases[] = {
    {"a00102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f20", "0102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f20"},
    {"a00100000000000000000000000000000000000000000000000000000000000000", "0100000000000000000000000000000000000000000000000000000000000000"},
    {"a0ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff", "ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff"},
    {"80", ""},
};
// clang-format on

// Decode a hex string into an exact-size heap buffer, so any over-read is caught by sanitizers.
static uint8_t *heap_from_hex(const char *hex, uint32_t *len)
{
    size_t   n   = strlen(hex) / 2;
    uint8_t *buf = malloc(n > 0 ? n : 1);

    TEST_ASSERT_NOT_NULL(buf);
    for (size_t i = 0; i < n; i++) {
        char pair[3] = {hex[2 * i], hex[2 * i + 1], '\0'};

        buf[i] = (uint8_t) strtoul(pair, NULL, 16);
    }
    *len = (uint32_t) n;
    return buf;
}

static bool append(char **cursor, char *end, const char *text)
{
    size_t n = strlen(text);

    if ((size_t) (end - *cursor) < n + 1) {
        return false;
    }
    memcpy(*cursor, text, n + 1);
    *cursor += n;
    return true;
}

// Render an item as "xHEX" for a string and "[item,item]" for a list, walking every level.
static bool render(const rlp_item_t *item, char **cursor, char *end)
{
    char hex[3];

    if (!item->is_list) {
        if (!append(cursor, end, "x")) {
            return false;
        }
        for (uint32_t i = 0; i < item->payload_len; i++) {
            snprintf(hex, sizeof(hex), "%02x", item->payload[i]);
            if (!append(cursor, end, hex)) {
                return false;
            }
        }
        return true;
    }

    uint32_t   offset = 0;
    bool       first  = true;
    rlp_item_t child;
    rlp_next_t next;

    if (!append(cursor, end, "[")) {
        return false;
    }
    while ((next = rlp_list_next(item, &offset, &child)) == RLP_NEXT_ITEM) {
        if ((!first && !append(cursor, end, ",")) || !render(&child, cursor, end)) {
            return false;
        }
        first = false;
    }
    return (next == RLP_NEXT_END) && append(cursor, end, "]");
}

void test_read_strings(void)
{
    for (size_t i = 0; i < ARRAYLEN(string_cases); i++) {
        uint32_t   len, payload_len;
        uint8_t   *buf     = heap_from_hex(string_cases[i].encoded, &len);
        uint8_t   *payload = heap_from_hex(string_cases[i].payload, &payload_len);
        rlp_item_t item;

        TEST_ASSERT_TRUE(rlp_item_read(buf, len, &item));
        TEST_ASSERT_FALSE(item.is_list);
        TEST_ASSERT_EQUAL_UINT32(len, item.item_len);
        TEST_ASSERT_EQUAL_UINT32(payload_len, item.payload_len);
        if (payload_len > 0) {
            TEST_ASSERT_EQUAL_MEMORY(payload, item.payload, payload_len);
        }
        free(buf);
        free(payload);
    }
}

void test_read_structures(void)
{
    for (size_t i = 0; i < ARRAYLEN(struct_cases); i++) {
        uint32_t   len;
        uint8_t   *buf    = heap_from_hex(struct_cases[i].encoded, &len);
        size_t     cap    = (size_t) len * 4 + 16;
        char      *dump   = malloc(cap);
        char      *cursor = dump;
        rlp_item_t item;

        TEST_ASSERT_NOT_NULL(dump);
        dump[0] = '\0';
        TEST_ASSERT_TRUE(rlp_item_read(buf, len, &item));
        TEST_ASSERT_EQUAL_UINT32(len, item.item_len);
        TEST_ASSERT_TRUE(render(&item, &cursor, dump + cap));
        TEST_ASSERT_EQUAL_STRING(struct_cases[i].payload, dump);
        free(dump);
        free(buf);
    }
}

void test_read_truncated_prefixes_fail(void)
{
    for (size_t i = 0; i < ARRAYLEN(struct_cases); i++) {
        uint32_t len;
        uint8_t *full = heap_from_hex(struct_cases[i].encoded, &len);

        for (uint32_t cut = 0; cut < len; cut++) {
            uint8_t   *prefix = malloc(cut > 0 ? cut : 1);
            rlp_item_t item;

            TEST_ASSERT_NOT_NULL(prefix);
            memcpy(prefix, full, cut);
            TEST_ASSERT_FALSE(rlp_item_read(prefix, cut, &item));
            free(prefix);
        }
        free(full);
    }
}

void test_read_ignores_trailing_bytes(void)
{
    for (size_t i = 0; i < ARRAYLEN(struct_cases); i++) {
        uint32_t   len;
        uint8_t   *full = heap_from_hex(struct_cases[i].encoded, &len);
        uint8_t   *ext  = malloc((size_t) len + 3);
        rlp_item_t item;

        TEST_ASSERT_NOT_NULL(ext);
        memcpy(ext, full, len);
        memset(ext + len, 0xFF, 3);
        TEST_ASSERT_TRUE(rlp_item_read(ext, len + 3, &item));
        TEST_ASSERT_EQUAL_UINT32(len, item.item_len);
        free(ext);
        free(full);
    }
}

void test_read_rejects_invalid(void)
{
    for (size_t i = 0; i < ARRAYLEN(invalid_cases); i++) {
        uint32_t   len;
        uint8_t   *buf = heap_from_hex(invalid_cases[i].encoded, &len);
        rlp_item_t item;

        TEST_ASSERT_FALSE_MESSAGE(rlp_item_read(buf, len, &item), invalid_cases[i].reason);
        free(buf);
    }
}

void test_read_invalid_parameters(void)
{
    const uint8_t one[] = {0x01};
    rlp_item_t    item;

    TEST_ASSERT_FALSE(rlp_item_read(NULL, 1, &item));
    TEST_ASSERT_FALSE(rlp_item_read(NULL, 0, &item));
    TEST_ASSERT_FALSE(rlp_item_read(one, 1, NULL));
    TEST_ASSERT_FALSE(rlp_item_read(one, 0, &item));
}

void test_list_next_reports_malformed_children(void)
{
    // Child announcing more bytes than the list holds, then non-canonical single byte.
    const uint8_t  overrun[]       = {0xC2, 0x83, 0xAA};
    const uint8_t  non_canonical[] = {0xC2, 0x81, 0x00};
    const uint8_t  second_bad[]    = {0xC3, 0x01, 0x81, 0x05};
    const uint8_t *cases[]         = {overrun, non_canonical, second_bad};
    const uint32_t lens[]          = {sizeof(overrun), sizeof(non_canonical), sizeof(second_bad)};

    for (size_t i = 0; i < ARRAYLEN(cases); i++) {
        rlp_item_t list, child;
        uint32_t   offset = 0;
        rlp_next_t r;

        TEST_ASSERT_TRUE(rlp_item_read(cases[i], lens[i], &list));
        TEST_ASSERT_TRUE(list.is_list);
        do {
            r = rlp_list_next(&list, &offset, &child);
        } while (r == RLP_NEXT_ITEM);
        TEST_ASSERT_EQUAL(RLP_NEXT_ERROR, r);
    }
}

void test_list_next_empty_and_not_a_list(void)
{
    const uint8_t empty[] = {0xC0};
    const uint8_t str[]   = {0x82, 0x01, 0x02};
    rlp_item_t    list, item, child;
    uint32_t      offset = 0;

    TEST_ASSERT_TRUE(rlp_item_read(empty, sizeof(empty), &list));
    TEST_ASSERT_EQUAL(RLP_NEXT_END, rlp_list_next(&list, &offset, &child));
    TEST_ASSERT_EQUAL_UINT32(0, offset);

    TEST_ASSERT_TRUE(rlp_item_read(str, sizeof(str), &item));
    TEST_ASSERT_EQUAL(RLP_NEXT_ERROR, rlp_list_next(&item, &offset, &child));
}

void test_list_next_invalid_parameters(void)
{
    const uint8_t data[] = {0xC1, 0x01};
    rlp_item_t    list, child;
    uint32_t      offset = 0;

    TEST_ASSERT_TRUE(rlp_item_read(data, sizeof(data), &list));
    TEST_ASSERT_EQUAL(RLP_NEXT_ERROR, rlp_list_next(NULL, &offset, &child));
    TEST_ASSERT_EQUAL(RLP_NEXT_ERROR, rlp_list_next(&list, NULL, &child));
    TEST_ASSERT_EQUAL(RLP_NEXT_ERROR, rlp_list_next(&list, &offset, NULL));
    offset = list.payload_len + 1;
    TEST_ASSERT_EQUAL(RLP_NEXT_ERROR, rlp_list_next(&list, &offset, &child));
}

void test_uint64_decoding(void)
{
    for (size_t i = 0; i < ARRAYLEN(uint_cases); i++) {
        uint32_t   len;
        uint8_t   *buf = heap_from_hex(uint_cases[i].encoded, &len);
        rlp_item_t item;
        uint64_t   value = 0xDEADBEEF;

        TEST_ASSERT_TRUE(rlp_item_read(buf, len, &item));
        TEST_ASSERT_TRUE(rlp_item_to_uint64(&item, &value));
        TEST_ASSERT_EQUAL_UINT64(uint_cases[i].value, value);
        free(buf);
    }
}

void test_uint_rejects_non_canonical_and_lists(void)
{
    for (size_t i = 0; i < ARRAYLEN(not_uint_cases); i++) {
        uint32_t   len;
        uint8_t   *buf = heap_from_hex(not_uint_cases[i], &len);
        rlp_item_t item;
        uint64_t   value = 7;

        TEST_ASSERT_TRUE(rlp_item_read(buf, len, &item));
        TEST_ASSERT_FALSE(rlp_item_to_uint64(&item, &value));
        TEST_ASSERT_EQUAL_UINT64(7, value);
        free(buf);
    }
}

void test_uint_bytes_wide_integers(void)
{
    for (size_t i = 0; i < ARRAYLEN(big_uint_cases); i++) {
        uint32_t       len, payload_len, got_len = 99;
        uint8_t       *buf     = heap_from_hex(big_uint_cases[i].encoded, &len);
        uint8_t       *payload = heap_from_hex(big_uint_cases[i].payload, &payload_len);
        const uint8_t *got     = NULL;
        rlp_item_t     item;

        TEST_ASSERT_TRUE(rlp_item_read(buf, len, &item));
        TEST_ASSERT_TRUE(rlp_item_uint_bytes(&item, &got, &got_len));
        TEST_ASSERT_EQUAL_UINT32(payload_len, got_len);
        if (payload_len > 0) {
            TEST_ASSERT_EQUAL_MEMORY(payload, got, payload_len);
        }
        free(buf);
        free(payload);
    }
}

void test_uint64_rejects_more_than_8_bytes(void)
{
    const uint8_t nine[] = {0x89, 1, 2, 3, 4, 5, 6, 7, 8, 9};
    rlp_item_t    item;
    uint64_t      value = 0;

    TEST_ASSERT_TRUE(rlp_item_read(nine, sizeof(nine), &item));
    TEST_ASSERT_FALSE(rlp_item_to_uint64(&item, &value));
}

void test_uint_invalid_parameters(void)
{
    const uint8_t  one[] = {0x01};
    rlp_item_t     item;
    uint64_t       value;
    const uint8_t *bytes;
    uint32_t       len;

    TEST_ASSERT_TRUE(rlp_item_read(one, sizeof(one), &item));
    TEST_ASSERT_FALSE(rlp_item_to_uint64(NULL, &value));
    TEST_ASSERT_FALSE(rlp_item_to_uint64(&item, NULL));
    TEST_ASSERT_FALSE(rlp_item_uint_bytes(NULL, &bytes, &len));
    TEST_ASSERT_FALSE(rlp_item_uint_bytes(&item, NULL, &len));
    TEST_ASSERT_FALSE(rlp_item_uint_bytes(&item, &bytes, NULL));
}

void setUp(void) {}
void tearDown(void) {}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_read_strings);
    RUN_TEST(test_read_structures);
    RUN_TEST(test_read_truncated_prefixes_fail);
    RUN_TEST(test_read_ignores_trailing_bytes);
    RUN_TEST(test_read_rejects_invalid);
    RUN_TEST(test_read_invalid_parameters);
    RUN_TEST(test_list_next_reports_malformed_children);
    RUN_TEST(test_list_next_empty_and_not_a_list);
    RUN_TEST(test_list_next_invalid_parameters);
    RUN_TEST(test_uint64_decoding);
    RUN_TEST(test_uint_rejects_non_canonical_and_lists);
    RUN_TEST(test_uint_bytes_wide_integers);
    RUN_TEST(test_uint64_rejects_more_than_8_bytes);
    RUN_TEST(test_uint_invalid_parameters);
    return UNITY_END();
}
