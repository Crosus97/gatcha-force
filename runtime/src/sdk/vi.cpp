// VI (paso 6 del M0, adelantado para el puente GX: docs/RUNTIME-NATIVO.md 17.14).
//
// La imagen la presenta aurora con la copia de la EFB a la XFB (puente GX), no VI. De VI solo
// hace falta lo que el juego ve en la RAM: la estructura sombra de los registros (803D7B68, que
// rellenan VIConfigure, VIFlush, VISetNextFrameBuffer y VISetBlack sin tocar el hardware: se
// quedan traducidas), las variables del área de datos pequeños (r13) y el retrazado vertical,
// que el runtime entrega a 59,94 Hz con el reloj del host (Guest::deliver_retrace).
#include "sdk.hpp"

#include "../guest.hpp"

namespace gatcha::sdk {
namespace {

constexpr uint32_t kShadow = 0x803D7B68u;  // r30 en VIInit (80210C2C/80210C3C), r31 en __VIRetraceHandler

uint32_t sda(Guest& g, int32_t offset) { return g.cpu().gpr[13] + uint32_t(offset); }
int32_t s16(uint32_t v) { return int32_t(int16_t(uint16_t(v))); }

// Registro de control de VI (CC002002) como lo deja el IPL: imagen activada (ENB), entrelazada
// (NIN = 0) y NTSC (FMT = 0). Fuente: VideoInterfaceManager::Preset de Dolphin (VideoInterface.cpp),
// que lo pone así antes de arrancar un juego NTSC; esta ISO es NTSC (GG4E08).
constexpr uint32_t kIplDisplayControl = 0x0001u;

// void VIInit(void) — 80210C20 (1200 bytes). Lo mismo que el original en la RAM, instrucción a
// instrucción, sin el hardware de VI:
// - 80210C74-80210C84: lee el control (CC002002) y, si VI está apagado, llama a __VIInit (80210A20),
//   que lo programa entero. Con el valor del IPL está encendido: no se llama;
// - 80210CB8-80210DDC: escribe los coeficientes del filtro y el ancho (CC00204C-CC002070): se quita;
// - 8021106C-80211098: borra las interrupciones de pantalla 0 y 1 (CC002030, CC002034): se quita.
// El resto, que calcula la posición de la imagen en la estructura sombra, se copia tal cual.
void VIInit(Guest& g) {
  if (g.read32(sda(g, -20480)) != 0)
    return;  // 80210C4C-80210C54: ya iniciado
  g.call(0x801FF5B0u, {g.read32(sda(g, -22712))});  // OSRegisterVersion (cadena de VI)
  g.write32(sda(g, -20480), 1);
  g.write32(sda(g, -20448), 1);
  // 80210C88-80210CB4
  for (int32_t off : {-20476, -20428, -20432, -20412, -20416, -20440, -20424, -20472})
    g.write32(sda(g, off), 0);
  // 80210DE0-80210DF8: desplazamiento horizontal de la imagen guardado en la SRAM (byte 16).
  const uint32_t sram = g.call(0x802051E0u);  // __OSLockSram
  const int32_t disp_h = int32_t(int8_t(g.read8(sram + 16)));
  g.write16(sda(g, -20442), 0);
  g.write16(sda(g, -20444), uint16_t(disp_h));
  g.call(0x802055D4u, {0});  // __OSUnlockSram(FALSE)

  const uint32_t S = kShadow;
  const uint32_t dcr = kIplDisplayControl;  // 80210DFC: lhz r29,0(r28) con r28 = CC002002
  const uint32_t tv_mode = g.read32(0x800000CCu);
  g.write32(S + 276, (dcr >> 2) & 1);  // entrelazado o no (NIN)
  g.write32(S + 280, (dcr >> 8) & 3);  // formato (FMT)
  if (tv_mode == 1 && g.read32(S + 280) == 0)
    g.write32(S + 280, 5);  // 80210E18-80210E38
  uint32_t fmt = g.read32(S + 280);
  if (fmt == 3)
    fmt = 0;
  const uint32_t timing = g.call(0x80210980u, {fmt * 4 + g.read32(S + 276)});  // tabla de tiempos
  g.write32(S + 324, timing);
  g.write16(S + 2, uint16_t(dcr));
  g.write32(sda(g, -20408), timing);
  g.write32(sda(g, -20404), g.read32(S + 280));
  g.write16(S + 244, 640);
  const uint32_t acv = g.read16(timing + 2);  // 80210E90: lhzu r0,2(r4); r4 = timing+2 desde aquí
  g.write16(S + 246, uint16_t((acv << 1) & 0xFFFEu));
  {  // 80210E9C-80210EB0: (720 - ancho) / 2 con signo
    const int32_t d = 720 - int32_t(g.read16(S + 244));
    g.write16(S + 240, uint16_t(d / 2));
  }
  g.write16(S + 242, 0);
  // 80210EB4-80210EEC: posición x = clamp(240 + desplazamiento, 0, 720 - ancho)
  {
    const int32_t limit = 720 - int32_t(g.read16(S + 244));
    const int32_t x = s16(g.read16(S + 240)) + s16(g.read16(sda(g, -20444)));
    g.write16(S + 248, uint16_t(x > limit ? limit : x < 0 ? 0 : x));
  }
  // 80210EF0-80210F08: r11 = 2 si S+272 es 0, si no 1
  const int32_t r11 = g.read32(S + 272) == 0 ? 2 : 1;
  // 80210F0C-80210F30
  const uint32_t y0 = g.read16(S + 242);
  const int32_t r5 = s16(g.read16(sda(g, -20442)));  // desplazamiento vertical
  const int32_t r0 = int32_t(y0 & 1);
  {
    const int32_t r7 = s16(y0) + r5;
    g.write16(S + 250, uint16_t(r7 > r0 ? r7 : r0));
  }
  // 80210F34-80210F88
  const int32_t r12 = ((s16(acv) << 1) & ~1) - r0;
  const uint32_t r28 = g.read16(S + 246);
  int32_t r10 = s16(g.read16(S + 242));
  int32_t r9 = r10 + (s16(r28) + r5);
  r9 = (r9 - r12 > 0) ? r9 - r12 : 0;
  r10 = r10 + r5;
  int32_t r7 = (r10 - r0 < 0) ? r10 - r0 : 0;
  g.write16(S + 252, uint16_t(int32_t(r28) + r7 - r9));
  // 80210F8C-80210FB8
  {
    const int32_t a = s16(g.read16(S + 242)) + r5;
    const int32_t b = (a - r0 < 0) ? a - r0 : 0;
    const int32_t q = b / r11;
    g.write16(S + 254, uint16_t(int32_t(g.read16(S + 264)) - q));
  }
  // 80210FBC-8021100C
  {
    const int32_t y = s16(g.read16(S + 242));
    int32_t r6 = y + (s16(g.read16(S + 246)) + r5);
    r6 = (r6 - r12 > 0) ? r6 - r12 : 0;
    const int32_t a = y + r5;
    int32_t c = (a - r0 < 0) ? a - r0 : 0;
    c = c / r11;
    g.write16(S + 256, uint16_t(int32_t(g.read16(S + 268)) + c - r6 / r11));
  }
  // 80211010-80211064
  g.write16(S + 258, 640);
  g.write16(S + 260, uint16_t((g.read16(timing + 2) << 1) & 0xFFFEu));
  g.write16(S + 262, 0);
  g.write16(S + 264, 0);
  g.write16(S + 266, 640);
  g.write16(S + 268, uint16_t((g.read16(timing + 2) << 1) & 0xFFFEu));
  g.write32(S + 272, 0);
  g.write8(S + 284, 40);
  g.write8(S + 285, 40);
  g.write8(S + 286, 40);
  g.write8(S + 300, 0);
  g.write32(S + 304, 1);
  g.write32(S + 308, 0);
  g.call(0x80205F04u, {sda(g, -20468)});  // OSInitThreadQueue: cola de VIWaitForRetrace
  g.write32(sda(g, -20460), 0);           // callbacks previo y posterior al retrazado
  g.write32(sda(g, -20456), 0);
  g.call(0x80203800u, {24u, 0x80210684u});  // __OSSetInterruptHandler(VI, __VIRetraceHandler)
  g.call(0x80203C04u, {128u});              // __OSUnmaskInterrupts (nativa: no toca PI)
  g.vi_start();
}

// u32 VIGetDTVStatus(void) — 802125B4: con interrupciones desactivadas lee el estado DTV de VI
// (CC00206E) y devuelve el bit 0, cable de componentes conectado (802125C4-802125D8). Aquí 0: sin
// barrido progresivo, como el reloj de VI de 27 MHz (17.14). Dolphin lo pone a 1 por defecto
// (component_plugged = SYSCONF_PROGRESSIVE_SCAN, VideoInterface.cpp:165 y SYSCONFSettings.cpp:17).
void VIGetDTVStatus(Guest& g) {
  const uint32_t level = g.call(0x802037B4u);  // OSDisableInterrupts (802125C4)
  g.call(0x802037DCu, {level});                // OSRestoreInterrupts (802125D4)
  g.cpu().gpr[3] = 0;
}

constexpr Native kNatives[] = {
    {"VIGetDTVStatus", &VIGetDTVStatus},
    {"VIInit", &VIInit},
};

}  // namespace

std::span<const Native> vi_natives() { return kNatives; }

}  // namespace gatcha::sdk
