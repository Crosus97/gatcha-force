// Texturas C8 que se amplían con --escalado-textos (docs/ANALISIS.md, «Textos»): rótulos en color e iconos de
// botones. El resto de las C8 son dibujos (borgs, personajes, escenarios) y se quedan como están.
// Son las huellas (mitad baja de XXH3-128) de sus bytes en afs_data.afs, no datos del juego.
#pragma once

#include <cstdint>

namespace gatcha {

inline constexpr uint64_t kTextTexturesC8[] = {
    0xd4e8b3d82529caf4,  // 448x264, entrada 2498: LOAD BOX DATA, SELECT A TEAM…
    0x0061901518eae0f4,  // 448x256, entrada 2499: SELECT DIFFICULTY…
    0xd1dc2f127d0e8af7,  // 288x160, entrada 2498: ENTER PLAYER NAME…
    0xd9377f2e641f7ec7,  // 256x256, entrada 2711: WIN, LOSE y premios
    0x4fb2f72b76b11009,  // 232x128, entrada 2506: BATTLE RESULTS
    0xd4607235c7435c4d,  // 448x128, entrada 2722: CONGRATULATIONS!!
    0xc9697025cf77d37c,  // 448x128, entrada 2725: GAME OVER
    0x9aa579b61f4344ae,  // 352x64, entrada 2503: SELECT YOUR ALLY'S GF COMMANDER
    0xeb42c811ef9b1751,  // 192x48, entrada 2729: ENTER NAME
    0x1e12bf5539f8c0f7,  // 64x24, entrada 2500: NEW
    0xf34fb34fab5275f7,  // 64x24, entrada 2502: GET
    0xad54e1a4937c6db6,  // 160x64, entrada 2500: gemas con letra
    0xcc93c5c89a95c5b7,  // 240x48, entrada 2501: estrellas con letra
    0x17f51b1a66beb8ef,  // 128x128, entrada 2498: botones
    0xf9c1db52d4896054,  // 128x128, entrada 2500: botones
    0x20ad6677204d1ec5,  // 128x128, entrada 2503: botones
    0x2ac6b818456a34d8,  // 128x128, entrada 2711: botones y cifras
    0xf77f4a75f1323859,  // 128x128, entrada 2729: botones
    0xa39d714404725bf5,  // 128x80, entrada 2501: botones
    0xf37318fdc103f422,  // 72x40, entrada 2722: botones
    0xef5bccb68e531159,  // 64x32, entrada 2500: cruceta
};

}  // namespace gatcha
