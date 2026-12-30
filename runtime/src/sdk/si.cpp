// SI sin hardware (paso 3 del M0): los mandos los da PADRead nativa (pad.cpp). De SI solo quedan el tipo de
// cada canal y la orden de vibración.
// Los registros de SI no se tocan; se mantiene en RAM lo que el resto del SDK lee.
#include "sdk.hpp"

#include "../guest.hpp"

#include <string>

namespace gatcha::sdk {
namespace {

constexpr uint32_t kSiShadow = 0x803A4CFCu;  // +4: copia del registro de sondeo (SISetXY, 8020A11C)
constexpr uint32_t kSiType = 0x803A4D10u;    // tipo por canal (SIGetType, 8020A8B0-8020A8BC)
constexpr uint32_t kSiStandardPad = 0x09000000u;  // SI_GC_STANDARD: mando de GameCube con motor
constexpr uint32_t kSiNoResponse = 0x08u;    // tipo guardado cuando nadie contesta (8020A908)

// u32 SISetXY(u32 x, u32 y) — 8020A0FC. Solo la copia en RAM; sin escribir CC006430 (8020A148).
uint32_t set_xy(Guest& g, uint32_t x, uint32_t y) {
  uint32_t v = (g.read32(kSiShadow + 4u) & 0xFC0000FFu) | (x << 16) | (y << 8);
  g.write32(kSiShadow + 4u, v);
  return v;
}

void SISetXY(Guest& g) {
  auto& c = g.cpu();
  c.gpr[3] = set_xy(g, c.gpr[3], c.gpr[4]);
}

// SISetSamplingRate(rate) — 8020AD08, como la hace el original en la RAM: frecuencia (como mucho
// 11) en r13-20696 (8020AD24-8020AD3C) y SISetXY con la entrada de la tabla del formato de TV
// (8020AD44-8020AD90: NTSC, MPAL y EURGB60 803A4DD0; PAL +48) multiplicada por 2 si el reloj de VI
// es de 54 MHz (8020AD94-8020ADAC, CC00206C). El reloj es de 27 MHz (sin barrido progresivo, como
// el registro de control de VI que deja el IPL: vi.cpp): por 1, sin leer CC00206C.
void set_sampling_rate(Guest& g, uint32_t rate) {
  auto& c = g.cpu();
  if (rate > 11)
    rate = 11;
  g.write32(c.gpr[13] - 20696u, rate);
  const uint32_t tv = g.call(0x8021254Cu);  // VIGetTvFormat
  uint32_t table = 0x803A4DD0u;
  if (tv == 1) {
    table += 48;
  } else if (tv != 0 && tv != 2 && tv != 5) {
    g.stop("SISetSamplingRate: formato de TV desconocido " + std::to_string(tv));
  }
  set_xy(g, g.read16(table + rate * 4), g.read8(table + rate * 4 + 2));
}

// void SIRefreshSamplingRate(void) — 8020ADEC: SISetSamplingRate con la frecuencia guardada.
void SIRefreshSamplingRate(Guest& g) { set_sampling_rate(g, g.read32(g.cpu().gpr[13] - 20696u)); }

// u32 SIGetType(s32 chan) — 8020A898. Sin mando, el tipo que acaba guardando es "sin respuesta".
// Con mando, el normal: PADControlMotor comprueba que no lleve el bit 0x20000000, sin motor (80213B88-80213B90).
void SIGetType(Guest& g) {
  auto& c = g.cpu();
  const uint32_t chan = c.gpr[3] & 3u;
  const uint32_t type = (g.pads_connected >> chan & 1u) != 0 ? kSiStandardPad : kSiNoResponse;
  g.write32(kSiType + chan * 4u, type);
  c.gpr[3] = type;
}

// void SISetCommand(s32 chan, u32 command) — 8020A0D8: escribía la orden en CC006400 + 12*chan. La única que
// importa es la de PADControlMotor (80213BAC-80213BC0): 0x40 en el byte alto y PAD_MOTOR_* en los dos bits bajos.
void SISetCommand(Guest& g) {
  const auto& c = g.cpu();
  if ((c.gpr[4] >> 16 & 0xFFu) == 0x40u)
    g.motors[c.gpr[3] & 3u].store(uint8_t(c.gpr[4] & 3u), std::memory_order_relaxed);
}

// void SITransferCommands(void) — 8020A0EC: solo tocaba CC006438.
void SITransferCommands(Guest&) {}

// void SIInit(void) — 80209D9C.
void SIInit(Guest& g) {
  auto& c = g.cpu();
  // 80209DB4-80209DB8: OSRegisterVersion con la cadena de versión de SI.
  g.call(0x801FF5B0u, {g.read32(c.gpr[13] - 22792u)});
  // 80209DBC-80209DE0: canales de la tabla 803D7770 a -1 y copia del sondeo a 0.
  for (uint32_t chan = 0; chan < 4; ++chan)
    g.write32(0x803D7770u + chan * 32u, 0xFFFFFFFFu);
  g.write32(kSiShadow + 4u, 0);
  // 80209DE4: SISetSamplingRate(0) (8020AD08), como set_sampling_rate.
  set_sampling_rate(g, 0);
  // 80209DE8-80209E04: espera y escritura en CC006434 (hardware: quitado).
  // 80209E08-80209E10: __OSSetInterruptHandler(20, 80209800).
  g.call(0x80203800u, {20u, 0x80209800u});
  // 80209E14-80209E18: __OSUnmaskInterrupts(0x800).
  g.call(0x80203C04u, {0x800u});
  // 80209E1C-80209E38: SIGetType de los cuatro canales.
  for (uint32_t chan = 0; chan < 4; ++chan) {
    c.gpr[3] = chan;
    SIGetType(g);
  }
}

constexpr Native kNatives[] = {
    {"SIInit", &SIInit},
    {"SISetCommand", &SISetCommand},
    {"SITransferCommands", &SITransferCommands},
    {"SISetXY", &SISetXY},
    {"SIGetType", &SIGetType},
    {"SIRefreshSamplingRate", &SIRefreshSamplingRate},
};

}  // namespace

std::span<const Native> si_natives() { return kNatives; }

}  // namespace gatcha::sdk
