// Tarjeta de memoria (docs/RUNTIME-NATIVO.md, 17.26). Solo la frontera con el hardware: sondeo, montaje,
// desmontaje, lectura de un segmento, escritura de una página y borrado de un sector. El directorio, la
// FAT, los permisos, el reparto de bloques y las comprobaciones siguen siendo el SDK traducido, que
// trabaja sobre la imagen de MemoryCard.
//
// Cada orden termina en el siguiente punto seguro (Guest::card_event) llamando a su callback(canal,
// resultado), como el fin del DMA o la interrupción de EXI.
#include "sdk.hpp"

#include "../guest.hpp"

#include <algorithm>
#include <cstdio>

namespace gatcha::sdk {
namespace {

// Bloque de control de cada ranura: 803F50E0 + canal × 272 (CARDGetResultCode, 8021E1B0-8021E1C0).
// Campos según CARDControl (card.h de aurora) y los usos de abajo.
constexpr uint32_t kAttached = 0, kResult = 4, kSize = 8, kSectorSize = 12, kBlocks = 16, kLatency = 20,
                   kMountStep = 36, kWorkArea = 128, kCurrentDir = 132, kCurrentFat = 136, kAddr = 176, kBuffer = 180,
                   kExtCallback = 196, kExiCallback = 204, kApiCallback = 208, kUnlockCallback = 220, kId = 264,
                   kDiskId = 268;
constexpr uint32_t kBusy = uint32_t(-1), kNoCard = uint32_t(-3), kFatal = uint32_t(-128);
constexpr uint32_t kDefaultApiCallback = 0x8021D150u;  // lis -32734, addi -11952 (802216E8-802216EC)
constexpr uint32_t kMountCallback = 0x802214E4u;

uint32_t control(uint32_t chan) { return Guest::card_control(chan); }
bool has_card(Guest& g, uint32_t chan) { return chan == 0 && g.card().present(); }

// s32 CARDProbeEx(s32 chan, s32* memSize, s32* sectorSize) — 80220F58. Canal fuera de rango: -128;
// bit 7 de 800030E3 (80220F88-80220F9C) o sin tarjeta: -3; montándose (mountStep < 1): -1
// (80220FE0-80220FF8); si no, tamaño en Mbit y tamaño de sector.
void CARDProbeEx(Guest& g) {
  auto& c = g.cpu();
  const uint32_t chan = c.gpr[3], mem = c.gpr[4], sector = c.gpr[5];
  if (chan >= 2) {
    c.gpr[3] = kFatal;
    return;
  }
  if ((g.read8(0x800030E3u) & 0x80) || !has_card(g, chan)) {
    c.gpr[3] = kNoCard;
    return;
  }
  if (g.read32(control(chan) + kAttached) != 0 && int32_t(g.read32(control(chan) + kMountStep)) < 1) {
    c.gpr[3] = kBusy;
    return;
  }
  if (mem)
    g.write32(mem, MemoryCard::kSizeMbit);
  if (sector)
    g.write32(sector, MemoryCard::kSectorSize);
  c.gpr[3] = 0;
}

// s32 CARDMountAsync(s32 chan, void* workArea, CARDCallback detach, CARDCallback attach) — 8022161C.
// Mismas comprobaciones y campos (80221650-80221768). DoMount (802210D4) lee el identificador, desbloquea
// la tarjeta con el DSP y pide los cinco bloques del sistema uno a uno; aquí se rellenan los campos que
// deja y los cinco bloques se copian de una vez. Queda el último paso (mountStep 6):
// __CARDMountCallback traducida, con resultado 0, pasa a 7, comprueba la tarjeta con __CARDVerify y
// termina (80221548-80221578).
void CARDMountAsync(Guest& g) {
  auto& c = g.cpu();
  const uint32_t chan = c.gpr[3], work = c.gpr[4], detach = c.gpr[5], attach = c.gpr[6];
  if (chan >= 2) {
    c.gpr[3] = kFatal;
    return;
  }
  if (g.read8(0x800030E3u) & 0x80) {
    c.gpr[3] = kNoCard;
    return;
  }
  const uint32_t card = control(chan);
  if (g.read32(card + kResult) == kBusy) {
    c.gpr[3] = kBusy;
    return;
  }
  g.write32(card + kWorkArea, work);
  g.write32(card + kExtCallback, detach);
  g.write32(card + kApiCallback, attach ? attach : kDefaultApiCallback);
  g.write32(card + kExiCallback, 0);
  if (!has_card(g, chan)) {
    g.write32(card + kResult, kNoCard);
    c.gpr[3] = kNoCard;
    return;
  }
  g.write32(card + kResult, kBusy);
  g.write32(card + kAttached, 1);
  g.write32(card + kCurrentDir, 0);
  g.write32(card + kCurrentFat, 0);
  g.write32(card + kUnlockCallback, 0);
  // DoMount, 80221158-802211C0: identificador, tamaño, sector, bloques y latencia.
  g.write32(card + kId, MemoryCard::kSizeMbit);
  g.write16(card + kSize, uint16_t(MemoryCard::kSizeMbit));
  g.write32(card + kSectorSize, MemoryCard::kSectorSize);
  g.write16(card + kBlocks, uint16_t(MemoryCard::kBlocks));
  g.write32(card + kLatency, 4);
  // El número de serie depende del identificador guardado en la SRAM (__OSLockSramEx, 8020523C, y
  // __OSUnlockSramEx, 802055F8): 12 bytes por canal.
  std::array<uint8_t, 12> flash{};
  const uint32_t sram = g.call(0x8020523Cu);
  for (uint32_t i = 0; i < flash.size(); ++i)
    flash[i] = g.read8(sram + chan * 12u + i);
  g.call(0x802055F8u, {0});
  g.card().write_id(flash, g.read16(c.gpr[13] + uint32_t(-19912)));  // codificación: __CARDGetFontEncode
  constexpr uint32_t kSystem = MemoryCard::kSystemBlocks * MemoryCard::kSectorSize;
  uint8_t* dst = g.ptr(work, kSystem);
  if (!dst)
    g.stop("CARDMountAsync: zona de trabajo fuera de la memoria");
  g.card().read(0, {dst, kSystem});
  g.write32(card + kMountStep, 6);
  g.card_event(kMountCallback, chan);
  c.gpr[3] = 0;
}

// void DoUnmount(s32 chan, s32 result) — 802217BC: con la ranura en uso, la suelta con ese resultado.
void DoUnmount(Guest& g) {
  const uint32_t card = control(g.cpu().gpr[3]), result = g.cpu().gpr[4];
  if (g.read32(card + kAttached) == 0)
    return;
  g.write32(card + kAttached, 0);
  g.write32(card + kResult, result);
  g.write32(card + kMountStep, 0);
}

// s32 CARDUnmount(s32 chan) — 80221858: __CARDGetControlBlock (8021E07C) y, si está libre, la suelta
// con resultado -3 (802218C8-802218D8). Se quita lo que toca EXI y la alarma, que aquí no se usa.
void CARDUnmount(Guest& g) {
  auto& c = g.cpu();
  const uint32_t chan = c.gpr[3];
  const uint32_t card = control(chan < 2 ? chan : 0);
  if (chan >= 2 || g.read32(card + kDiskId) == 0) {
    c.gpr[3] = kFatal;
  } else if (g.read32(card + kAttached) == 0) {
    c.gpr[3] = kNoCard;
  } else if (g.read32(card + kResult) == kBusy) {
    c.gpr[3] = kBusy;
  } else {
    g.write32(card + kApiCallback, 0);
    g.write32(card + kAttached, 0);
    g.write32(card + kResult, kNoCard);
    g.write32(card + kMountStep, 0);
    c.gpr[3] = 0;
  }
}

void out_of_card(Guest& g, const char* what, uint32_t addr) {
  char text[96];
  std::snprintf(text, sizeof text, "%s fuera de la tarjeta o de la memoria: %08X", what, addr);
  g.stop(text);
}

// s32 __CARDReadSegment(s32 chan, CARDCallback) — 8021DC60: 512 bytes de addr (0xB0) a buffer (0xB4). Los
// avanza BlockReadCallback (8021F684-8021F6B0). Sin tarjeta: -3, como __CARDStart.
void CARDReadSegment(Guest& g) {
  auto& c = g.cpu();
  const uint32_t chan = c.gpr[3], callback = c.gpr[4], card = control(chan);
  if (g.read32(card + kAttached) == 0) {
    c.gpr[3] = kNoCard;
    return;
  }
  const uint32_t addr = g.read32(card + kAddr);
  uint8_t* dst = g.ptr(g.read32(card + kBuffer), MemoryCard::kSegmentSize);
  if (!dst || !g.card().read(addr, {dst, MemoryCard::kSegmentSize}))
    out_of_card(g, "__CARDReadSegment", addr);
  g.card_event(callback, chan);
  c.gpr[3] = 0;
}

// s32 __CARDWritePage(s32 chan, CARDCallback) — 8021DD94: 128 bytes de buffer a addr.
void CARDWritePage(Guest& g) {
  auto& c = g.cpu();
  const uint32_t chan = c.gpr[3], callback = c.gpr[4], card = control(chan);
  if (g.read32(card + kAttached) == 0) {
    c.gpr[3] = kNoCard;
    return;
  }
  const uint32_t addr = g.read32(card + kAddr);
  const uint8_t* src = g.ptr(g.read32(card + kBuffer), MemoryCard::kPageSize);
  if (!src || !g.card().write(addr, {src, MemoryCard::kPageSize}))
    out_of_card(g, "__CARDWritePage", addr);
  g.card_event(callback, chan);
  c.gpr[3] = 0;
}

// s32 __CARDEraseSector(s32 chan, u32 addr, CARDCallback) — 8021DEB0.
void CARDEraseSector(Guest& g) {
  auto& c = g.cpu();
  const uint32_t chan = c.gpr[3], addr = c.gpr[4], callback = c.gpr[5];
  if (g.read32(control(chan) + kAttached) == 0) {
    c.gpr[3] = kNoCard;
    return;
  }
  if (!g.card().erase_sector(addr))
    out_of_card(g, "__CARDEraseSector", addr);
  g.card_event(callback, chan);
  c.gpr[3] = 0;
}

constexpr Native kNatives[] = {
    {"CARDProbeEx", &CARDProbeEx},         {"CARDMountAsync", &CARDMountAsync},
    {"DoUnmount", &DoUnmount},             {"CARDUnmount", &CARDUnmount},
    {"__CARDReadSegment", &CARDReadSegment}, {"__CARDWritePage", &CARDWritePage},
    {"__CARDEraseSector", &CARDEraseSector},
};

}  // namespace

std::span<const Native> card_natives() { return kNatives; }

}  // namespace gatcha::sdk
