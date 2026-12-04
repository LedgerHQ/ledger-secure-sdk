#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "unity.h"

#include "uint256.h"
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
    {"0",
     "ffff",                                                                  "ffff",
     "ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff0001",                                                                                  "0",
     "0",                                                                                                                                                                                                                             "0",
     0,                                                                                                                                                                                                                                                                                                       "0",
     "0"                                                                                                                                                                                                                                                                                                                                                                                               },
    {"0",
     "1",                                                                     "1",
     "ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",                                                                                  "0",
     "0",                                                                                                                                                                                                                             "0",
     0,                                                                                                                                                                                                                                                                                                       "0",
     "0"                                                                                                                                                                                                                                                                                                                                                                                               },
    {"1",
     "100000000000000000000000000000000",                                     "100000000000000000000000000000001",
     "ffffffffffffffffffffffffffffffff00000000000000000000000000000001",                                                                                  "100000000000000000000000000000000",
     "0",                                                                                                                                                                                                                             "1",
     1,                                                                                                                                                                                                                                                                                                       "1",
     "1"                                                                                                                                                                                                                                                                                                                                                                                               },
    {"1",
     "100000000",                                                             "100000001",
     "ffffffffffffffffffffffffffffffffffffffffffffffffffffffff00000001",                                                                                  "100000000",
     "0",                                                                                                                                                                                                                             "1",
     1,                                                                                                                                                                                                                                                                                                       "1",
     "1"                                                                                                                                                                                                                                                                                                                                                                                               },
    {"2",
     "deadbeefcafebabe",                                                      "deadbeefcafebac0",
     "ffffffffffffffffffffffffffffffffffffffffffffffff2152411035014544",                                                                                  "1bd5b7ddf95fd757c",
     "0",                                                                                                                                                                                                                             "2",
     2,                                                                                                                                                                                                                                                                                                       "2",
     "2"                                                                                                                                                                                                                                                                                                                                                                                               },
    {"2",
     "100000000000000000000000000000001",                                     "100000000000000000000000000000003",
     "ffffffffffffffffffffffffffffffff00000000000000000000000000000001",                                                                                  "200000000000000000000000000000002",
     "0",                                                                                                                                                                                                                             "2",
     2,                                                                                                                                                                                                                                                                                                       "2",
     "2"                                                                                                                                                                                                                                                                                                                                                                                               },
    {"ffff",                                                             "1", "10000",                                                            "fffe", "ffff",                                                             "ffff", "0",                                                                16, "65535",                                                                          "65535"},
    {"ffff",
     "4ee2d6d415b85acef8100000007",                                           "4ee2d6d415b85acef8100010006",
     "fffffffffffffffffffffffffffffffffffffb11d292bea47a53107f0000fff8",                                                                                  "4ee287f13ee445169d4107f0006fff9",
     "0",                                                                                                                                                                                                                             "ffff",
     16,                                                                                                                                                                                                                                                                                                      "65535",
     "65535"                                                                                                                                                                                                                                                                                                                                                                                           },
    {"10000",
     "35ea88826cffb0f0f79edc82",                                              "35ea88826cffb0f0f79fdc82",
     "ffffffffffffffffffffffffffffffffffffffffca15777d93004f0f0862237e",                                                                                  "35ea88826cffb0f0f79edc820000",
     "0",                                                                                                                                                                                                                             "10000",
     17,                                                                                                                                                                                                                                                                                                      "65536",
     "65536"                                                                                                                                                                                                                                                                                                                                                                                           },
    {"10000",
     "22efa97002cfcbad167f5a9ca5fedf165dab6eafff5782afe6bac9f21df",           "22efa97002cfcbad167f5a9ca5fedf165dab6eafff5782afe6baca021df",
     "fffffdd10568ffd303452e980a5635a0120e9a254915000a87d501945361de21",                                                                                  "22efa97002cfcbad167f5a9ca5fedf165dab6eafff5782afe6bac9f21df0000",
     "0",                                                                                                                                                                                                                             "10000",
     17,                                                                                                                                                                                                                                                                                                      "65536",
     "65536"                                                                                                                                                                                                                                                                                                                                                                                           },
    {"ffffffff",
     "2",                                                                     "100000001",
     "fffffffd",                                                                                                                                          "1fffffffe",
     "7fffffff",                                                                                                                                                                                                                      "1",
     32,                                                                                                                                                                                                                                                                                                      "4294967295",
     "4294967295"                                                                                                                                                                                                                                                                                                                                                                                      },
    {"ffffffff",
     "21433288e16ebe80fa95c24c1ae7d510557ed4d19b885dc0a68cdb54088",           "21433288e16ebe80fa95c24c1ae7d510557ed4d19b885dc0a69cdb54087",
     "fffffdebccd771e91417f056a3db3e5182aefaa812b2e6477a23f598324abf77",                                                                                  NULL,
     "0",                                                                                                                                                                                                                             "ffffffff",
     32,                                                                                                                                                                                                                                                                                                      "4294967295",
     "4294967295"                                                                                                                                                                                                                                                                                                                                                                                      },
    {"100000000",
     "ffff",                                                                  "10000ffff",
     "ffff0001",                                                                                                                                          "ffff00000000",
     "10001",                                                                                                                                                                                                                         "1",
     33,                                                                                                                                                                                                                                                                                                      "4294967296",
     "4294967296"                                                                                                                                                                                                                                                                                                                                                                                      },
    {"100000000",
     "35ea88826cffb0f0f79edc82",                                              "35ea88826cffb0f1f79edc82",
     "ffffffffffffffffffffffffffffffffffffffffca15777d93004f100861237e",                                                                                  "35ea88826cffb0f0f79edc8200000000",
     "0",                                                                                                                                                                                                                             "100000000",
     33,                                                                                                                                                                                                                                                                                                      "4294967296",
     "4294967296"                                                                                                                                                                                                                                                                                                                                                                                      },
    {"ffffffffffffffff",
     "100000000000000000000000000000000",                                     "10000000000000000ffffffffffffffff",
     "ffffffffffffffffffffffffffffffff0000000000000000ffffffffffffffff",                                                                                  "ffffffffffffffff00000000000000000000000000000000",
     "0",                                                                                                                                                                                                                             "ffffffffffffffff",
     64,                                                                                                                                                                                                                                                                                                      "18446744073709551615",
     "18446744073709551615"                                                                                                                                                                                                                                                                                                                                                                            },
    {"ffffffffffffffff",
     "29efebfda1eedfcfc3f724926",                                             "29efebfdb1eedfcfc3f724925",
     "fffffffffffffffffffffffffffffffffffffffd61014026e1120303c08db6d9",                                                                                  "29efebfda1eedfcf9a073894be1120303c08db6da",
     "0",                                                                                                                                                                                                                             "ffffffffffffffff",
     64,                                                                                                                                                                                                                                                                                                      "18446744073709551615",
     "18446744073709551615"                                                                                                                                                                                                                                                                                                                                                                            },
    {"10000000000000000",
     "deadbeefcafebabe",                                                      "1deadbeefcafebabe",
     "2152411035014542",                                                                                                                                  "deadbeefcafebabe0000000000000000",
     "1",                                                                                                                                                                                                                             "2152411035014542",
     65,                                                                                                                                                                                                                                                                                                      "18446744073709551616",
     "18446744073709551616"                                                                                                                                                                                                                                                                                                                                                                            },
    {"10000000000000000",
     "1debfa28fdb92dab2669816af38f6c159d6a38",                                "1debfa28fdb92dab2669826af38f6c159d6a38",
     "ffffffffffffffffffffffffffe21405d70246d254d9967f950c7093ea6295c8",                                                                                  "1debfa28fdb92dab2669816af38f6c159d6a380000000000000000",
     "0",                                                                                                                                                                                                                             "10000000000000000",
     65,                                                                                                                                                                                                                                                                                                      "18446744073709551616",
     "18446744073709551616"                                                                                                                                                                                                                                                                                                                                                                            },
    {"ffffffffffffffffffffffffffffffff",
     "1",                                                                     "100000000000000000000000000000000",
     "fffffffffffffffffffffffffffffffe",                                                                                                                  "ffffffffffffffffffffffffffffffff",
     "ffffffffffffffffffffffffffffffff",                                                                                                                                                                                              "0",
     128,                                                                                                                                                                                                                                                                                                     "340282366920938463463374607431768211455",
     "340282366920938463463374607431768211455"                                                                                                                                                                                                                                                                                                                                                         },
    {"ffffffffffffffffffffffffffffffff",
     "10000",                                                                 "10000000000000000000000000000ffff",
     "fffffffffffffffffffffffffffeffff",                                                                                                                  "ffffffffffffffffffffffffffffffff0000",
     "ffffffffffffffffffffffffffff",                                                                                                                                                                                                  "ffff",
     128,                                                                                                                                                                                                                                                                                                     "340282366920938463463374607431768211455",
     "340282366920938463463374607431768211455"                                                                                                                                                                                                                                                                                                                                                         },
    {"100000000000000000000000000000000",
     "35ea88826cffb0f0f79edc82",                                              "10000000035ea88826cffb0f0f79edc82",
     "ffffffffca15777d93004f0f0861237e",                                                                                                                  "35ea88826cffb0f0f79edc8200000000000000000000000000000000",
     "4bf846493",                                                                                                                                                                                                                     "66eede8a4949e71109c995a",
     129,                                                                                                                                                                                                                                                                                                     "340282366920938463463374607431768211456",
     "340282366920938463463374607431768211456"                                                                                                                                                                                                                                                                                                                                                         },
    {"100000000000000000000000000000000",
     "ffffffffffffffffffffffffffffffff",                                      "1ffffffffffffffffffffffffffffffff",
     "1",                                                                                                                                                 "ffffffffffffffffffffffffffffffff00000000000000000000000000000000",
     "1",                                                                                                                                                                                                                             "1",
     129,                                                                                                                                                                                                                                                                                                     "340282366920938463463374607431768211456",
     "340282366920938463463374607431768211456"                                                                                                                                                                                                                                                                                                                                                         },
    {"100000000000000000000000000000001",
     "2",                                                                     "100000000000000000000000000000003",
     "ffffffffffffffffffffffffffffffff",                                                                                                                  "200000000000000000000000000000002",
     "80000000000000000000000000000000",                                                                                                                                                                                              "1",
     129,                                                                                                                                                                                                                                                                                                     "340282366920938463463374607431768211457",
     "340282366920938463463374607431768211457"                                                                                                                                                                                                                                                                                                                                                         },
    {"100000000000000000000000000000001",
     "ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",      "100000000000000000000000000000000",
     "100000000000000000000000000000002",                                                                                                                 NULL,
     "0",                                                                                                                                                                                                                             "100000000000000000000000000000001",
     129,                                                                                                                                                                                                                                                                                                     "340282366920938463463374607431768211457",
     "340282366920938463463374607431768211457"                                                                                                                                                                                                                                                                                                                                                         },
    {"7fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",
     "ffff",                                                                  "800000000000000000000000000000000000000000000000000000000000fffe",
     "7fffffffffffffffffffffffffffffffffffffffffffffffffffffffffff0000",                                                                                  NULL,
     "800080008000800080008000800080008000800080008000800080008000",                                                                                                                                                                  "7fff",
     255,                                                                                                                                                                                                                                                                                                     "57896044618658097711785492504343953926634992332820282019728792003956564819967",
     "57896044618658097711785492504343953926634992332820282019728792003956564819967"                                                                                                                                                                                                                                                                                                                   },
    {"7fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",
     "e2cbbb9d98145593a9afa39e261e34a7b6bc3c62475263c78549014",               "800000000e2cbbb9d98145593a9afa39e261e34a7b6bc3c62475263c78549013",
     "7ffffffff1d34446267ebaa6c56505c61d9e1cb584943c39db8ad9c387ab6feb",                                                                                  NULL,
     "907b7cd16",                                                                                                                                                                                                                     "97b9669b785a8bd724ba5ef4e2bc4697335e5dcd6d2e55a670f9a47",
     255,                                                                                                                                                                                                                                                                                                     "57896044618658097711785492504343953926634992332820282019728792003956564819967",
     "57896044618658097711785492504343953926634992332820282019728792003956564819967"                                                                                                                                                                                                                                                                                                                   },
    {"8000000000000000000000000000000000000000000000000000000000000000",
     "100000000000000000000000000000000",                                     "8000000000000000000000000000000100000000000000000000000000000000",
     "7fffffffffffffffffffffffffffffff00000000000000000000000000000000",                                                                                  NULL,
     "80000000000000000000000000000000",                                                                                                                                                                                              "0",
     256,                                                                                                                                                                                                                                                                                                     "57896044618658097711785492504343953926634992332820282019728792003956564819968",
     "-57896044618658097711785492504343953926634992332820282019728792003956564819968"                                                                                                                                                                                                                                                                                                                  },
    {"8000000000000000000000000000000000000000000000000000000000000000",
     "1",                                                                     "8000000000000000000000000000000000000000000000000000000000000001",
     "7fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",                                                                                  "8000000000000000000000000000000000000000000000000000000000000000",
     "8000000000000000000000000000000000000000000000000000000000000000",                                                                                                                                                              "0",
     256,                                                                                                                                                                                                                                                                                                     "57896044618658097711785492504343953926634992332820282019728792003956564819968",
     "-57896044618658097711785492504343953926634992332820282019728792003956564819968"                                                                                                                                                                                                                                                                                                                  },
    {"ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",
     "deadbeefcafebabe",                                                      "deadbeefcafebabd",
     "ffffffffffffffffffffffffffffffffffffffffffffffff2152411035014541",                                                                                  NULL,
     "1264eb564b347462c1cced725f6fa639d0a25b7059f46e0b9",                                                                                                                                                                             "70cc03be5890ccb1",
     256,                                                                                                                                                                                                                                                                                                     "115792089237316195423570985008687907853269984665640564039457584007913129639935",
     "-1"                                                                                                                                                                                                                                                                                                                                                                                              },
    {"ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",
     "325e1cfd8c364eab42bd67528ea79511070a7",                                 "325e1cfd8c364eab42bd67528ea79511070a6",
     "fffffffffffffffffffffffffffcda1e30273c9b154bd4298ad71586aeef8f58",                                                                                  NULL,
     "515273483ca19aaf6744b4c5c303",                                                                                                                                                                                                  "3563703ae86d1978d1051bb5c99c6a7c790a",
     256,                                                                                                                                                                                                                                                                                                     "115792089237316195423570985008687907853269984665640564039457584007913129639935",
     "-1"                                                                                                                                                                                                                                                                                                                                                                                              },
    {"de0b6b3a7640000",
     "1",                                                                     "de0b6b3a7640001",
     "de0b6b3a763ffff",                                                                                                                                   "de0b6b3a7640000",
     "de0b6b3a7640000",                                                                                                                                                                                                               "0",
     60,                                                                                                                                                                                                                                                                                                      "1000000000000000000",
     "1000000000000000000"                                                                                                                                                                                                                                                                                                                                                                             },
    {"de0b6b3a7640000",
     "778bed5b6594a4d29c7383d496000e05d017985d060397a31dea9e7ab5",            "778bed5b6594a4d29c7383d496000e05d017985d06117859d192027ab5",
     "ffffff887412a49a6b5b2d638c7c2b69fff1fa2fe867a2fa0a491395bcc5854b",                                                                                  NULL,
     "0",                                                                                                                                                                                                                             "de0b6b3a7640000",
     60,                                                                                                                                                                                                                                                                                                      "1000000000000000000",
     "1000000000000000000"                                                                                                                                                                                                                                                                                                                                                                             },
    {"4ee2d6d415b85acef8100000007",
     "35ea88826cffb0f0f79edc82",                                              "4ee6357c9ddf2aca071f79edc89",
     "4edf782b8d918ad3e9008612385",                                                                                                                       "109d3be2f94345a87d7a8f718ff47ce27acc3405218c558078e",
     "1768",                                                                                                                                                                                                                          "33e2149444e7675d21a6bd37",
     107,                                                                                                                                                                                                                                                                                                     "100000000000000000000000000000007",
     "100000000000000000000000000000007"                                                                                                                                                                                                                                                                                                                                                               },
    {"4ee2d6d415b85acef8100000007",
     "9682e07791572d53911c9b08bb9c91222867c53f000e394b870e4e1b093e3b4",       "9682e07791572d53911c9b08bb9c912228681421d6e24f03e1dd462b093e3bb",
     "f697d1f886ea8d2ac6ee364f744636eddd79889a3d6c5dc6cd3c0a9f4f6c1c53",                                                                                  NULL,
     "0",                                                                                                                                                                                                                             "4ee2d6d415b85acef8100000007",
     107,                                                                                                                                                                                                                                                                                                     "100000000000000000000000000000007",
     "100000000000000000000000000000007"                                                                                                                                                                                                                                                                                                                                                               },
    {"deadbeefcafebabe",
     "2",                                                                     "deadbeefcafebac0",
     "deadbeefcafebabc",                                                                                                                                  "1bd5b7ddf95fd757c",
     "6f56df77e57f5d5f",                                                                                                                                                                                                              "0",
     64,                                                                                                                                                                                                                                                                                                      "16045690984503098046",
     "16045690984503098046"                                                                                                                                                                                                                                                                                                                                                                            },
    {"13e9f6b7a1774f",
     "ffff",                                                                  "13e9f6b7a2774e",
     "13e9f6b7a07750",                                                                                                                                    "13e9e2cdaabfad88b1",
     "13ea0aa1ac",                                                                                                                                                                                                                    "18fb",
     53,                                                                                                                                                                                                                                                                                                      "5605270409541455",
     "5605270409541455"                                                                                                                                                                                                                                                                                                                                                                                },
    {"13e9f6b7a1774f",
     "ffffffffffffffff",                                                      "10013e9f6b7a1774e",
     "ffffffffffffffffffffffffffffffffffffffffffffffff0013e9f6b7a17750",                                                                                  "13e9f6b7a1774effec1609485e88b1",
     "0",                                                                                                                                                                                                                             "13e9f6b7a1774f",
     53,                                                                                                                                                                                                                                                                                                      "5605270409541455",
     "5605270409541455"                                                                                                                                                                                                                                                                                                                                                                                },
    {"e2cbbb9d98145593a9afa39e261e34a7b6bc3c62475263c78549014",
     "100000000000000000000000000000000",                                     "e2cbbb9d98145593a9afa3ae261e34a7b6bc3c62475263c78549014",
     "e2cbbb9d98145593a9afa38e261e34a7b6bc3c62475263c78549014",                                                                                           NULL,
     "e2cbbb9d98145593a9afa39",                                                                                                                                                                                                       "e261e34a7b6bc3c62475263c78549014",
     220,                                                                                                                                                                                                                                                                                                     "1492774297501637567509767163008877972808610901756632603081856815124",
     "1492774297501637567509767163008877972808610901756632603081856815124"                                                                                                                                                                                                                                                                                                                             },
    {"e2cbbb9d98145593a9afa39e261e34a7b6bc3c62475263c78549014",
     "7fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",      "800000000e2cbbb9d98145593a9afa39e261e34a7b6bc3c62475263c78549013",
     "800000000e2cbbb9d98145593a9afa39e261e34a7b6bc3c62475263c78549015",                                                                                  NULL,
     "0",                                                                                                                                                                                                                             "e2cbbb9d98145593a9afa39e261e34a7b6bc3c62475263c78549014",
     220,                                                                                                                                                                                                                                                                                                     "1492774297501637567509767163008877972808610901756632603081856815124",
     "1492774297501637567509767163008877972808610901756632603081856815124"                                                                                                                                                                                                                                                                                                                             },
    {"59b0c70ea06d7a69",
     "deadbeefcafebabe",                                                      "1385e85fe6b6c3527",
     "ffffffffffffffffffffffffffffffffffffffffffffffff7b03081ed56ebfab",                                                                                  "4e042bfa6ae6c7bfdaf222a7ea5f23ee",
     "0",                                                                                                                                                                                                                             "59b0c70ea06d7a69",
     63,                                                                                                                                                                                                                                                                                                      "6462884330911660649",
     "6462884330911660649"                                                                                                                                                                                                                                                                                                                                                                             },
    {"22efa97002cfcbad167f5a9ca5fedf165dab6eafff5782afe6bac9f21df",
     "1",                                                                     "22efa97002cfcbad167f5a9ca5fedf165dab6eafff5782afe6bac9f21e0",
     "22efa97002cfcbad167f5a9ca5fedf165dab6eafff5782afe6bac9f21de",                                                                                       "22efa97002cfcbad167f5a9ca5fedf165dab6eafff5782afe6bac9f21df",
     "22efa97002cfcbad167f5a9ca5fedf165dab6eafff5782afe6bac9f21df",                                                                                                                                                                   "0",
     234,                                                                                                                                                                                                                                                                                                     "15070040431266624569613333820599995061590746946764524913774023915020767",
     "15070040431266624569613333820599995061590746946764524913774023915020767"                                                                                                                                                                                                                                                                                                                         },
    {"22efa97002cfcbad167f5a9ca5fedf165dab6eafff5782afe6bac9f21df",
     "ff8b2a6aab74fe5766eebc578f4ecb4f",                                      "22efa97002cfcbad167f5a9ca60ed7c9045625ffe4cdf19bac33beded2e",
     "22efa97002cfcbad167f5a9ca5eee663b700b76019e113c42141d505690",                                                                                       NULL,
     "22ffa278be0cd23a83a1adb37e7",                                                                                                                                                                                                   "1e4b5a8f40b1ce080cbfbaab7c42b496",
     234,                                                                                                                                                                                                                                                                                                     "15070040431266624569613333820599995061590746946764524913774023915020767",
     "15070040431266624569613333820599995061590746946764524913774023915020767"                                                                                                                                                                                                                                                                                                                         },
    {"ff8b2a6aab74fe5766eebc578f4ecb4f",
     "35ea88826cffb0f0f79edc82",                                              "ff8b2a6ae15f86d9d3ee6d4886eda7d1",
     "ff8b2a6a758a75d4f9ef0b6697afeecd",                                                                                                                  "35d1ed40fb0218fe442032ed3d6827cbea731be485bc4679307d221e",
     "4bd59a677",                                                                                                                                                                                                                     "131b88bea6456ab4ce47fee1",
     128,                                                                                                                                                                                                                                                                                                     "339675728500941841680909889820859222863",
     "339675728500941841680909889820859222863"                                                                                                                                                                                                                                                                                                                                                         },
    {"ff8b2a6aab74fe5766eebc578f4ecb4f",
     "11d9cf16f29a9f1ced66b447f45b096d3801b73c446ab8c82e261237776c655",       "11d9cf16f29a9f1ced66b447f45b097d30b45de6fbba9e3e9d11d7b06c591a4",
     "fee2630e90d6560e312994bb80ba4f6a2c0b0ef6e72e52cae40c5b3417d804fa",                                                                                  NULL,
     "0",                                                                                                                                                                                                                             "ff8b2a6aab74fe5766eebc578f4ecb4f",
     128,                                                                                                                                                                                                                                                                                                     "339675728500941841680909889820859222863",
     "339675728500941841680909889820859222863"                                                                                                                                                                                                                                                                                                                                                         },
    {"1137e2d4f398ee4b5c1a9533d918086edd77d866e61127e26b524ace0d8d87",
     "2",                                                                     "1137e2d4f398ee4b5c1a9533d918086edd77d866e61127e26b524ace0d8d89",
     "1137e2d4f398ee4b5c1a9533d918086edd77d866e61127e26b524ace0d8d85",                                                                                    "226fc5a9e731dc96b8352a67b23010ddbaefb0cdcc224fc4d6a4959c1b1b0e",
     "89bf16a79cc7725ae0d4a99ec8c04376ebbec33730893f135a9256706c6c3",                                                                                                                                                                 "1",
     245,                                                                                                                                                                                                                                                                                                     "30422111524668776627962243615592347884412124685397456966432781117544041863",
     "30422111524668776627962243615592347884412124685397456966432781117544041863"                                                                                                                                                                                                                                                                                                                      },
    {"1137e2d4f398ee4b5c1a9533d918086edd77d866e61127e26b524ace0d8d87",
     "62fb85ec0c2607f9880a6e73c49ea44371ff3a60741f31075a5b0f0acdebe",         "17679b33b45b4ecaf49b3c1b1561f2b31497cc0ced531af2e0f7fbbeba6c45",
     "b082a7632d68dcbc399ee4c9cce1e2aa657e4c0decf34d1f5ac99dd60aec9",                                                                                     NULL,
     "2",                                                                                                                                                                                                                             "4d8721772142d4c2b194765608433e66f37f11ad78d41c18006e8ecb3d00b",
     245,                                                                                                                                                                                                                                                                                                     "30422111524668776627962243615592347884412124685397456966432781117544041863",
     "30422111524668776627962243615592347884412124685397456966432781117544041863"                                                                                                                                                                                                                                                                                                                      },
    {"1",
     "ffff",                                                                  "10000",
     "ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff0002",                                                                                  "ffff",
     "0",                                                                                                                                                                                                                             "1",
     1,                                                                                                                                                                                                                                                                                                       "1",
     "1"                                                                                                                                                                                                                                                                                                                                                                                               },
    {"1",
     "9e5b74c718a2aa216ac1f6192bab215122",                                    "9e5b74c718a2aa216ac1f6192bab215123",
     "ffffffffffffffffffffffffffffff61a48b38e75d55de953e09e6d454deaedf",                                                                                  "9e5b74c718a2aa216ac1f6192bab215122",
     "0",                                                                                                                                                                                                                             "1",
     1,                                                                                                                                                                                                                                                                                                       "1",
     "1"                                                                                                                                                                                                                                                                                                                                                                                               },
    {"131ce1cd7be8a7d83351",
     "100000000000000000000000000000000",                                     "1000000000000131ce1cd7be8a7d83351",
     "ffffffffffffffffffffffffffffffff000000000000131ce1cd7be8a7d83351",                                                                                  "131ce1cd7be8a7d8335100000000000000000000000000000000",
     "0",                                                                                                                                                                                                                             "131ce1cd7be8a7d83351",
     77,                                                                                                                                                                                                                                                                                                      "90257742805855064568657",
     "90257742805855064568657"                                                                                                                                                                                                                                                                                                                                                                         },
    {"131ce1cd7be8a7d83351",
     "0",                                                                     "131ce1cd7be8a7d83351",
     "131ce1cd7be8a7d83351",                                                                                                                              "0",
     NULL,                                                                                                                                                                                                                            NULL,
     77,                                                                                                                                                                                                                                                                                                      "90257742805855064568657",
     "90257742805855064568657"                                                                                                                                                                                                                                                                                                                                                                         },
    {"21433288e16ebe80fa95c24c1ae7d510557ed4d19b885dc0a68cdb54088",
     "deadbeefcafebabe",                                                      "21433288e16ebe80fa95c24c1ae7d510557ed4d19b96489c95898b3fb46",
     "21433288e16ebe80fa95c24c1ae7d510557ed4d19b7a72e4b7902b685ca",                                                                                       NULL,
     "263d661430dfa2785bbb3df66c1e41587cb826404df",                                                                                                                                                                                   "a4b80b5b90ad9d06",
     234,                                                                                                                                                                                                                                                                                                     "14348079237173892932578677907566393974813014300777777423233062836453512",
     "14348079237173892932578677907566393974813014300777777423233062836453512"                                                                                                                                                                                                                                                                                                                         },
    {"21433288e16ebe80fa95c24c1ae7d510557ed4d19b885dc0a68cdb54088",
     "ffffffff",                                                              "21433288e16ebe80fa95c24c1ae7d510557ed4d19b885dc0a69cdb54087",
     "21433288e16ebe80fa95c24c1ae7d510557ed4d19b885dc0a67cdb54089",                                                                                       NULL,
     "2143328902b1f109fd47b356182f88666dae5d380936baf8afc",                                                                                                                                                                           "3964cb84",
     234,                                                                                                                                                                                                                                                                                                     "14348079237173892932578677907566393974813014300777777423233062836453512",
     "14348079237173892932578677907566393974813014300777777423233062836453512"                                                                                                                                                                                                                                                                                                                         },
    {"11d9cf16f29a9f1ced66b447f45b096d3801b73c446ab8c82e261237776c655",
     "1",                                                                     "11d9cf16f29a9f1ced66b447f45b096d3801b73c446ab8c82e261237776c656",
     "11d9cf16f29a9f1ced66b447f45b096d3801b73c446ab8c82e261237776c654",                                                                                   "11d9cf16f29a9f1ced66b447f45b096d3801b73c446ab8c82e261237776c655",
     "11d9cf16f29a9f1ced66b447f45b096d3801b73c446ab8c82e261237776c655",                                                                                                                                                               "0",
     249,                                                                                                                                                                                                                                                                                                     "504634594945889532491300771439111157362821214347044578429838447889018701397",
     "504634594945889532491300771439111157362821214347044578429838447889018701397"                                                                                                                                                                                                                                                                                                                     },
    {"11d9cf16f29a9f1ced66b447f45b096d3801b73c446ab8c82e261237776c655",
     "100000000000000000000000000000000",                                     "11d9cf16f29a9f1ced66b447f45b097d3801b73c446ab8c82e261237776c655",
     "11d9cf16f29a9f1ced66b447f45b095d3801b73c446ab8c82e261237776c655",                                                                                   NULL,
     "11d9cf16f29a9f1ced66b447f45b096",                                                                                                                                                                                               "d3801b73c446ab8c82e261237776c655",
     249,                                                                                                                                                                                                                                                                                                     "504634594945889532491300771439111157362821214347044578429838447889018701397",
     "504634594945889532491300771439111157362821214347044578429838447889018701397"                                                                                                                                                                                                                                                                                                                     },
    {"3535b",
     "35ea88826cffb0f0f79edc82",                                              "35ea88826cffb0f0f7a22fdd",
     "ffffffffffffffffffffffffffffffffffffffffca15777d93004f0f086476d9",                                                                                  "b34dce2816b2b814eccd1c7c8836",
     "0",                                                                                                                                                                                                                             "3535b",
     18,                                                                                                                                                                                                                                                                                                      "217947",
     "217947"                                                                                                                                                                                                                                                                                                                                                                                          },
    {"3535b",
     "de0b6b3a7640000",                                                       "de0b6b3a767535b",
     "fffffffffffffffffffffffffffffffffffffffffffffffff21f494c589f535b",                                                                                  "2e26ee38274dec8c0000",
     "0",                                                                                                                                                                                                                             "3535b",
     18,                                                                                                                                                                                                                                                                                                      "217947",
     "217947"                                                                                                                                                                                                                                                                                                                                                                                          },
    {"325e1cfd8c364eab42bd67528ea79511070a7",
     "2",                                                                     "325e1cfd8c364eab42bd67528ea79511070a9",
     "325e1cfd8c364eab42bd67528ea79511070a5",                                                                                                             "64bc39fb186c9d56857acea51d4f2a220e14e",
     "192f0e7ec61b2755a15eb3a94753ca8883853",                                                                                                                                                                                         "1",
     146,                                                                                                                                                                                                                                                                                                     "70202229983318523952189422932918504315187367",
     "70202229983318523952189422932918504315187367"                                                                                                                                                                                                                                                                                                                                                    },
    {"325e1cfd8c364eab42bd67528ea79511070a7",
     "59b0c70ea06d7a69",                                                      "325e1cfd8c364eab42bd6ced9b187f17deb10",
     "325e1cfd8c364eab42bd61b78236ab0a2f63e",                                                                                                             "11a57ff21d4e50d1d412867c8a6cd6b6b36e0ee1fc0ee6c88ca7f",
     "8fc322a92e93f47f01a6e",                                                                                                                                                                                                         "218a717862272d89",
     146,                                                                                                                                                                                                                                                                                                     "70202229983318523952189422932918504315187367",
     "70202229983318523952189422932918504315187367"                                                                                                                                                                                                                                                                                                                                                    },
    {"173f29c6a4242c22583e2665af6540600c8fb4456b76dc0c3b07822db",
     "ffff",                                                                  "173f29c6a4242c22583e2665af6540600c8fb4456b76dc0c3b07922da",
     "173f29c6a4242c22583e2665af6540600c8fb4456b76dc0c3b07722dc",                                                                                         "173f12877a5d87fe2c1bce2788ff90facc2fa7b5b73170955efb47262dd25",
     "173f4105e52a114c698a8ff03f557fb58c45408aac01880dc3154",                                                                                                                                                                         "542f",
     225,                                                                                                                                                                                                                                                                                                     "39170664584085047058055363503838409783327775044150758911490670469851",
     "39170664584085047058055363503838409783327775044150758911490670469851"                                                                                                                                                                                                                                                                                                                            },
    {"173f29c6a4242c22583e2665af6540600c8fb4456b76dc0c3b07822db",
     "131ce1cd7be8a7d83351",                                                  "173f29c6a4242c22583e2665af6540600c8fb5773993b3cac5850562c",
     "173f29c6a4242c22583e2665af6540600c8fb3139d5a044db089fef8a",                                                                                         NULL,
     "1375ec6fb459fc4d4d32ca29382de6f1328e33",                                                                                                                                                                                        "49887545c010d1cfbb8",
     225,                                                                                                                                                                                                                                                                                                     "39170664584085047058055363503838409783327775044150758911490670469851",
     "39170664584085047058055363503838409783327775044150758911490670469851"                                                                                                                                                                                                                                                                                                                            },
    {"35ea88826cffb0f0f79edc82",
     "100000000000000000000000000000000",                                     "10000000035ea88826cffb0f0f79edc82",
     "ffffffffffffffffffffffffffffffff0000000035ea88826cffb0f0f79edc82",                                                                                  "35ea88826cffb0f0f79edc8200000000000000000000000000000000",
     "0",                                                                                                                                                                                                                             "35ea88826cffb0f0f79edc82",
     94,                                                                                                                                                                                                                                                                                                      "16686238810093702547435871362",
     "16686238810093702547435871362"                                                                                                                                                                                                                                                                                                                                                                   },
    {"35ea88826cffb0f0f79edc82",
     "173f29c6a4242c22583e2665af6540600c8fb4456b76dc0c3b07822db",             "173f29c6a4242c22583e2665af6540600fee5ccd9246d71b4a816ff5d",
     "fffffffe8c0d6395bdbd3dda7c1d99a509abf9ff6cef442bb591f02d4726b9a7",                                                                                  NULL,
     "0",                                                                                                                                                                                                                             "35ea88826cffb0f0f79edc82",
     94,                                                                                                                                                                                                                                                                                                      "16686238810093702547435871362",
     "16686238810093702547435871362"                                                                                                                                                                                                                                                                                                                                                                   },
    {"62fb85ec0c2607f9880a6e73c49ea44371ff3a60741f31075a5b0f0acdebe",
     "deadbeefcafebabe",                                                      "62fb85ec0c2607f9880a6e73c49ea44371ff3a60741f3ef2364a0bbab997c",
     "62fb85ec0c2607f9880a6e73c49ea44371ff3a60741f231c7e6c125ae2400",                                                                                     NULL,
     "71cb4a92a9210312a8b4faeecce2c40f4b2f5bacace33",                                                                                                                                                                                 "20c7920f1fbcc6e4",
     243,                                                                                                                                                                                                                                                                                                     "10930435075808205500015499216059446793859280100404105649435170160484605630",
     "10930435075808205500015499216059446793859280100404105649435170160484605630"                                                                                                                                                                                                                                                                                                                      },
    {"62fb85ec0c2607f9880a6e73c49ea44371ff3a60741f31075a5b0f0acdebe",
     "6599c31b930",                                                           "62fb85ec0c2607f9880a6e73c49ea44371ff3a60741f31075ac0a8cde97ee",
     "62fb85ec0c2607f9880a6e73c49ea44371ff3a60741f310759f57547b258e",                                                                                     NULL,
     "f96738260679ac896a4c752704f79d6a01f2227f8b4ed64538",                                                                                                                                                                            "5eff0c26c3e",
     243,                                                                                                                                                                                                                                                                                                     "10930435075808205500015499216059446793859280100404105649435170160484605630",
     "10930435075808205500015499216059446793859280100404105649435170160484605630"                                                                                                                                                                                                                                                                                                                      },
    {"2694baad6db4c9492bf5f85e2",
     "1",                                                                     "2694baad6db4c9492bf5f85e3",
     "2694baad6db4c9492bf5f85e1",                                                                                                                         "2694baad6db4c9492bf5f85e2",
     "2694baad6db4c9492bf5f85e2",                                                                                                                                                                                                     "0",
     98,                                                                                                                                                                                                                                                                                                      "191043727261948492755356321250",
     "191043727261948492755356321250"                                                                                                                                                                                                                                                                                                                                                                  },
    {"2694baad6db4c9492bf5f85e2",
     "e991f77c9f551abfd",                                                     "2694baae5746c0c5cb4b131df",
     "2694baac8422d1cc8ca0dd9e5",                                                                                                                         "23335d71dd3fa2cfe33a507c5d471bffa89657465a",
     "2a4931d0",                                                                                                                                                                                                                      "b20f73e053df35b52",
     98,                                                                                                                                                                                                                                                                                                      "191043727261948492755356321250",
     "191043727261948492755356321250"                                                                                                                                                                                                                                                                                                                                                                  },
    {"778bed5b6594a4d29c7383d496000e05d017985d060397a31dea9e7ab5",
     "35ea88826cffb0f0f79edc82",                                              "778bed5b6594a4d29c7383d496000e05d04d82e5887097540ee23d5737",
     "778bed5b6594a4d29c7383d496000e05cfe1add4839697f22cf2ff9e33",                                                                                        NULL,
     "2379eeea28691897646bb21fc476d06e669",                                                                                                                                                                                           "349b509665ca00251b4d3d63",
     231,                                                                                                                                                                                                                                                                                                     "3222969704946870905135598966958863169187815871725777128236501815950005",
     "3222969704946870905135598966958863169187815871725777128236501815950005"                                                                                                                                                                                                                                                                                                                          },
    {"778bed5b6594a4d29c7383d496000e05d017985d060397a31dea9e7ab5",
     "ffff",                                                                  "778bed5b6594a4d29c7383d496000e05d017985d060397a31dea9f7ab4",
     "778bed5b6594a4d29c7383d496000e05d017985d060397a31dea9d7ab6",                                                                                        "778b75cf78393f3df7a0e761122b7805c211c8456da6919f8647809016854b",
     "778c64e7ca7c6f4f0bc28f972597339d03b49c11a21539b857a2f6",                                                                                                                                                                        "1dab",
     231,                                                                                                                                                                                                                                                                                                     "3222969704946870905135598966958863169187815871725777128236501815950005",
     "3222969704946870905135598966958863169187815871725777128236501815950005"                                                                                                                                                                                                                                                                                                                          },
    {"6599c31b930",
     "2",                                                                     "6599c31b932",
     "6599c31b92e",                                                                                                                                       "cb338637260",
     "32cce18dc98",                                                                                                                                                                                                                   "0",
     43,                                                                                                                                                                                                                                                                                                      "6981942360368",
     "6981942360368"                                                                                                                                                                                                                                                                                                                                                                                   },
    {"6599c31b930",
     "10000000000000000",                                                     "1000006599c31b930",
     "ffffffffffffffffffffffffffffffffffffffffffffffff000006599c31b930",                                                                                  "6599c31b9300000000000000000",
     "0",                                                                                                                                                                                                                             "6599c31b930",
     43,                                                                                                                                                                                                                                                                                                      "6981942360368",
     "6981942360368"                                                                                                                                                                                                                                                                                                                                                                                   },
    {"29efebfda1eedfcfc3f724926",
     "ffff",                                                                  "29efebfda1eedfcfc3f734925",
     "29efebfda1eedfcfc3f714927",                                                                                                                         "29efc20db5f13de0e427609b3b6da",
     "29f015edb7dc97ac5ba38",                                                                                                                                                                                                         "35e",
     98,                                                                                                                                                                                                                                                                                                      "207662929734100463577841420582",
     "207662929734100463577841420582"                                                                                                                                                                                                                                                                                                                                                                  },
    {"29efebfda1eedfcfc3f724926",
     "8000000000000000000000000000000000000000000000000000000000000000",      "80000000000000000000000000000000000000029efebfda1eedfcfc3f724926",
     "80000000000000000000000000000000000000029efebfda1eedfcfc3f724926",                                                                                  NULL,
     "0",                                                                                                                                                                                                                             "29efebfda1eedfcfc3f724926",
     98,                                                                                                                                                                                                                                                                                                      "207662929734100463577841420582",
     "207662929734100463577841420582"                                                                                                                                                                                                                                                                                                                                                                  },
    {"9e5b74c718a2aa216ac1f6192bab215122",
     "100000000000000000000000000000000",                                     "9f5b74c718a2aa216ac1f6192bab215122",
     "9d5b74c718a2aa216ac1f6192bab215122",                                                                                                                NULL,
     "9e",                                                                                                                                                                                                                            "5b74c718a2aa216ac1f6192bab215122",
     136,                                                                                                                                                                                                                                                                                                     "53886180065711623885464920002800694415650",
     "53886180065711623885464920002800694415650"                                                                                                                                                                                                                                                                                                                                                       },
    {"9e5b74c718a2aa216ac1f6192bab215122",
     "13e9f6b7a1774f",                                                        "9e5b74c718a2aa216ac20a032262c2c871",
     "9e5b74c718a2aa216ac1e22f34f37fd9d3",                                                                                                                "c51838589829c7ef72e7b7cda767a1016d26aa5a060d77e",
     "7f3bc09a6b24784f132c5",                                                                                                                                                                                                         "7b903c5341357",
     136,                                                                                                                                                                                                                                                                                                     "53886180065711623885464920002800694415650",
     "53886180065711623885464920002800694415650"                                                                                                                                                                                                                                                                                                                                                       },
    {"2",
     "1137e2d4f398ee4b5c1a9533d918086edd77d866e61127e26b524ace0d8d87",        "1137e2d4f398ee4b5c1a9533d918086edd77d866e61127e26b524ace0d8d89",
     "ffeec81d2b0c6711b4a3e56acc26e7f7912288279919eed81d94adb531f2727b",                                                                                  "226fc5a9e731dc96b8352a67b23010ddbaefb0cdcc224fc4d6a4959c1b1b0e",
     "0",                                                                                                                                                                                                                             "2",
     2,                                                                                                                                                                                                                                                                                                       "2",
     "2"                                                                                                                                                                                                                                                                                                                                                                                               },
    {"9682e07791572d53911c9b08bb9c91222867c53f000e394b870e4e1b093e3b4",
     "1",                                                                     "9682e07791572d53911c9b08bb9c91222867c53f000e394b870e4e1b093e3b5",
     "9682e07791572d53911c9b08bb9c91222867c53f000e394b870e4e1b093e3b3",                                                                                   "9682e07791572d53911c9b08bb9c91222867c53f000e394b870e4e1b093e3b4",
     "9682e07791572d53911c9b08bb9c91222867c53f000e394b870e4e1b093e3b4",                                                                                                                                                               "0",
     252,                                                                                                                                                                                                                                                                                                     "4254885413789539221805691698483619742716010840629829346307798333482863944628",
     "4254885413789539221805691698483619742716010840629829346307798333482863944628"                                                                                                                                                                                                                                                                                                                    },
    {"9682e07791572d53911c9b08bb9c91222867c53f000e394b870e4e1b093e3b4",
     "3535b",                                                                 "9682e07791572d53911c9b08bb9c91222867c53f000e394b870e4e1b097370f",
     "9682e07791572d53911c9b08bb9c91222867c53f000e394b870e4e1b0909059",                                                                                   NULL,
     "2d421e125044c8028c3ecc2bf7925e7d5047108a6a257335b8176c87cef",                                                                                                                                                                   "fdbf",
     252,                                                                                                                                                                                                                                                                                                     "4254885413789539221805691698483619742716010840629829346307798333482863944628",
     "4254885413789539221805691698483619742716010840629829346307798333482863944628"                                                                                                                                                                                                                                                                                                                    },
    {"e991f77c9f551abfd",
     "35ea88826cffb0f0f79edc82",                                              "35ea8891061f28baecf0887f",
     "ffffffffffffffffffffffffffffffffffffffffca15778c2c1fc6d8fdb2cf7b",                                                                                  "313134358ff302809616b2661c715c5ea046cc27a",
     "0",                                                                                                                                                                                                                             "e991f77c9f551abfd",
     68,                                                                                                                                                                                                                                                                                                      "269288086353302629373",
     "269288086353302629373"                                                                                                                                                                                                                                                                                                                                                                           },
    {"e991f77c9f551abfd",
     "2694baad6db4c9492bf5f85e2",                                             "2694baae5746c0c5cb4b131df",
     "fffffffffffffffffffffffffffffffffffffffd96b45537bdd2e33735f2261b",                                                                                  "23335d71dd3fa2cfe33a507c5d471bffa89657465a",
     "0",                                                                                                                                                                                                                             "e991f77c9f551abfd",
     68,                                                                                                                                                                                                                                                                                                      "269288086353302629373",
     "269288086353302629373"                                                                                                                                                                                                                                                                                                                                                                           },
    {"1debfa28fdb92dab2669816af38f6c159d6a38",
     "2",                                                                     "1debfa28fdb92dab2669816af38f6c159d6a3a",
     "1debfa28fdb92dab2669816af38f6c159d6a36",                                                                                                            "3bd7f451fb725b564cd302d5e71ed82b3ad470",
     "ef5fd147edc96d59334c0b579c7b60aceb51c",                                                                                                                                                                                         "0",
     149,                                                                                                                                                                                                                                                                                                     "667278123029608764300667393448586098398554680",
     "667278123029608764300667393448586098398554680"                                                                                                                                                                                                                                                                                                                                                   },
    {"ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",
     "8000000000000000000000000000000000000000000000000000000000000001",      "8000000000000000000000000000000000000000000000000000000000000000",
     "7ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffe",                                                                                  NULL,
     "1",                                                                                                                                                                                                                             "7ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffe",
     256,                                                                                                                                                                                                                                                                                                     "115792089237316195423570985008687907853269984665640564039457584007913129639935",
     "-1"                                                                                                                                                                                                                                                                                                                                                                                              },
    {"ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",
     "ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",      "fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffe",
     "0",                                                                                                                                                 NULL,
     "1",                                                                                                                                                                                                                             "0",
     256,                                                                                                                                                                                                                                                                                                     "115792089237316195423570985008687907853269984665640564039457584007913129639935",
     "-1"                                                                                                                                                                                                                                                                                                                                                                                              },
    {"fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffe",
     "ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",      "fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffd",
     "ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",                                                                                  NULL,
     "0",                                                                                                                                                                                                                             "fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffe",
     256,                                                                                                                                                                                                                                                                                                     "115792089237316195423570985008687907853269984665640564039457584007913129639934",
     "-2"                                                                                                                                                                                                                                                                                                                                                                                              },
    {"8000000000000000000000000000000000000000000000000000000000000005",
     "8000000000000000000000000000000000000000000000000000000000000003",      "8",
     "2",                                                                                                                                                 NULL,
     "1",                                                                                                                                                                                                                             "2",
     256,                                                                                                                                                                                                                                                                                                     "57896044618658097711785492504343953926634992332820282019728792003956564819973",
     "-57896044618658097711785492504343953926634992332820282019728792003956564819963"                                                                                                                                                                                                                                                                                                                  },
};
// clang-format on

typedef struct {
    const char *value;
    uint32_t    base;
    const char *expected;
} base_vector_t;

// clang-format off
static const base_vector_t base_vectors[] = {
    {"0",                                                                2,  "0"                                                                                     },
    {"0",                                                                3,  "0"                                                                                     },
    {"0",                                                                4,  "0"                                                                                     },
    {"0",                                                                5,  "0"                                                                                     },
    {"0",                                                                6,  "0"                                                                                     },
    {"0",                                                                7,  "0"                                                                                     },
    {"0",                                                                8,  "0"                                                                                     },
    {"0",                                                                9,  "0"                                                                                     },
    {"0",                                                                10, "0"                                                                                     },
    {"0",                                                                11, "0"                                                                                     },
    {"0",                                                                12, "0"                                                                                     },
    {"0",                                                                13, "0"                                                                                     },
    {"0",                                                                14, "0"                                                                                     },
    {"0",                                                                15, "0"                                                                                     },
    {"0",                                                                16, "0"                                                                                     },
    {"ff",                                                               2,  "11111111"                                                                              },
    {"ff",                                                               3,  "100110"                                                                                },
    {"ff",                                                               4,  "3333"                                                                                  },
    {"ff",                                                               5,  "2010"                                                                                  },
    {"ff",                                                               6,  "1103"                                                                                  },
    {"ff",                                                               7,  "513"                                                                                   },
    {"ff",                                                               8,  "377"                                                                                   },
    {"ff",                                                               9,  "313"                                                                                   },
    {"ff",                                                               10, "255"                                                                                   },
    {"ff",                                                               11, "212"                                                                                   },
    {"ff",                                                               12, "193"                                                                                   },
    {"ff",                                                               13, "168"                                                                                   },
    {"ff",                                                               14, "143"                                                                                   },
    {"ff",                                                               15, "120"                                                                                   },
    {"ff",                                                               16, "ff"                                                                                    },
    {"10000000000000005",                                                2,  "10000000000000000000000000000000000000000000000000000000000000101"                     },
    {"10000000000000005",                                                3,  "11112220022122120101211020120210210212010"                                             },
    {"10000000000000005",                                                4,  "100000000000000000000000000000011"                                                     },
    {"10000000000000005",                                                5,  "2214220303114400424121122441"                                                          },
    {"10000000000000005",                                                6,  "3520522010102100444244433"                                                             },
    {"10000000000000005",                                                7,  "45012021522523134134610"                                                               },
    {"10000000000000005",                                                8,  "2000000000000000000005"                                                                },
    {"10000000000000005",                                                9,  "145808576354216723763"                                                                 },
    {"10000000000000005",                                                10, "18446744073709551621"                                                                  },
    {"10000000000000005",                                                11, "335500516a42907128a"                                                                   },
    {"10000000000000005",                                                12, "839365134a2a240719"                                                                    },
    {"10000000000000005",                                                13, "219505a9511a867b78"                                                                    },
    {"10000000000000005",                                                14, "8681049adb03db177"                                                                     },
    {"10000000000000005",                                                15, "2c1d56b648c6cd116"                                                                     },
    {"10000000000000005",                                                16, "10000000000000005"                                                                     },
    {"4ee2d6d415b85acef8100000007",
     2,                                                                      "100111011100010110101101101010000010101101110000101101011001110111110000001000000000000000000"
     "00000000000111"                                                                                                                                         },
    {"4ee2d6d415b85acef8100000007",
     3,                                                                      "10020100222112020022012002112212200111210100100212011001221102111222"                  },
    {"4ee2d6d415b85acef8100000007",                                      4,  "103232023112311001112320112230323320010000000000000013"                                },
    {"4ee2d6d415b85acef8100000007",                                      5,  "3224400242314100000000000000000000000000000012"                                        },
    {"4ee2d6d415b85acef8100000007",                                      6,  "112515054330412510234151534131513520550555"                                            },
    {"4ee2d6d415b85acef8100000007",                                      7,  "52465643041402420662043363014513415442"                                                },
    {"4ee2d6d415b85acef8100000007",                                      8,  "235613266501267026547370040000000007"                                                  },
    {"4ee2d6d415b85acef8100000007",                                      9,  "3210875208162485614710325131842458"                                                    },
    {"4ee2d6d415b85acef8100000007",                                      10, "100000000000000000000000000000007"                                                     },
    {"4ee2d6d415b85acef8100000007",                                      11, "580484a888116427925400445651918"                                                       },
    {"4ee2d6d415b85acef8100000007",                                      12, "507b5b63087095b00b1079a7a8245b"                                                        },
    {"4ee2d6d415b85acef8100000007",                                      13, "65b168715c86109c618118014a773"                                                         },
    {"4ee2d6d415b85acef8100000007",                                      14, "b4a3d2d5a619bb0a6c1c78832659"                                                          },
    {"4ee2d6d415b85acef8100000007",                                      15, "1b604bc4c4d46ac766034bb1e972"                                                          },
    {"4ee2d6d415b85acef8100000007",                                      16, "4ee2d6d415b85acef8100000007"                                                           },
    {"ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",
     2,                                                                      "111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111"
     "111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111"
     "1111111111111111111111111111111111111111111111111111111111111111111111"                                                                                 },
    {"ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",
     3,                                                                      "120220022011022222021222211211122100001221220120002000211022110202211121001212021010210200020"
     "010121011202120211110021000020122121222212000211211110200012022202120"                                                                                  },
    {"ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",
     4,                                                                      "333333333333333333333333333333333333333333333333333333333333333333333333333333333333333333333"
     "33333333333333333333333333333333333"                                                                                                                    },
    {"ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",
     5,                                                                      "122242020310323440004213320234320004211342203101012040131322434122131220223214420024222201102"
     "041122042141434220"                                                                                                                                     },
    {"ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",
     6,                                                                      "102141054220150202303402031235430352514100302011421313520003053134540230521130103504032103113"
     "1454023"                                                                                                                                                },
    {"ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",
     7,                                                                      "1305336342255552261600605300031214216232215505641116611015226121616143654242212022350312132"
     "1"                                                                                                                                                      },
    {"ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",
     8,                                                                      "17777777777777777777777777777777777777777777777777777777777777777777777777777777777777"},
    {"ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",
     9,                                                                      "526264288258754570057816060738422747055233720203534676743230218558760754420168676"     },
    {"ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",
     10,                                                                     "115792089237316195423570985008687907853269984665640564039457584007913129639935"        },
    {"ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",
     11,                                                                     "10019a172a257928338136918a0879a501318791a398a4442a134074498897160a992314188"           },
    {"ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",
     12,                                                                     "2923231848b3961a5916a592b74b679ab5ba4431609480132970774a58171a3101bb7313"              },
    {"ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",
     13,                                                                     "178a9ba9084cca3920ab3b79654bc161214488ab1952946001b873686b852c35486582"                },
    {"ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",
     14,                                                                     "1c38266036168d3994a19662bd4a5a5543b340d6d9c15a472d88dd5603115b2c5611"                  },
    {"ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",
     15,                                                                     "423182791a2872248a8025e2a5dd9b280362194759e6d4cd299338e9a1e0128a40"                    },
    {"ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff",
     16,                                                                     "ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff"                      },
};
// clang-format on

static void set_hex(const char *hex, uint256_t *n)
{
    uint8_t bytes[32] = {0};
    size_t  len       = strlen(hex);

    for (size_t i = 0; i < len; i++) {
        char    c = hex[len - 1 - i];
        uint8_t v = (c >= 'a') ? (uint8_t) (c - 'a' + 10) : (uint8_t) (c - '0');

        bytes[32 - 1 - i / 2] |= (uint8_t) (v << (4 * (i % 2)));
    }
    readu256BE(bytes, n);
}

/* Minimal lowercase hexadecimal form, read from the words so that it does not rely on tostring. */
static void get_hex(const uint256_t *n, char *out)
{
    static const char digits[] = "0123456789abcdef";
    uint64_t          words[4];
    size_t            pos = 0;

    for (size_t h = 0; h < 2; h++) {
        for (size_t w = 0; w < 2; w++) {
            words[2 * h + w] = n->elements[h].elements[w];
        }
    }
    for (size_t w = 0; w < 4; w++) {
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

static void assert_hex(const char *expected, const uint256_t *n)
{
    char hex[32 * 2 + 1];

    get_hex(n, hex);
    TEST_ASSERT_EQUAL_STRING(expected, hex);
}

void test_read_big_endian(void)
{
    uint8_t   bytes[32];
    uint256_t n;
    char      expected[32 * 2 + 1];

    for (size_t i = 0; i < sizeof(bytes); i++) {
        bytes[i] = (uint8_t) (i + 1);
    }
    readu256BE(bytes, &n);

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
    const uint8_t data[32] = {0x12, 0x34, 0x56, 0x78, 0x9a, 0xbc, 0xde, 0xf0, 0x11, 0x22, 0x33,
                              0x44, 0x55, 0x66, 0x77, 0x88, 0x99, 0xaa, 0xbb, 0xcc, 0xdd, 0xee,
                              0xff, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09};
    uint256_t     n;

    TEST_ASSERT_TRUE(convertUint256BE(data, 1, &n));
    assert_hex("12", &n);
    TEST_ASSERT_TRUE(convertUint256BE(data, 2, &n));
    assert_hex("1234", &n);
    TEST_ASSERT_TRUE(convertUint256BE(data, 3, &n));
    assert_hex("123456", &n);
    TEST_ASSERT_TRUE(convertUint256BE(data, 9, &n));
    assert_hex("123456789abcdef011", &n);
    TEST_ASSERT_TRUE(convertUint256BE(data, 32, &n));
    char full[32 * 2 + 1];
    get_hex(&n, full);
    TEST_ASSERT_EQUAL_CHAR('1', full[0]);
    TEST_ASSERT_EQUAL_UINT(32 * 2, strlen(full));
}

void test_convert_big_endian_errors(void)
{
    const uint8_t data[32 + 1] = {1};
    uint256_t     n;

    memset(&n, 0xAA, sizeof(n));
    TEST_ASSERT_FALSE(convertUint256BE(NULL, 1, &n));
    TEST_ASSERT_FALSE(convertUint256BE(data, 0, &n));
    TEST_ASSERT_FALSE(convertUint256BE(data, 32 + 1, &n));
    TEST_ASSERT_FALSE(convertUint256BE(data, 1, NULL));
    // The target is not written on error.
    for (size_t i = 0; i < sizeof(n); i++) {
        TEST_ASSERT_EQUAL_HEX8(0xAA, ((const uint8_t *) &n)[i]);
    }
}

void test_arithmetic_vectors(void)
{
    for (size_t i = 0; i < ARRAYLEN(vectors); i++) {
        const vector_t *v = &vectors[i];
        uint256_t       a;
        uint256_t       b;
        uint256_t       r;
        uint256_t       r2;

        set_hex(v->a, &a);
        set_hex(v->b, &b);

        add256(&a, &b, &r);
        assert_hex(v->add, &r);
        sub256(&a, &b, &r);
        assert_hex(v->sub, &r);

        if (v->mul != NULL) {
            TEST_ASSERT_TRUE_MESSAGE(mul256(&a, &b, &r), v->a);
            assert_hex(v->mul, &r);
        }
        else {
            memset(&r, 0x5A, sizeof(r));
            TEST_ASSERT_FALSE_MESSAGE(mul256(&a, &b, &r), v->a);
            for (size_t k = 0; k < sizeof(r); k++) {
                TEST_ASSERT_EQUAL_HEX8(0x5A, ((const uint8_t *) &r)[k]);
            }
        }

        if (v->div != NULL) {
            TEST_ASSERT_TRUE(divmod256(&a, &b, &r, &r2));
            assert_hex(v->div, &r);
            assert_hex(v->mod, &r2);
        }
        else {
            TEST_ASSERT_FALSE(divmod256(&a, &b, &r, &r2));
        }

        TEST_ASSERT_EQUAL_UINT32(v->bits, bits256(&a));
        TEST_ASSERT_EQUAL(strcmp(v->a, "0") == 0, zero256(&a));
    }
}

void test_comparisons(void)
{
    for (size_t i = 0; i < ARRAYLEN(vectors); i++) {
        const vector_t *v = &vectors[i];
        uint256_t       a;
        uint256_t       b;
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
        TEST_ASSERT_EQUAL(expected == 0, equal256(&a, &b));
        TEST_ASSERT_EQUAL(expected > 0, gt256(&a, &b));
        TEST_ASSERT_EQUAL(expected >= 0, gte256(&a, &b));
    }
}

void test_divmod_reconstructs_dividend(void)
{
    for (size_t i = 0; i < ARRAYLEN(vectors); i++) {
        const vector_t *v = &vectors[i];
        uint256_t       a;
        uint256_t       b;
        uint256_t       q;
        uint256_t       r;
        uint256_t       back;

        set_hex(v->a, &a);
        set_hex(v->b, &b);
        if (zero256(&b)) {
            continue;
        }
        TEST_ASSERT_TRUE(divmod256(&a, &b, &q, &r));
        TEST_ASSERT_FALSE(gte256(&r, &b));
        TEST_ASSERT_TRUE(mul256(&q, &b, &back));
        add256(&back, &r, &back);
        TEST_ASSERT_TRUE(equal256(&back, &a));
    }
}

void test_divmod_divisor_with_top_bit(void)
{
    // The divisor is above half the range.
    uint256_t a;
    uint256_t b;
    uint256_t q;
    uint256_t r;

    set_hex("ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff", &a);
    set_hex("8000000000000000000000000000000000000000000000000000000000000001", &b);
    TEST_ASSERT_TRUE(divmod256(&a, &b, &q, &r));
    assert_hex("1", &q);
    assert_hex("7ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffe", &r);
}

void test_divmod_by_zero_and_null_outputs(void)
{
    uint256_t a;
    uint256_t zero;
    uint256_t two;
    uint256_t q;
    uint256_t r;

    set_hex("64", &a);
    set_hex("0", &zero);
    set_hex("2", &two);

    memset(&q, 0x77, sizeof(q));
    TEST_ASSERT_FALSE(divmod256(&a, &zero, &q, NULL));
    for (size_t k = 0; k < sizeof(q); k++) {
        TEST_ASSERT_EQUAL_HEX8(0x77, ((const uint8_t *) &q)[k]);
    }

    TEST_ASSERT_TRUE(divmod256(&a, &two, &q, NULL));
    assert_hex("32", &q);
    TEST_ASSERT_TRUE(divmod256(&a, &two, NULL, &r));
    assert_hex("0", &r);
    TEST_ASSERT_TRUE(divmod256(&a, &two, NULL, NULL));
}

void test_operands_may_alias_the_result(void)
{
    for (size_t i = 0; i < ARRAYLEN(vectors); i++) {
        const vector_t *v = &vectors[i];
        uint256_t       a;
        uint256_t       b;

        set_hex(v->a, &a);
        set_hex(v->b, &b);
        add256(&a, &b, &a);
        assert_hex(v->add, &a);

        set_hex(v->a, &a);
        sub256(&a, &b, &b);
        assert_hex(v->sub, &b);

        set_hex(v->a, &a);
        set_hex(v->b, &b);
        if (v->mul != NULL) {
            TEST_ASSERT_TRUE(mul256(&a, &b, &a));
            assert_hex(v->mul, &a);
        }

        set_hex(v->a, &a);
        set_hex(v->b, &b);
        if (v->div != NULL) {
            TEST_ASSERT_TRUE(divmod256(&a, &b, &a, &b));
            assert_hex(v->div, &a);
            assert_hex(v->mod, &b);
        }
    }
}

void test_mul_overflow(void)
{
    uint256_t max;
    uint256_t two;
    uint256_t half;
    uint256_t r;

    set_hex("ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff", &max);
    set_hex("2", &two);
    set_hex("8000000000000000000000000000000000000000000000000000000000000000", &half);

    TEST_ASSERT_FALSE(mul256(&max, &two, &r));
    TEST_ASSERT_FALSE(mul256(&half, &two, &r));
    TEST_ASSERT_TRUE(mul256(&max, &((uint256_t){0}), &r));
    assert_hex("0", &r);
    set_hex("1", &two);
    TEST_ASSERT_TRUE(mul256(&max, &two, &r));
    assert_hex("ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff", &r);
}

void test_shifts(void)
{
    static const uint32_t shifts[]
        = {0, 1, 15, 16, 17, 31, 32, 33, 63, 64, 65, 127, 128, 129, 255, 256, 257, 1000};

    for (size_t i = 0; i < ARRAYLEN(vectors); i++) {
        uint256_t a;

        set_hex(vectors[i].a, &a);
        for (size_t k = 0; k < ARRAYLEN(shifts); k++) {
            uint32_t  s = shifts[k];
            uint256_t power;
            uint256_t shifted;
            uint256_t expected;

            if (s >= 256) {
                shiftl256(&a, s, &shifted);
                TEST_ASSERT_TRUE(zero256(&shifted));
                shiftr256(&a, s, &shifted);
                TEST_ASSERT_TRUE(zero256(&shifted));
                continue;
            }

            // 2^s, built without shifting.
            set_hex("1", &power);
            for (uint32_t n = 0; n < s; n++) {
                add256(&power, &power, &power);
            }

            // a >> s is a / 2^s.
            shiftr256(&a, s, &shifted);
            TEST_ASSERT_TRUE(divmod256(&a, &power, &expected, NULL));
            TEST_ASSERT_TRUE(equal256(&shifted, &expected));

            // a << s is a * 2^s when it fits, and the low bits of the product otherwise.
            shiftl256(&a, s, &shifted);
            if (bits256(&a) + s <= 256) {
                TEST_ASSERT_TRUE(mul256(&a, &power, &expected));
                TEST_ASSERT_TRUE(equal256(&shifted, &expected));
                shiftr256(&shifted, s, &expected);
                TEST_ASSERT_TRUE(equal256(&expected, &a));
            }
            else {
                TEST_ASSERT_TRUE(bits256(&shifted) <= 256);
            }

            // The result may alias the operand.
            uint256_t in_place = a;
            shiftl256(&in_place, s, &in_place);
            TEST_ASSERT_TRUE(equal256(&in_place, &shifted));
            in_place = a;
            shiftr256(&in_place, s, &in_place);
            shiftr256(&a, s, &expected);
            TEST_ASSERT_TRUE(equal256(&in_place, &expected));
        }
    }
}

void test_or_copy_clear(void)
{
    uint256_t a;
    uint256_t b;
    uint256_t r;

    set_hex("f0f0", &a);
    set_hex("0ff0", &b);
    or256(&a, &b, &r);
    assert_hex("fff0", &r);

    copy256(&b, &a);
    assert_hex("f0f0", &b);
    clear256(&b);
    assert_hex("0", &b);
    TEST_ASSERT_TRUE(zero256(&b));
}

void test_tostring_vectors(void)
{
    for (size_t i = 0; i < ARRAYLEN(vectors); i++) {
        const vector_t *v = &vectors[i];
        uint256_t       a;
        char            out[200];

        set_hex(v->a, &a);
        TEST_ASSERT_TRUE(tostring256(&a, 10, out, sizeof(out)));
        TEST_ASSERT_EQUAL_STRING(v->decimal, out);
        TEST_ASSERT_TRUE(tostring256(&a, 16, out, sizeof(out)));
        TEST_ASSERT_EQUAL_STRING(v->a, out);
        TEST_ASSERT_TRUE(tostring256_signed(&a, 10, out, sizeof(out)));
        TEST_ASSERT_EQUAL_STRING(v->signed_decimal, out);
        // Only base 10 prints a sign.
        TEST_ASSERT_TRUE(tostring256_signed(&a, 16, out, sizeof(out)));
        TEST_ASSERT_EQUAL_STRING(v->a, out);
    }
}

void test_tostring_bases(void)
{
    for (size_t i = 0; i < ARRAYLEN(base_vectors); i++) {
        const base_vector_t *v = &base_vectors[i];
        uint256_t            a;
        char                 out[256 + 1];

        set_hex(v->value, &a);
        TEST_ASSERT_TRUE_MESSAGE(tostring256(&a, v->base, out, sizeof(out)), v->expected);
        TEST_ASSERT_EQUAL_STRING(v->expected, out);
    }
}

void test_tostring_buffer_too_small(void)
{
    uint256_t n;
    char      out[16];

    set_hex("3039", &n);  // 12345

    TEST_ASSERT_TRUE(tostring256(&n, 10, out, 6));
    TEST_ASSERT_EQUAL_STRING("12345", out);

    // The terminator does not fit.
    TEST_ASSERT_FALSE(tostring256(&n, 10, out, 5));
    TEST_ASSERT_EQUAL_STRING("...", out);
    TEST_ASSERT_FALSE(tostring256(&n, 10, out, 4));
    TEST_ASSERT_EQUAL_STRING("...", out);

    // Too small to hold the marker.
    TEST_ASSERT_FALSE(tostring256(&n, 10, out, 3));
    TEST_ASSERT_EQUAL_STRING("", out);
    TEST_ASSERT_FALSE(tostring256(&n, 10, out, 1));
    TEST_ASSERT_EQUAL_STRING("", out);

    // Zero prints as a digit.
    set_hex("0", &n);
    TEST_ASSERT_TRUE(tostring256(&n, 10, out, 2));
    TEST_ASSERT_EQUAL_STRING("0", out);
    TEST_ASSERT_FALSE(tostring256(&n, 10, out, 1));
}

void test_tostring_invalid_parameters(void)
{
    uint256_t n;
    char      out[16] = "unchanged";

    set_hex("7b", &n);
    TEST_ASSERT_FALSE(tostring256(&n, 10, out, 0));
    TEST_ASSERT_FALSE(tostring256(&n, 10, NULL, 16));
    TEST_ASSERT_FALSE(tostring256_signed(&n, 10, out, 0));
    TEST_ASSERT_FALSE(tostring256_signed(&n, 10, NULL, 16));
    TEST_ASSERT_EQUAL_STRING("unchanged", out);

    // An unsupported base leaves an empty string.
    TEST_ASSERT_FALSE(tostring256(&n, 1, out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("", out);
    strcpy(out, "unchanged");
    TEST_ASSERT_FALSE(tostring256(&n, 17, out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("", out);
}

void test_tostring_signed(void)
{
    uint256_t n;
    char      out[200];

    set_hex("ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff", &n);
    TEST_ASSERT_TRUE(tostring256_signed(&n, 10, out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("-1", out);

    set_hex("8000000000000000000000000000000000000000000000000000000000000000", &n);
    TEST_ASSERT_TRUE(tostring256_signed(&n, 10, out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING(
        "-57896044618658097711785492504343953926634992332820282019728792003956564819968", out);

    set_hex("7fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff", &n);
    TEST_ASSERT_TRUE(tostring256_signed(&n, 10, out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING(
        "57896044618658097711785492504343953926634992332820282019728792003956564819967", out);

    // A negative value needs room for the sign.
    set_hex("ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff", &n);
    TEST_ASSERT_FALSE(tostring256_signed(&n, 10, out, 1));
    TEST_ASSERT_EQUAL_STRING("", out);
    TEST_ASSERT_TRUE(tostring256_signed(&n, 10, out, 3));
    TEST_ASSERT_EQUAL_STRING("-1", out);
    TEST_ASSERT_FALSE(tostring256_signed(&n, 10, out, 2));
    TEST_ASSERT_EQUAL_STRING("", out);

    // Too small once the sign is written: same output as the unsigned formatting.
    set_hex("ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff9c", &n);
    TEST_ASSERT_FALSE(tostring256_signed(&n, 10, out, 3));
    TEST_ASSERT_EQUAL_STRING("", out);
    set_hex("fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffe7960", &n);
    TEST_ASSERT_FALSE(tostring256_signed(&n, 10, out, 5));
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
