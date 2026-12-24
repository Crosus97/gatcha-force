// EXI "sin dispositivos" (paso 3 del M0): ni tarjetas de memoria, ni adaptadores, ni depurador.
// La SRAM y el reloj (canal 0, dispositivo 1) no pasan por aquí: __OSInitSram y compañía se
// sustituyen en os.cpp.
#include "sdk.hpp"

#include "../guest.hpp"

#include <cstdio>
#include <cstring>

namespace gatcha::sdk {
namespace {

// Bloques de control de los canales (Ecb): 803D76B0 + canal × 64 (EXIGetID, 80208B40-80208B4C).
uint32_t ecb(uint32_t chan) { return 0x803D76B0u + chan * 64u; }

// Lo que hace la sonda interna __EXIProbe (80207CE4) cuando el registro de estado del canal no
// tiene el bit EXT (no hay nada conectado), con o sin dispositivo enganchado (80207DEC-80207E04 y
// 80207E1C-80207E34): olvida el ID y el instante en que apareció. En el canal 2 no mira nada y
// devuelve 1 (80207D08-80207D14).
uint32_t probe_nothing(Guest& g, uint32_t chan) {
  if (chan == 2)
    return 1;
  g.write32(ecb(chan) + 32u, 0);
  g.write32(0x800030C0u + chan * 4u, 0);
  return 0;
}

// BOOL EXIProbe(s32 chan) — 80207E58. Si la sonda da 1 y no hay ID, lo pide con EXIGetID, que
// aquí siempre falla: 0.
void EXIProbe(Guest& g) {
  probe_nothing(g, g.cpu().gpr[3]);
  g.cpu().gpr[3] = 0;
}

// s32 EXIProbeEx(s32 chan) — 80207ED8. Sin dispositivo: 0 si [800030C0 + canal × 4] es distinto
// de 0 (80207F50-80207F68) y -1 si no. La sonda acaba de ponerlo a 0: -1.
void EXIProbeEx(Guest& g) {
  const uint32_t chan = g.cpu().gpr[3];
  probe_nothing(g, chan);
  g.cpu().gpr[3] = (chan < 2 && g.read32(0x800030C0u + chan * 4u) != 0) ? 0u : 0xFFFFFFFFu;
}

// BOOL EXIAttach(s32 chan, EXICallback) — 80207F8C. Sin ID en el bloque (80207FE8-80207FFC): 0.
void EXIAttach(Guest& g) {
  probe_nothing(g, g.cpu().gpr[3]);
  g.cpu().gpr[3] = 0;
}

// s32 EXIGetID(s32 chan, u32 dev, u32* id) — 80208B24. Atajo del canal 0, dispositivo 2 con un ID
// ya guardado en r13-20736 (80208B50-80208B70). Si no, el original sondea y, sin dispositivo,
// devuelve 0 sin escribir *id (80208B94); para el resto pregunta por el bus, que aquí está vacío: 0.
void EXIGetID(Guest& g) {
  auto& c = g.cpu();
  const uint32_t chan = c.gpr[3], dev = c.gpr[4], id_ptr = c.gpr[5];
  if (chan == 0 && dev == 2) {
    const uint32_t cached = g.read32(c.gpr[13] - 20736u);
    if (cached != 0) {
      g.write32(id_ptr, cached);
      c.gpr[3] = 1;
      return;
    }
  }
  if (chan < 2 && dev == 0)
    probe_nothing(g, chan);
  c.gpr[3] = 0;
}

// void EXIInit(void) — 80208740.
void EXIInit(Guest& g) {
  auto& c = g.cpu();
  // 8020875C-80208790: espera a que los tres canales estén libres (hardware: quitado).
  // 80208794-8020879C: __OSMaskInterrupts(0x007F8000), las interrupciones de EXI.
  c.gpr[3] = 0x007F8000u;
  g.call(0x80203B7Cu, {0x007F8000u});
  // 802087A0-802087B8: registros de los canales a cero y canal 0 a 0x2000 (hardware: quitado).
  // 802087BC-80208830: __OSSetInterruptHandler (80203800) para las interrupciones 9 a 16:
  // EXI 80208390, TC 80208458 y EXT 80208670 de los canales 0, 1 y 2 (y 0 y 1 otra vez).
  constexpr uint32_t kSetInterruptHandler = 0x80203800u;
  constexpr uint32_t kExi = 0x80208390u, kTc = 0x80208458u, kExt = 0x80208670u;
  const uint32_t handlers[] = {kExi, kTc, kExt, kExi, kTc, kExt, kExi, kTc};
  for (uint32_t i = 0; i < 8; ++i)
    g.call(kSetInterruptHandler, {9u + i, handlers[i]});
  // 80208834-80208840: EXIGetID(0, 2, r13-20736).
  c.gpr[3] = 0;
  c.gpr[4] = 2;
  c.gpr[5] = c.gpr[13] - 20736u;
  EXIGetID(g);
  // 80208844-8020887C: con r13-20912 distinto de 0, olvida los instantes, los ID de los canales 0
  // y 1, y los sondea.
  if (g.read32(c.gpr[13] - 20912u) != 0) {
    g.write32(0x800030C4u, 0);
    g.write32(0x800030C0u, 0);
    g.write32(ecb(1) + 32u, 0);
    g.write32(ecb(0) + 32u, 0);
    probe_nothing(g, 0);
    probe_nothing(g, 1);
  } else {
    // 80208880-802088E8: EXIGetID de las ranuras 0 y 1; sin dispositivo, nada más.
    for (uint32_t chan = 0; chan < 2; ++chan) {
      c.gpr[3] = chan;
      c.gpr[4] = 0;
      c.gpr[5] = c.gpr[1] + 8u;
      EXIGetID(g);
    }
  }
  // 802088EC-802088F0: OSRegisterVersion (801FF5B0) con la cadena de versión de EXI.
  g.call(0x801FF5B0u, {g.read32(c.gpr[13] - 22800u)});
}

// BOOL __OSReadROM(void* buf, s32 length, s32 offset) — 8020562C. Lee la ROM del IPL por EXI
// (canal 0, dispositivo 1): DCInvalidateRange del búfer, EXILock y EXISelect, EXIImm con la orden
// offset << 6, EXIDma de length bytes a buf, EXIDeselect y EXIUnlock; TRUE si todo fue bien
// (8020562C-8020574C). Aquí la ROM es solo la fuente ANSI generada (Guest::rom_font_ansi): cualquier
// otra zona para el runtime.
void OSReadROM(Guest& g) {
  const uint32_t buf = g.cpu().gpr[3], length = g.cpu().gpr[4], offset = g.cpu().gpr[5];
  const auto& font = g.rom_font_ansi();
  if (offset < Guest::kRomFontAnsi || length > Guest::kRomFontAnsiSize ||
      offset - Guest::kRomFontAnsi > Guest::kRomFontAnsiSize - length) {
    char text[128];
    std::snprintf(text, sizeof text, "__OSReadROM fuera de la fuente ANSI: %08X, %u bytes (no hay IPL)", offset,
                  length);
    g.stop(text);
  }
  std::memcpy(g.ptr(buf, length), font.data() + (offset - Guest::kRomFontAnsi), length);
  g.cpu().gpr[3] = 1;
}

constexpr Native kNatives[] = {
    {"__OSReadROM", &OSReadROM},
    {"EXIProbe", &EXIProbe}, {"EXIProbeEx", &EXIProbeEx}, {"EXIAttach", &EXIAttach},
    {"EXIGetID", &EXIGetID}, {"EXIInit", &EXIInit},
};

}  // namespace

std::span<const Native> exi_natives() { return kNatives; }

}  // namespace gatcha::sdk
