#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "unity.h"

#include "uint128.h"
#include "os_utils.h"

// Expected values come from Python integers.

typedef struct {
    const char *a;
    const char *b;
    const char *add;
    const char *sub;
    const char *mul;  // NULL if the product does not fit
    const char *div;  // NULL if b is zero
    const char *mod;
    uint32_t    bits;
    const char *decimal;
    const char *signed_decimal;
} vector_t;

// clang-format off
static const vector_t vectors[] = {
    {"0", "ffff", "ffff", "ffffffffffffffffffffffffffff0001", "0", "0", "0", 0, "0", "0"},
    {"0", "1", "1", "ffffffffffffffffffffffffffffffff", "0", "0", "0", 0, "0", "0"},
    {"1", "10000000000000000", "10000000000000001", "ffffffffffffffff0000000000000001", "10000000000000000", "0", "1", 1, "1", "1"},
    {"1", "100000000", "100000001", "ffffffffffffffffffffffff00000001", "100000000", "0", "1", 1, "1", "1"},
    {"2", "deadbeefcafebabe", "deadbeefcafebac0", "ffffffffffffffff2152411035014544", "1bd5b7ddf95fd757c", "0", "2", 2, "2", "2"},
    {"2", "10000000000000001", "10000000000000003", "ffffffffffffffff0000000000000001", "20000000000000002", "0", "2", 2, "2", "2"},
    {"ffff", "38b27", "48b26", "fffffffffffffffffffffffffffd74d8", "38b2374d9", "0", "ffff", 16, "65535", "65535"},
    {"ffff", "2386f26fc10007", "2386f26fc20006", "ffffffffffffffffffdc790d903ffff8", "2386cee8ce9045fff9", "0", "ffff", 16, "65535", "65535"},
    {"10000", "89be9c8eb5140f16f44881", "89be9c8eb5140f16f54881", "ffffffffff764163714aebf0e90cb77f", "89be9c8eb5140f16f448810000", "0", "10000", 17, "65536", "65536"},
    {"10000", "d7a8c3d5f169293de8fc88b2875", "d7a8c3d5f169293de8fc88c2875", "fffff28573c2a0e96d6c21703775d78b", "d7a8c3d5f169293de8fc88b28750000", "0", "10000", 17, "65536", "65536"},
    {"ffffffff", "7aafb759e0fed1d9d1690624fe3", "7aafb759e0fed1d9d1790624fe2", "fffff855048a61f012e262ea6f9db01c", NULL, "0", "ffffffff", 32, "4294967295", "4294967295"},
    {"ffffffff", "6", "100000005", "fffffff9", "5fffffffa", "2aaaaaaa", "3", 32, "4294967295", "4294967295"},
    {"100000000", "ffff", "10000ffff", "ffff0001", "ffff00000000", "10001", "1", 33, "4294967296", "4294967296"},
    {"100000000", "89be9c8eb5140f16f44881", "89be9c8eb5141016f44881", "ffffffffff764163714aebf1e90bb77f", "89be9c8eb5140f16f4488100000000", "0", "100000000", 33, "4294967296", "4294967296"},
    {"ffffffffffffffff", "10000000000000000", "1ffffffffffffffff", "ffffffffffffffffffffffffffffffff", "ffffffffffffffff0000000000000000", "0", "ffffffffffffffff", 64, "18446744073709551615", "18446744073709551615"},
    {"ffffffffffffffff", "81a0ba056ce9da661dcf884cde0279e1", "81a0ba056ce9da671dcf884cde0279e0", "7e5f45fa9316259ae23077b321fd861e", NULL, "0", "ffffffffffffffff", 64, "18446744073709551615", "18446744073709551615"},
    {"10000000000000000", "deadbeefcafebabe", "1deadbeefcafebabe", "2152411035014542", "deadbeefcafebabe0000000000000000", "1", "2152411035014542", 65, "18446744073709551616", "18446744073709551616"},
    {"10000000000000000", "1ece", "10000000000001ece", "ffffffffffffe132", "1ece0000000000000000", "84f77eab45cb6", "118c", 65, "18446744073709551616", "18446744073709551616"},
    {"ffffffffffffffff", "38b27", "10000000000038b26", "fffffffffffc74d8", "38b26fffffffffffc74d9", "483e601aea3d", "31b4", 64, "18446744073709551615", "18446744073709551615"},
    {"ffffffffffffffff", "10000", "1000000000000ffff", "fffffffffffeffff", "ffffffffffffffff0000", "ffffffffffff", "ffff", 64, "18446744073709551615", "18446744073709551615"},
    {"10000000000000000", "89be9c8eb5140f16f44881", "89be9d8eb5140f16f44881", "ffffffffff764164714aebf0e90bb77f", NULL, "0", "10000000000000000", 65, "18446744073709551616", "18446744073709551616"},
    {"10000000000000000", "ffffffffffffffff", "1ffffffffffffffff", "1", "ffffffffffffffff0000000000000000", "1", "1", 65, "18446744073709551616", "18446744073709551616"},
    {"10000000000000001", "7aafb759e0fed1d9d1690624fe3", "7aafb759e10ed1d9d1690624fe4", "fffff855048a61f112e262e96f9db01e", NULL, "0", "10000000000000001", 65, "18446744073709551617", "18446744073709551617"},
    {"10000000000000001", "ffffffffffffffffffffffffffffffff", "10000000000000000", "10000000000000002", NULL, "0", "10000000000000001", 65, "18446744073709551617", "18446744073709551617"},
    {"7fffffffffffffffffffffffffffffff", "ffff", "8000000000000000000000000000fffe", "7fffffffffffffffffffffffffff0000", NULL, "8000800080008000800080008000", "7fff", 127, "170141183460469231731687303715884105727", "170141183460469231731687303715884105727"},
    {"7fffffffffffffffffffffffffffffff", "712ad66", "8000000000000000000000000712ad65", "7ffffffffffffffffffffffff8ed5299", NULL, "1218db39b2de7fa0d3cbc7d5f5", "4902f61", 127, "170141183460469231731687303715884105727", "170141183460469231731687303715884105727"},
    {"80000000000000000000000000000000", "10000000000000000", "80000000000000010000000000000000", "7fffffffffffffff0000000000000000", NULL, "8000000000000000", "0", 128, "170141183460469231731687303715884105728", "-170141183460469231731687303715884105728"},
    {"80000000000000000000000000000000", "38b27", "80000000000000000000000000038b27", "7ffffffffffffffffffffffffffc74d9", NULL, "241f300d751e8703823f8ceea66d", "7665", 128, "170141183460469231731687303715884105728", "-170141183460469231731687303715884105728"},
    {"ffffffffffffffffffffffffffffffff", "deadbeefcafebabe", "deadbeefcafebabd", "ffffffffffffffff2152411035014541", NULL, "1264eb564b347462c", "190eebd6d075f357", 128, "340282366920938463463374607431768211455", "-1"},
    {"ffffffffffffffffffffffffffffffff", "ffe976a60581ccace1d62e0", "ffe976a60581ccace1d62df", "fffffffff00168959fa7e33531e29d1f", NULL, "100168b560", "c5fb9683391c8e4e3128bff", 128, "340282366920938463463374607431768211455", "-1"},
    {"de0b6b3a7640000", "38b27", "de0b6b3a7678b27", "de0b6b3a76074d9", "312d448a576dcc3c0000", "3ea9504809f", "112c7", 60, "1000000000000000000", "1000000000000000000"},
    {"de0b6b3a7640000", "360b39147608d9425d111a9d", "360b391483e98ff604751a9d", "ffffffffc9f4c6eb97d7dd714a52e563", NULL, "0", "de0b6b3a7640000", 60, "1000000000000000000", "1000000000000000000"},
    {"2386f26fc10007", "89be9c8eb5140f16f44881", "89be9c8ed89b0186b54888", "ffffffffff764163716e72e358ccb786", NULL, "0", "2386f26fc10007", 54, "10000000000000007", "10000000000000007"},
    {"2386f26fc10007", "49", "2386f26fc10050", "2386f26fc0ffbe", "a217b21de0901ff", "7c969bd50e07", "8", 54, "10000000000000007", "10000000000000007"},
    {"deadbeefcafebabe", "7aafb759e0fed1d9d1690624fe3", "7aafb759e10cbcb5c065b610aa1", "fffff855048a61f0f19021d93a9c6adb", NULL, "0", "deadbeefcafebabe", 64, "16045690984503098046", "16045690984503098046"},
    {"deadbeefcafebabe", "2", "deadbeefcafebac0", "deadbeefcafebabc", "1bd5b7ddf95fd757c", "6f56df77e57f5d5f", "0", 64, "16045690984503098046", "16045690984503098046"},
    {"28e4de38", "ffff", "28e5de37", "28e3de39", "28e4b55321c8", "28e5", "71d", 30, "686087736", "686087736"},
    {"28e4de38", "ffffffffffffffff", "10000000028e4de37", "ffffffffffffffff0000000028e4de39", "28e4de37ffffffffd71b21c8", "0", "28e4de38", 30, "686087736", "686087736"},
    {"712ad66", "10000000000000000", "1000000000712ad66", "ffffffffffffffff000000000712ad66", "712ad660000000000000000", "0", "712ad66", 27, "118664550", "118664550"},
    {"712ad66", "7fffffffffffffffffffffffffffffff", "8000000000000000000000000712ad65", "8000000000000000000000000712ad67", NULL, "0", "712ad66", 27, "118664550", "118664550"},
    {"2677494e5121482", "deadbeefcafebabe", "e1153384b010cf40", "ffffffffffffffff23b9b5a51a1359c4", "21758cdf048da69faebe26e134dac7c", "0", "2677494e5121482", 58, "173235293524202626", "173235293524202626"},
    {"d7a8c3d5f169293de8fc88b2875", "38b27", "d7a8c3d5f169293de8fc88eb39c", "d7a8c3d5f169293de8fc8879d4e", "2fc33c88cd3e75c23a0e536c9589b0d3", "3cdc02e98f9ddb5cb76c44a", "1132f", 108, "273380562769103155772225900718197", "273380562769103155772225900718197"},
    {"d7a8c3d5f169293de8fc88b2875", "1c3ae68296263ae6c5e818fac0433cbd", "1c3af3fd226399fd587bf78a88ce6532", "e3c526f7f617242fccabc5950847ebb8", NULL, "0", "d7a8c3d5f169293de8fc88b2875", 108, "273380562769103155772225900718197", "273380562769103155772225900718197"},
    {"1c3ae68296263ae6c5e818fac0433cbd", "89be9c8eb5140f16f44881", "1c3ae68296aff983549d2d09d737853e", "1c3ae682959c7c4a373304eba94ef43c", NULL, "347748ad3d", "5da0d714ab6242d7c6c900", 125, "37524212400111599990937696798744198333", "37524212400111599990937696798744198333"},
    {"1c3ae68296263ae6c5e818fac0433cbd", "196c028b35d148805071950eadec6f11", "35a6e90dcbf783671659ae096e2fabce", "2cee3f76054f266757683ec1256cdac", NULL, "1", "2cee3f76054f266757683ec1256cdac", 125, "37524212400111599990937696798744198333", "37524212400111599990937696798744198333"},
    {"274f1f7b00a61f93", "7aafb759e0fed1d9d1690624fe3", "7aafb759e10146cbc9191086f76", "fffff855048a61f03a3182647043cfb0", NULL, "0", "274f1f7b00a61f93", 62, "2832517303791656851", "2832517303791656851"},
    {"274f1f7b00a61f93", "120751b4c8349a047dc", "1209c6a6bfe4a46676f", "fffffffffffffedfb233d2f7b705d7b7", NULL, "0", "274f1f7b00a61f93", 62, "2832517303791656851", "2832517303791656851"},
    {"38b27", "ffff", "48b26", "28b28", "38b2374d9", "3", "8b2a", 18, "232231", "232231"},
    {"38b27", "108d9d29864fa3f3eab06e9b65ed0de4", "108d9d29864fa3f3eab06e9b65f0990b", "ef7262d679b05c0c154f91649a167d43", NULL, "0", "38b27", 18, "232231", "232231"},
    {"1cc1919e93ad11745ad", "10000000000000000", "1cd1919e93ad11745ad", "1cb1919e93ad11745ad", NULL, "1cc", "1919e93ad11745ad", 73, "8487311007070585046445", "8487311007070585046445"},
    {"1cc1919e93ad11745ad", "0", "1cc1919e93ad11745ad", "1cc1919e93ad11745ad", "0", NULL, NULL, 73, "8487311007070585046445", "8487311007070585046445"},
    {"6", "deadbeefcafebabe", "deadbeefcafebac4", "ffffffffffffffff2152411035014548", "53812799ec1f86074", "0", "6", 3, "6", "6"},
    {"6", "ffffffff", "100000005", "ffffffffffffffffffffffff00000007", "5fffffffa", "0", "6", 3, "6", "6"},
    {"196c028b35d148805071950eadec6f11", "38b27", "196c028b35d148805071950eadeffa38", "196c028b35d148805071950eade8e3ea", NULL, "72c926af20925da0d0c05b56eb8", "2a909", 125, "33791519549534168386757575782563606289", "33791519549534168386757575782563606289"},
    {"196c028b35d148805071950eadec6f11", "10000000000000000", "196c028b35d148815071950eadec6f11", "196c028b35d1487f5071950eadec6f11", NULL, "196c028b35d14880", "5071950eadec6f11", 125, "33791519549534168386757575782563606289", "33791519549534168386757575782563606289"},
    {"1fadb890859001ac9", "89be9c8eb5140f16f44881", "89be9e89909d176ff4634a", "ffffffffff7641656c2674f9420bd248", NULL, "0", "1fadb890859001ac9", 65, "36522936272037092041", "36522936272037092041"},
    {"1fadb890859001ac9", "de0b6b3a7640000", "208bc3fbc00641ac9", "1ecfad254b19c1ac9", "1b7a0fc91a2ad5b5ec4f760e95840000", "24", "741d7c4cef01ac9", 65, "36522936272037092041", "36522936272037092041"},
    {"ffe976a60581ccace1d62e0", "7aafb759e0fed1d9d1690624fe3", "7ab0b74357a4d75b9e15e7fb2c3", "fffff8551488f95a733a7fb43dbb12fd", NULL, "0", "ffe976a60581ccace1d62e0", 92, "4950057345138407453845447392", "4950057345138407453845447392"},
    {"ffe976a60581ccace1d62e0", "2677494e5121482", "ffe976a62bf915fb32f7762", "ffe976a5df0a835e90b4e5e", NULL, "6a7277698", "a4169e881f49b0", 92, "4950057345138407453845447392", "4950057345138407453845447392"},
    {"b91dd", "ffff", "c91dc", "a91de", "b91d16e23", "b", "91e8", 20, "758237", "758237"},
    {"b91dd", "1cc1919e93ad11745ad", "1cc1919e93ad122d78a", "fffffffffffffe33e6e616c52ef44c30", "14cb3b865dffa434adfd2359", "0", "b91dd", 20, "758237", "758237"},
    {"89be9c8eb5140f16f44881", "10000000000000000", "89be9d8eb5140f16f44881", "89be9b8eb5140f16f44881", NULL, "89be9c", "8eb5140f16f44881", 88, "166522974894172307427969153", "166522974894172307427969153"},
    {"89be9c8eb5140f16f44881", "b91dd", "89be9c8eb5140f16ffda5e", "89be9c8eb5140f16e8b6a4", "639ac9a5bc39f54d9864b7ea85d", "be7d220e15e1be998", "48849", 88, "166522974894172307427969153", "166522974894172307427969153"},
    {"120751b4c8349a047dc", "deadbeefcafebabe", "12153c90b73149f029a", "11f966d8d937ea18d1e", NULL, "14b", "8a756c77d244d432", 73, "5321100715681919289308", "5321100715681919289308"},
    {"120751b4c8349a047dc", "661602", "120751b4c834a065dde", "120751b4c83493a31da", "73077531bf193736fb1577b8", "2d35ca9dfd9a8", "3c248c", 73, "5321100715681919289308", "5321100715681919289308"},
    {"b5fbd9090b8906555096", "38b27", "b5fbd9090b890658dbbd", "b5fbd9090b890651c56f", "284df03511c3f3b503b82b8da", "335b2c5aaeea5f93", "2f031", 80, "859394105205771046572182", "859394105205771046572182"},
    {"b5fbd9090b8906555096", "841846c40d31b5", "b5fbd98d23cfca62824b", "b5fbd884f34242481ee1", NULL, "160af53", "4f3a6e183377e7", 80, "859394105205771046572182", "859394105205771046572182"},
    {"360b39147608d9425d111a9d", "89be9c8eb5140f16f44881", "3694f7b104bded517405631e", "35817a77e753c533461cd21c", NULL, "64", "3cc3ecb74d035d65a4c839", 94, "16725758266698086451369810589", "16725758266698086451369810589"},
    {"360b39147608d9425d111a9d", "ffff", "360b39147608d9425d121a9c", "360b39147608d9425d101a9e", "360b03093cf4633983cebd8be563", "360b6f1fe528be6b1b7c", "3619", 94, "16725758266698086451369810589", "16725758266698086451369810589"},
    {"661602", "7aafb759e0fed1d9d1690624fe3", "7aafb759e0fed1d9d1690c865e5", "fffff855048a61f012e262e97003c61f", NULL, "0", "661602", 23, "6690306", "6690306"},
    {"661602", "10000000000000000", "10000000000661602", "ffffffffffffffff0000000000661602", "6616020000000000000000", "0", "661602", 23, "6690306", "6690306"},
    {"81a0ba056ce9da661dcf884cde0279e1", "ffff", "81a0ba056ce9da661dcf884cde0379e0", "81a0ba056ce9da661dcf884cde0179e2", NULL, "81a13ba6a89082f6a0c629130715", "80f6", 128, "172304951911653903943461254877314972129", "-167977415009284559519913352554453239327"},
    {"81a0ba056ce9da661dcf884cde0279e1", "80000000000000000000000000000000", "1a0ba056ce9da661dcf884cde0279e1", "1a0ba056ce9da661dcf884cde0279e1", NULL, "1", "1a0ba056ce9da661dcf884cde0279e1", 128, "172304951911653903943461254877314972129", "-167977415009284559519913352554453239327"},
    {"108d9d29864fa3f3eab06e9b65ed0de4", "10000000000000000", "108d9d29864fa3f4eab06e9b65ed0de4", "108d9d29864fa3f2eab06e9b65ed0de4", NULL, "108d9d29864fa3f3", "eab06e9b65ed0de4", 125, "22002949417841771760194564792657972708", "22002949417841771760194564792657972708"},
    {"108d9d29864fa3f3eab06e9b65ed0de4", "28e4de38", "108d9d29864fa3f3eab06e9b8ed1ec1c", "108d9d29864fa3f3eab06e9b3d082fac", NULL, "679fd25f59942f95fc54a3d2", "16511bf4", 125, "22002949417841771760194564792657972708", "22002949417841771760194564792657972708"},
    {"7aafb759e0fed1d9d1690624fe3", "deadbeefcafebabe", "7aafb759e10cbcb5c065b610aa1", "7aafb759e0f0e6fde26c5639525", NULL, "8d0b850994f", "74be3091c2cb2141", 107, "155523477781200374322187728998371", "155523477781200374322187728998371"},
    {"7aafb759e0fed1d9d1690624fe3", "274f1f7b00a61f93", "7aafb759e10146cbc9191086f76", "7aafb759e0fc5ce7d9b8fbc3050", NULL, "31efe79e2cb3", "4be8bb66d12f81a", 107, "155523477781200374322187728998371", "155523477781200374322187728998371"},
    {"49", "38b27", "38b70", "fffffffffffffffffffffffffffc7522", "102ae1f", "0", "49", 7, "73", "73"},
    {"49", "1fadb890859001ac9", "1fadb890859001b12", "fffffffffffffffe052476f7a6ffe580", "90889a13616107a351", "0", "49", 7, "73", "73"},
    {"841846c40d31b5", "89be9c8eb5140f16f44881", "89be9c8f392c55db017a36", "ffffffffff76416371cf0437ad18e934", NULL, "0", "841846c40d31b5", 56, "37181389141782965", "37181389141782965"},
    {"841846c40d31b5", "b5fbd9090b8906555096", "b5fbd98d23cfca62824b", "ffffffffffff4a04277b0cbdbdb7e11f", NULL, "0", "841846c40d31b5", 56, "37181389141782965", "37181389141782965"},
    {"1ece", "7aafb759e0fed1d9d1690624fe3", "7aafb759e0fed1d9d1690626eb1", "fffff855048a61f012e262e96f9dceeb", "ec350e212b0e9a463d0d13b478e2aa", "0", "1ece", 13, "7886", "7886"},
    {"ffffffffffffffffffffffffffffffff", "80000000000000000000000000000001", "80000000000000000000000000000000", "7ffffffffffffffffffffffffffffffe", NULL, "1", "7ffffffffffffffffffffffffffffffe", 128, "340282366920938463463374607431768211455", "-1"},
    {"ffffffffffffffffffffffffffffffff", "ffffffffffffffffffffffffffffffff", "fffffffffffffffffffffffffffffffe", "0", NULL, "1", "0", 128, "340282366920938463463374607431768211455", "-1"},
    {"fffffffffffffffffffffffffffffffe", "ffffffffffffffffffffffffffffffff", "fffffffffffffffffffffffffffffffd", "ffffffffffffffffffffffffffffffff", NULL, "0", "fffffffffffffffffffffffffffffffe", 128, "340282366920938463463374607431768211454", "-2"},
    {"80000000000000000000000000000005", "80000000000000000000000000000003", "8", "2", NULL, "1", "2", 128, "170141183460469231731687303715884105733", "-170141183460469231731687303715884105723"},
};
// clang-format on

typedef struct {
    const char *value;
    uint32_t    base;
    const char *expected;
} base_vector_t;

// clang-format off
static const base_vector_t base_vectors[] = {
    {"0", 2, "0"},
    {"0", 3, "0"},
    {"0", 4, "0"},
    {"0", 5, "0"},
    {"0", 6, "0"},
    {"0", 7, "0"},
    {"0", 8, "0"},
    {"0", 9, "0"},
    {"0", 10, "0"},
    {"0", 11, "0"},
    {"0", 12, "0"},
    {"0", 13, "0"},
    {"0", 14, "0"},
    {"0", 15, "0"},
    {"0", 16, "0"},
    {"ff", 2, "11111111"},
    {"ff", 3, "100110"},
    {"ff", 4, "3333"},
    {"ff", 5, "2010"},
    {"ff", 6, "1103"},
    {"ff", 7, "513"},
    {"ff", 8, "377"},
    {"ff", 9, "313"},
    {"ff", 10, "255"},
    {"ff", 11, "212"},
    {"ff", 12, "193"},
    {"ff", 13, "168"},
    {"ff", 14, "143"},
    {"ff", 15, "120"},
    {"ff", 16, "ff"},
    {"10000000000000005", 2, "10000000000000000000000000000000000000000000000000000000000000101"},
    {"10000000000000005", 3, "11112220022122120101211020120210210212010"},
    {"10000000000000005", 4, "100000000000000000000000000000011"},
    {"10000000000000005", 5, "2214220303114400424121122441"},
    {"10000000000000005", 6, "3520522010102100444244433"},
    {"10000000000000005", 7, "45012021522523134134610"},
    {"10000000000000005", 8, "2000000000000000000005"},
    {"10000000000000005", 9, "145808576354216723763"},
    {"10000000000000005", 10, "18446744073709551621"},
    {"10000000000000005", 11, "335500516a42907128a"},
    {"10000000000000005", 12, "839365134a2a240719"},
    {"10000000000000005", 13, "219505a9511a867b78"},
    {"10000000000000005", 14, "8681049adb03db177"},
    {"10000000000000005", 15, "2c1d56b648c6cd116"},
    {"10000000000000005", 16, "10000000000000005"},
    {"2386f26fc10007", 2, "100011100001101111001001101111110000010000000000000111"},
    {"2386f26fc10007", 3, "1210120101001122220202120220112122"},
    {"2386f26fc10007", 4, "203201233021233300100000013"},
    {"2386f26fc10007", 5, "40441210000000000000012"},
    {"2386f26fc10007", 6, "242244120325135240155"},
    {"2386f26fc10007", 7, "6066226105140066224"},
    {"2386f26fc10007", 8, "434157115760200007"},
    {"2386f26fc10007", 9, "53511048822526478"},
    {"2386f26fc10007", 10, "10000000000000007"},
    {"2386f26fc10007", 11, "24373432025a0868"},
    {"2386f26fc10007", 12, "795696bb297905b"},
    {"2386f26fc10007", 13, "2702b1c5243a11a"},
    {"2386f26fc10007", 14, "c855882242894b"},
    {"2386f26fc10007", 15, "52117e36ec7e72"},
    {"2386f26fc10007", 16, "2386f26fc10007"},
    {"ffffffffffffffffffffffffffffffff", 2, "11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111"},
    {"ffffffffffffffffffffffffffffffff", 3, "202201102121002021012000211012011021221022212021111001022110211020010021100121010"},
    {"ffffffffffffffffffffffffffffffff", 4, "3333333333333333333333333333333333333333333333333333333333333333"},
    {"ffffffffffffffffffffffffffffffff", 5, "11031110441201303134210404233413032443021130230130231310"},
    {"ffffffffffffffffffffffffffffffff", 6, "23053353530155550541354043543542243325553444410303"},
    {"ffffffffffffffffffffffffffffffff", 7, "3115512162124626343001006330151620356026315303"},
    {"ffffffffffffffffffffffffffffffff", 8, "3777777777777777777777777777777777777777777"},
    {"ffffffffffffffffffffffffffffffff", 9, "22642532235024164257285244038424203240533"},
    {"ffffffffffffffffffffffffffffffff", 10, "340282366920938463463374607431768211455"},
    {"ffffffffffffffffffffffffffffffff", 11, "1000a504186892265432152aa27a7929366352"},
    {"ffffffffffffffffffffffffffffffff", 12, "5916b64b41143526a777873841863a6a6993"},
    {"ffffffffffffffffffffffffffffffff", 13, "47168c9c477c94ba75a2bc735955c7aa138"},
    {"ffffffffffffffffffffffffffffffff", 14, "51a45cb9506962a31983dac25409715d03"},
    {"ffffffffffffffffffffffffffffffff", 15, "7d491176809c28848a561186d4857d320"},
    {"ffffffffffffffffffffffffffffffff", 16, "ffffffffffffffffffffffffffffffff"},
};
// clang-format on

static void set_hex(const char *hex, uint128_t *n)
{
    uint8_t bytes[16] = {0};
    size_t  len       = strlen(hex);

    for (size_t i = 0; i < len; i++) {
        char    c = hex[len - 1 - i];
        uint8_t v = (c >= 'a') ? (uint8_t) (c - 'a' + 10) : (uint8_t) (c - '0');

        bytes[16 - 1 - i / 2] |= (uint8_t) (v << (4 * (i % 2)));
    }
    readu128BE(bytes, n);
}

/* Minimal lowercase hexadecimal form, read from the words so that it does not rely on tostring. */
static void get_hex(const uint128_t *n, char *out)
{
    static const char digits[] = "0123456789abcdef";
    uint64_t          words[2];
    size_t            pos = 0;

    words[0] = n->elements[0];
    words[1] = n->elements[1];
    for (size_t w = 0; w < 2; w++) {
        for (int shift = 60; shift >= 0; shift -= 4) {
            char c = digits[(words[w] >> shift) & 0xF];

            if ((pos > 0) || (c != '0')) {
                out[pos++] = c;
            }
        }
    }
    if (pos == 0) {
        out[pos++] = '0';
    }
    out[pos] = '\0';
}

static void assert_hex(const char *expected, const uint128_t *n)
{
    char hex[16 * 2 + 1];

    get_hex(n, hex);
    TEST_ASSERT_EQUAL_STRING(expected, hex);
}

void test_read_big_endian(void)
{
    uint8_t   bytes[16];
    uint128_t n;
    char      expected[16 * 2 + 1];

    for (size_t i = 0; i < sizeof(bytes); i++) {
        bytes[i] = (uint8_t) (i + 1);
    }
    readu128BE(bytes, &n);

    // 0x0102...
    for (size_t i = 0; i < sizeof(bytes); i++) {
        expected[2 * i]     = "0123456789abcdef"[(bytes[i] >> 4) & 0xF];
        expected[2 * i + 1] = "0123456789abcdef"[bytes[i] & 0xF];
    }
    expected[sizeof(expected) - 1] = '\0';
    assert_hex(expected + 1, &n);  // the first nibble is 0
}

void test_convert_big_endian(void)
{
    const uint8_t data[16] = {0x12,
                              0x34,
                              0x56,
                              0x78,
                              0x9a,
                              0xbc,
                              0xde,
                              0xf0,
                              0x11,
                              0x22,
                              0x33,
                              0x44,
                              0x55,
                              0x66,
                              0x77,
                              0x88};
    uint128_t     n;

    TEST_ASSERT_TRUE(convertUint128BE(data, 1, &n));
    assert_hex("12", &n);
    TEST_ASSERT_TRUE(convertUint128BE(data, 2, &n));
    assert_hex("1234", &n);
    TEST_ASSERT_TRUE(convertUint128BE(data, 3, &n));
    assert_hex("123456", &n);
    TEST_ASSERT_TRUE(convertUint128BE(data, 9, &n));
    assert_hex("123456789abcdef011", &n);
    TEST_ASSERT_TRUE(convertUint128BE(data, 16, &n));
    char full[16 * 2 + 1];
    get_hex(&n, full);
    TEST_ASSERT_EQUAL_CHAR('1', full[0]);
    TEST_ASSERT_EQUAL_UINT(16 * 2, strlen(full));
}

void test_convert_big_endian_errors(void)
{
    const uint8_t data[16 + 1] = {1};
    uint128_t     n;

    memset(&n, 0xAA, sizeof(n));
    TEST_ASSERT_FALSE(convertUint128BE(NULL, 1, &n));
    TEST_ASSERT_FALSE(convertUint128BE(data, 0, &n));
    TEST_ASSERT_FALSE(convertUint128BE(data, 16 + 1, &n));
    TEST_ASSERT_FALSE(convertUint128BE(data, 1, NULL));
    // The target is not written on error.
    for (size_t i = 0; i < sizeof(n); i++) {
        TEST_ASSERT_EQUAL_HEX8(0xAA, ((const uint8_t *) &n)[i]);
    }
}

void test_arithmetic_vectors(void)
{
    for (size_t i = 0; i < ARRAYLEN(vectors); i++) {
        const vector_t *v = &vectors[i];
        uint128_t       a;
        uint128_t       b;
        uint128_t       r;
        uint128_t       r2;

        set_hex(v->a, &a);
        set_hex(v->b, &b);

        add128(&a, &b, &r);
        assert_hex(v->add, &r);
        sub128(&a, &b, &r);
        assert_hex(v->sub, &r);

        if (v->mul != NULL) {
            TEST_ASSERT_TRUE_MESSAGE(mul128(&a, &b, &r), v->a);
            assert_hex(v->mul, &r);
        }
        else {
            memset(&r, 0x5A, sizeof(r));
            TEST_ASSERT_FALSE_MESSAGE(mul128(&a, &b, &r), v->a);
            for (size_t k = 0; k < sizeof(r); k++) {
                TEST_ASSERT_EQUAL_HEX8(0x5A, ((const uint8_t *) &r)[k]);
            }
        }

        if (v->div != NULL) {
            TEST_ASSERT_TRUE(divmod128(&a, &b, &r, &r2));
            assert_hex(v->div, &r);
            assert_hex(v->mod, &r2);
        }
        else {
            TEST_ASSERT_FALSE(divmod128(&a, &b, &r, &r2));
        }

        TEST_ASSERT_EQUAL_UINT32(v->bits, bits128(&a));
        TEST_ASSERT_EQUAL(strcmp(v->a, "0") == 0, zero128(&a));
    }
}

void test_comparisons(void)
{
    for (size_t i = 0; i < ARRAYLEN(vectors); i++) {
        const vector_t *v = &vectors[i];
        uint128_t       a;
        uint128_t       b;
        int             expected;

        set_hex(v->a, &a);
        set_hex(v->b, &b);
        // Compare as strings of equal length, which orders like the numbers.
        size_t la = strlen(v->a), lb = strlen(v->b);

        if (la != lb) {
            expected = (la > lb) ? 1 : -1;
        }
        else {
            int c    = strcmp(v->a, v->b);
            expected = (c > 0) - (c < 0);
        }
        TEST_ASSERT_EQUAL(expected == 0, equal128(&a, &b));
        TEST_ASSERT_EQUAL(expected > 0, gt128(&a, &b));
        TEST_ASSERT_EQUAL(expected >= 0, gte128(&a, &b));
    }
}

void test_divmod_reconstructs_dividend(void)
{
    for (size_t i = 0; i < ARRAYLEN(vectors); i++) {
        const vector_t *v = &vectors[i];
        uint128_t       a;
        uint128_t       b;
        uint128_t       q;
        uint128_t       r;
        uint128_t       back;

        set_hex(v->a, &a);
        set_hex(v->b, &b);
        if (zero128(&b)) {
            continue;
        }
        TEST_ASSERT_TRUE(divmod128(&a, &b, &q, &r));
        TEST_ASSERT_FALSE(gte128(&r, &b));
        TEST_ASSERT_TRUE(mul128(&q, &b, &back));
        add128(&back, &r, &back);
        TEST_ASSERT_TRUE(equal128(&back, &a));
    }
}

void test_divmod_divisor_with_top_bit(void)
{
    // The divisor is above half the range.
    uint128_t a;
    uint128_t b;
    uint128_t q;
    uint128_t r;

    set_hex("ffffffffffffffffffffffffffffffff", &a);
    set_hex("80000000000000000000000000000001", &b);
    TEST_ASSERT_TRUE(divmod128(&a, &b, &q, &r));
    assert_hex("1", &q);
    assert_hex("7ffffffffffffffffffffffffffffffe", &r);
}

void test_divmod_by_zero_and_null_outputs(void)
{
    uint128_t a;
    uint128_t zero;
    uint128_t two;
    uint128_t q;
    uint128_t r;

    set_hex("64", &a);
    set_hex("0", &zero);
    set_hex("2", &two);

    memset(&q, 0x77, sizeof(q));
    TEST_ASSERT_FALSE(divmod128(&a, &zero, &q, NULL));
    for (size_t k = 0; k < sizeof(q); k++) {
        TEST_ASSERT_EQUAL_HEX8(0x77, ((const uint8_t *) &q)[k]);
    }

    TEST_ASSERT_TRUE(divmod128(&a, &two, &q, NULL));
    assert_hex("32", &q);
    TEST_ASSERT_TRUE(divmod128(&a, &two, NULL, &r));
    assert_hex("0", &r);
    TEST_ASSERT_TRUE(divmod128(&a, &two, NULL, NULL));
}

void test_operands_may_alias_the_result(void)
{
    for (size_t i = 0; i < ARRAYLEN(vectors); i++) {
        const vector_t *v = &vectors[i];
        uint128_t       a;
        uint128_t       b;

        set_hex(v->a, &a);
        set_hex(v->b, &b);
        add128(&a, &b, &a);
        assert_hex(v->add, &a);

        set_hex(v->a, &a);
        sub128(&a, &b, &b);
        assert_hex(v->sub, &b);

        set_hex(v->a, &a);
        set_hex(v->b, &b);
        if (v->mul != NULL) {
            TEST_ASSERT_TRUE(mul128(&a, &b, &a));
            assert_hex(v->mul, &a);
        }

        set_hex(v->a, &a);
        set_hex(v->b, &b);
        if (v->div != NULL) {
            TEST_ASSERT_TRUE(divmod128(&a, &b, &a, &b));
            assert_hex(v->div, &a);
            assert_hex(v->mod, &b);
        }
    }
}

void test_mul_overflow(void)
{
    uint128_t max;
    uint128_t two;
    uint128_t half;
    uint128_t r;

    set_hex("ffffffffffffffffffffffffffffffff", &max);
    set_hex("2", &two);
    set_hex("80000000000000000000000000000000", &half);

    TEST_ASSERT_FALSE(mul128(&max, &two, &r));
    TEST_ASSERT_FALSE(mul128(&half, &two, &r));
    TEST_ASSERT_TRUE(mul128(&max, &((uint128_t){0}), &r));
    assert_hex("0", &r);
    set_hex("1", &two);
    TEST_ASSERT_TRUE(mul128(&max, &two, &r));
    assert_hex("ffffffffffffffffffffffffffffffff", &r);
}

void test_shifts(void)
{
    static const uint32_t shifts[]
        = {0, 1, 15, 16, 17, 31, 32, 33, 63, 64, 65, 127, 128, 129, 255, 256, 257, 1000};

    for (size_t i = 0; i < ARRAYLEN(vectors); i++) {
        uint128_t a;

        set_hex(vectors[i].a, &a);
        for (size_t k = 0; k < ARRAYLEN(shifts); k++) {
            uint32_t  s = shifts[k];
            uint128_t power;
            uint128_t shifted;
            uint128_t expected;

            if (s >= 128) {
                shiftl128(&a, s, &shifted);
                TEST_ASSERT_TRUE(zero128(&shifted));
                shiftr128(&a, s, &shifted);
                TEST_ASSERT_TRUE(zero128(&shifted));
                continue;
            }

            // 2^s, built without shifting.
            set_hex("1", &power);
            for (uint32_t n = 0; n < s; n++) {
                add128(&power, &power, &power);
            }

            // a >> s is a / 2^s.
            shiftr128(&a, s, &shifted);
            TEST_ASSERT_TRUE(divmod128(&a, &power, &expected, NULL));
            TEST_ASSERT_TRUE(equal128(&shifted, &expected));

            // a << s is a * 2^s when it fits, and the low bits of the product otherwise.
            shiftl128(&a, s, &shifted);
            if (bits128(&a) + s <= 128) {
                TEST_ASSERT_TRUE(mul128(&a, &power, &expected));
                TEST_ASSERT_TRUE(equal128(&shifted, &expected));
                shiftr128(&shifted, s, &expected);
                TEST_ASSERT_TRUE(equal128(&expected, &a));
            }
            else {
                TEST_ASSERT_TRUE(bits128(&shifted) <= 128);
            }

            // The result may alias the operand.
            uint128_t in_place = a;
            shiftl128(&in_place, s, &in_place);
            TEST_ASSERT_TRUE(equal128(&in_place, &shifted));
            in_place = a;
            shiftr128(&in_place, s, &in_place);
            shiftr128(&a, s, &expected);
            TEST_ASSERT_TRUE(equal128(&in_place, &expected));
        }
    }
}

void test_or_copy_clear(void)
{
    uint128_t a;
    uint128_t b;
    uint128_t r;

    set_hex("f0f0", &a);
    set_hex("0ff0", &b);
    or128(&a, &b, &r);
    assert_hex("fff0", &r);

    copy128(&b, &a);
    assert_hex("f0f0", &b);
    clear128(&b);
    assert_hex("0", &b);
    TEST_ASSERT_TRUE(zero128(&b));
}

void test_tostring_vectors(void)
{
    for (size_t i = 0; i < ARRAYLEN(vectors); i++) {
        const vector_t *v = &vectors[i];
        uint128_t       a;
        char            out[200];

        set_hex(v->a, &a);
        TEST_ASSERT_TRUE(tostring128(&a, 10, out, sizeof(out)));
        TEST_ASSERT_EQUAL_STRING(v->decimal, out);
        TEST_ASSERT_TRUE(tostring128(&a, 16, out, sizeof(out)));
        TEST_ASSERT_EQUAL_STRING(v->a, out);
        TEST_ASSERT_TRUE(tostring128_signed(&a, 10, out, sizeof(out)));
        TEST_ASSERT_EQUAL_STRING(v->signed_decimal, out);
        // Only base 10 prints a sign.
        TEST_ASSERT_TRUE(tostring128_signed(&a, 16, out, sizeof(out)));
        TEST_ASSERT_EQUAL_STRING(v->a, out);
    }
}

void test_tostring_bases(void)
{
    for (size_t i = 0; i < ARRAYLEN(base_vectors); i++) {
        const base_vector_t *v = &base_vectors[i];
        uint128_t            a;
        char                 out[128 + 1];

        set_hex(v->value, &a);
        TEST_ASSERT_TRUE_MESSAGE(tostring128(&a, v->base, out, sizeof(out)), v->expected);
        TEST_ASSERT_EQUAL_STRING(v->expected, out);
    }
}

void test_tostring_buffer_too_small(void)
{
    uint128_t n;
    char      out[16];

    set_hex("3039", &n);  // 12345

    TEST_ASSERT_TRUE(tostring128(&n, 10, out, 6));
    TEST_ASSERT_EQUAL_STRING("12345", out);

    // The terminator does not fit.
    TEST_ASSERT_FALSE(tostring128(&n, 10, out, 5));
    TEST_ASSERT_EQUAL_STRING("...", out);
    TEST_ASSERT_FALSE(tostring128(&n, 10, out, 4));
    TEST_ASSERT_EQUAL_STRING("...", out);

    // Too small to hold the marker.
    TEST_ASSERT_FALSE(tostring128(&n, 10, out, 3));
    TEST_ASSERT_EQUAL_STRING("", out);
    TEST_ASSERT_FALSE(tostring128(&n, 10, out, 1));
    TEST_ASSERT_EQUAL_STRING("", out);

    // Zero prints as a digit.
    set_hex("0", &n);
    TEST_ASSERT_TRUE(tostring128(&n, 10, out, 2));
    TEST_ASSERT_EQUAL_STRING("0", out);
    TEST_ASSERT_FALSE(tostring128(&n, 10, out, 1));
}

void test_tostring_invalid_parameters(void)
{
    uint128_t n;
    char      out[16] = "unchanged";

    set_hex("7b", &n);
    TEST_ASSERT_FALSE(tostring128(&n, 10, out, 0));
    TEST_ASSERT_FALSE(tostring128(&n, 10, NULL, 16));
    TEST_ASSERT_FALSE(tostring128_signed(&n, 10, out, 0));
    TEST_ASSERT_FALSE(tostring128_signed(&n, 10, NULL, 16));
    TEST_ASSERT_EQUAL_STRING("unchanged", out);

    // An unsupported base leaves an empty string.
    TEST_ASSERT_FALSE(tostring128(&n, 1, out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("", out);
    strcpy(out, "unchanged");
    TEST_ASSERT_FALSE(tostring128(&n, 17, out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("", out);
}

void test_tostring_signed(void)
{
    uint128_t n;
    char      out[200];

    set_hex("ffffffffffffffffffffffffffffffff", &n);
    TEST_ASSERT_TRUE(tostring128_signed(&n, 10, out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("-1", out);

    set_hex("80000000000000000000000000000000", &n);
    TEST_ASSERT_TRUE(tostring128_signed(&n, 10, out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("-170141183460469231731687303715884105728", out);

    set_hex("7fffffffffffffffffffffffffffffff", &n);
    TEST_ASSERT_TRUE(tostring128_signed(&n, 10, out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("170141183460469231731687303715884105727", out);

    // A negative value needs room for the sign.
    set_hex("ffffffffffffffffffffffffffffffff", &n);
    TEST_ASSERT_FALSE(tostring128_signed(&n, 10, out, 1));
    TEST_ASSERT_EQUAL_STRING("", out);
    TEST_ASSERT_TRUE(tostring128_signed(&n, 10, out, 3));
    TEST_ASSERT_EQUAL_STRING("-1", out);
    TEST_ASSERT_FALSE(tostring128_signed(&n, 10, out, 2));
    TEST_ASSERT_EQUAL_STRING("", out);

    // Too small once the sign is written: same output as the unsigned formatting.
    set_hex("ffffffffffffffffffffffffffffff9c", &n);
    TEST_ASSERT_FALSE(tostring128_signed(&n, 10, out, 3));
    TEST_ASSERT_EQUAL_STRING("", out);
    set_hex("fffffffffffffffffffffffffffe7960", &n);
    TEST_ASSERT_FALSE(tostring128_signed(&n, 10, out, 5));
    TEST_ASSERT_EQUAL_STRING("...", out);
}

void setUp(void) {}
void tearDown(void) {}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_read_big_endian);
    RUN_TEST(test_convert_big_endian);
    RUN_TEST(test_convert_big_endian_errors);
    RUN_TEST(test_arithmetic_vectors);
    RUN_TEST(test_comparisons);
    RUN_TEST(test_divmod_reconstructs_dividend);
    RUN_TEST(test_divmod_divisor_with_top_bit);
    RUN_TEST(test_divmod_by_zero_and_null_outputs);
    RUN_TEST(test_operands_may_alias_the_result);
    RUN_TEST(test_mul_overflow);
    RUN_TEST(test_shifts);
    RUN_TEST(test_or_copy_clear);
    RUN_TEST(test_tostring_vectors);
    RUN_TEST(test_tostring_bases);
    RUN_TEST(test_tostring_buffer_too_small);
    RUN_TEST(test_tostring_invalid_parameters);
    RUN_TEST(test_tostring_signed);
    return UNITY_END();
}
