// Heavy seven by seven lettering of the overlay, in the manner of the status bars of Doom and Quake.
// Each component packs four rows of eight bits, the left-most dot in the top bit; the eighth row is empty.
#ifdef __cplusplus
#pragma once
#include <cstdint>
namespace typeface {
struct Pair { std::uint32_t x, y; };
#define PAIR(a,b) Pair{a,b}
inline constexpr Pair glyphs[] = {
#else
#undef PAIR
#define PAIR(a,b) uvec2(a,b)
const uvec2 heavy[] = uvec2[](
#endif
    PAIR(0x00000000u,0x00000000u), //  
    PAIR(0x30303030u,0x30003000u), // !
    PAIR(0x00000000u,0x00000000u), // "
    PAIR(0x00000000u,0x00000000u), // #
    PAIR(0x00000000u,0x00000000u), // $
    PAIR(0xc6cc1830u,0x60cc8c00u), // %
    PAIR(0x00000000u,0x00000000u), // &
    PAIR(0x30306000u,0x00000000u), // '
    PAIR(0x18306060u,0x60301800u), // (
    PAIR(0x60301818u,0x18306000u), // )
    PAIR(0x00000000u,0x00000000u), // *
    PAIR(0x003030fcu,0x30300000u), // +
    PAIR(0x00000000u,0x00306000u), // ,
    PAIR(0x0000007cu,0x00000000u), // -
    PAIR(0x00000000u,0x00303000u), // .
    PAIR(0x060c1830u,0x60c0c000u), // /
    PAIR(0x7cced6d6u,0xe6c67c00u), // 0
    PAIR(0x30703030u,0x3030fc00u), // 1
    PAIR(0x7cc6063cu,0x60c0fe00u), // 2
    PAIR(0x7cc6063cu,0x06c67c00u), // 3
    PAIR(0x1c3c6cccu,0xfe0c0c00u), // 4
    PAIR(0xfec0fc06u,0x06c67c00u), // 5
    PAIR(0x7cc0fcc6u,0xc6c67c00u), // 6
    PAIR(0xfe060c18u,0x30303000u), // 7
    PAIR(0x7cc6c67cu,0xc6c67c00u), // 8
    PAIR(0x7cc6c67eu,0x06067c00u), // 9
    PAIR(0x00303000u,0x30300000u), // :
    PAIR(0x00000000u,0x00000000u), // ;
    PAIR(0x0c183060u,0x30180c00u), // <
    PAIR(0x00007c00u,0x7c000000u), // =
    PAIR(0x6030180cu,0x18306000u), // >
    PAIR(0x7cc6061cu,0x30003000u), // ?
    PAIR(0x00000000u,0x00000000u), // @
    PAIR(0x387cc6c6u,0xfec6c600u), // A
    PAIR(0xfcc6c6fcu,0xc6c6fc00u), // B
    PAIR(0x7cc6c0c0u,0xc0c67c00u), // C
    PAIR(0xf8ccc6c6u,0xc6ccf800u), // D
    PAIR(0xfec0c0f8u,0xc0c0fe00u), // E
    PAIR(0xfec0c0f8u,0xc0c0c000u), // F
    PAIR(0x7cc6c0deu,0xc6c67c00u), // G
    PAIR(0xc6c6c6feu,0xc6c6c600u), // H
    PAIR(0x78303030u,0x30307800u), // I
    PAIR(0x1e0c0c0cu,0xcccc7800u), // J
    PAIR(0xc6ccd8f0u,0xd8ccc600u), // K
    PAIR(0xc0c0c0c0u,0xc0c0fe00u), // L
    PAIR(0xc6eefed6u,0xc6c6c600u), // M
    PAIR(0xc6e6f6deu,0xcec6c600u), // N
    PAIR(0x7cc6c6c6u,0xc6c67c00u), // O
    PAIR(0xfcc6c6fcu,0xc0c0c000u), // P
    PAIR(0x7cc6c6c6u,0xd6cc7600u), // Q
    PAIR(0xfcc6c6fcu,0xd8ccc600u), // R
    PAIR(0x7cc6c07cu,0x06c67c00u), // S
    PAIR(0xfc303030u,0x30303000u), // T
    PAIR(0xc6c6c6c6u,0xc6c67c00u), // U
    PAIR(0xc6c6c6c6u,0x6c381000u), // V
    PAIR(0xc6c6c6d6u,0xfeeec600u), // W
    PAIR(0xc66c3838u,0x386cc600u), // X
    PAIR(0xcccc7830u,0x30303000u), // Y
    PAIR(0xfe0c1830u,0x60c0fe00u), // Z
    PAIR(0x6c007cc6u,0xc6c67c00u), // Ö
    PAIR(0x387cc6c6u,0xfec6c600u), // U+0410
    PAIR(0xfec0c0fcu,0xc6c6fc00u), // U+0411
    PAIR(0xfcc6c6fcu,0xc6c6fc00u), // U+0412
    PAIR(0xfec0c0c0u,0xc0c0c000u), // U+0413
    PAIR(0x3c6c6c6cu,0x6cfec600u), // U+0414
    PAIR(0xfec0c0f8u,0xc0c0fe00u), // U+0415
    PAIR(0xd6d67c38u,0x7cd6d600u), // U+0416
    PAIR(0x7cc6063cu,0x06c67c00u), // U+0417
    PAIR(0xc6c6cedeu,0xf6e6c600u), // U+0418
    PAIR(0x6c38c6ceu,0xdef6c600u), // U+0419
    PAIR(0xc6ccd8f0u,0xd8ccc600u), // U+041A
    PAIR(0x3e666666u,0x66e6c600u), // U+041B
    PAIR(0xc6eefed6u,0xc6c6c600u), // U+041C
    PAIR(0xc6c6c6feu,0xc6c6c600u), // U+041D
    PAIR(0x7cc6c6c6u,0xc6c67c00u), // U+041E
    PAIR(0xfec6c6c6u,0xc6c6c600u), // U+041F
    PAIR(0xfcc6c6fcu,0xc0c0c000u), // U+0420
    PAIR(0x7cc6c0c0u,0xc0c67c00u), // U+0421
    PAIR(0xfc303030u,0x30303000u), // U+0422
    PAIR(0xc6c6c67eu,0x06c67c00u), // U+0423
    PAIR(0x107cd6d6u,0xd67c1000u), // U+0424
    PAIR(0xc66c3838u,0x6cc6c600u), // U+0425
    PAIR(0xccccccccu,0xccfe0600u), // U+0426
    PAIR(0xc6c6c67eu,0x06060600u), // U+0427
    PAIR(0xd6d6d6d6u,0xd6d6fe00u), // U+0428
    PAIR(0xd4d4d4d4u,0xd4fe0600u), // U+0429
    PAIR(0xe060607cu,0x66667c00u), // U+042A
    PAIR(0xc2c2c2f2u,0xdadaf200u), // U+042B
    PAIR(0xc0c0c0fcu,0xc6c6fc00u), // U+042C
    PAIR(0x7cc6063eu,0x06c67c00u), // U+042D
    PAIR(0xdc9292f2u,0x9292dc00u), // U+042E
    PAIR(0x7ec6c67eu,0x3666c600u), // U+042F
    PAIR(0x6c00fec0u,0xf8c0fe00u), // U+0401
    PAIR(0x6c007cc6u,0xfec6c600u), // Ä
    PAIR(0x6c00c6c6u,0xc6c67c00u), // Ü
    PAIR(0x60307cc6u,0xfec6c600u), // À
    PAIR(0x0c187cc6u,0xfec6c600u), // Á
    PAIR(0x386c7cc6u,0xfec6c600u), // Â
    PAIR(0x3e6cd8feu,0xd8d8de00u), // Æ
    PAIR(0x7cc6c0c0u,0x7c183000u), // Ç
    PAIR(0x6030fec0u,0xf8c0fe00u), // È
    PAIR(0x0c18fec0u,0xf8c0fe00u), // É
    PAIR(0x386cfec0u,0xf8c0fe00u), // Ê
    PAIR(0x6c00fec0u,0xf8c0fe00u), // Ë
    PAIR(0x60307830u,0x30307800u), // Ì
    PAIR(0x0c187830u,0x30307800u), // Í
    PAIR(0x386c7830u,0x30307800u), // Î
    PAIR(0x6c007830u,0x30307800u), // Ï
    PAIR(0x72dcc6e6u,0xf6dec600u), // Ñ
    PAIR(0x60307cc6u,0xc6c67c00u), // Ò
    PAIR(0x0c187cc6u,0xc6c67c00u), // Ó
    PAIR(0x386c7cc6u,0xc6c67c00u), // Ô
    PAIR(0x7ed0d0deu,0xd0d07e00u), // Œ
    PAIR(0x6030c6c6u,0xc6c67c00u), // Ù
    PAIR(0x0c18c6c6u,0xc6c67c00u), // Ú
    PAIR(0x386cc6c6u,0xc6c67c00u), // Û
    PAIR(0x6c00cc78u,0x30303000u), // Ÿ
    PAIR(0x7cc6c6feu,0xc60c0e00u), // Ą
    PAIR(0x0c187cc6u,0xc0c67c00u), // Ć
    PAIR(0xfec0f8c0u,0xfe181c00u), // Ę
    PAIR(0xc0c0d8f0u,0xe0c0fe00u), // Ł
    PAIR(0x0c18c6e6u,0xf6dec600u), // Ń
    PAIR(0x0c187ec0u,0x7c06fc00u), // Ś
    PAIR(0x0c18fe0cu,0x3060fe00u), // Ź
    PAIR(0x3000fe0cu,0x3060fe00u), // Ż
    PAIR(0x7cc6c0f8u,0xc0c67c00u), // Є
    PAIR(0x78303030u,0x30307800u), // І
    PAIR(0x6c007830u,0x30307800u), // Ї
    PAIR(0x06fec0c0u,0xc0c0c000u)  // Ґ
#ifdef __cplusplus
};
}
#else
);
#endif
#undef PAIR
