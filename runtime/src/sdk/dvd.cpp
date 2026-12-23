// Disco (paso 5 del M0, docs/RUNTIME-NATIVO.md 17.11): las lecturas van a nod en vez de a la
// interfaz DI. Lo que el SDK hace en software (FST, DVDOpen, DVDConvertPathToEntrynum,
// DVDClose, DVDGetCommandBlockStatus, DVDReadPrio…) sigue traducido; se sustituyen las funciones
// que hablan con DI o con su cola de órdenes.
//
// Una lectura se queda en curso (DVD_STATE_BUSY) y termina en el siguiente punto seguro del
// bucle principal (Guest::deliver_dvd): datos, DVD_STATE_END, transferredSize y callback del
// bloque, como al final de la interrupción de DI.
//
// DVDCommandBlock (dvd.h de aurora): command 0x08, state 0x0C, offset 0x10, length 0x14,
// addr 0x18, transferredSize 0x20, callback 0x28. DVDFileInfo: el bloque en 0x00, startAddr
// 0x30, length 0x34 y callback 0x38.
#include "sdk.hpp"

#include "../guest.hpp"

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <vector>

namespace gatcha::sdk {
namespace {

constexpr uint32_t kCommandRead = 1, kCommandReadId = 5, kCommandInquiry = 14;
constexpr uint32_t kStateEnd = 0, kStateBusy = 1, kStateCanceled = 10;

uint32_t sda(Guest& g, int32_t offset) { return g.cpu().gpr[13] + uint32_t(offset); }

// void DVDInit(void) — 8020D798. Hace lo mismo sin tocar DI:
// - 8020D7A8-8020D7B0: solo la primera vez (indicador en r13-20512);
// - 8020D7B4-8020D7B8: OSRegisterVersion (801FF5B0) con la cadena de versión de r13-22760;
// - 8020D7C4-8020D7CC: __DVDFSInit (8020CEC0, punteros a la FST de 0x80000038),
//   __DVDClearWaitingQueue (8020FE90) y la inicialización de 8020C07C (llama a OSInitAlarm);
// - 8020D7D0-8020D7E0: BootInfo e IDShouldBe = 0x80000000 (r13-20568 y r13-20572);
// - 8020D7E4-8020D7F0: manejador de la interrupción 21 (DI, 8020C0BC) y __OSUnmaskInterrupts
//   (nativa, no toca PI); el manejador queda registrado aunque aquí no salte nunca;
// - 8020D7F4-8020D7F8: OSInitThreadQueue (80205F04) de r13-20584;
// - se quita 8020D7FC-8020D80C, las escrituras a DI (CC006000 y CC006004);
// - 8020D810-8020D84C: según el número mágico de BootInfo (0x80000020): 0xE5207C22 sería
//   cargar la FST desde el depurador (no se da: el cargador pone 0x0D15EA5E); otro distinto de
//   0x0D15EA5E marca r13-20516.
void DVDInit(Guest& g) {
  if (g.read32(sda(g, -20512)) != 0)
    return;
  g.call(0x801FF5B0u, {g.read32(sda(g, -22760))});
  g.write32(sda(g, -20512), 1);
  g.call(0x8020CEC0u);
  g.call(0x8020FE90u);
  g.call(0x8020C07Cu);
  g.write32(sda(g, -20568), 0x80000000u);
  g.write32(sda(g, -20572), 0x80000000u);
  g.call(0x80203800u, {21u, 0x8020C0BCu});
  g.call(0x80203C04u, {0x400u});
  g.call(0x80205F04u, {sda(g, -20584)});
  const uint32_t magic = g.read32(g.read32(sda(g, -20568)) + 0x20);
  if (magic == 0xE5207C22u)
    g.stop("DVDInit: arranque con la FST del depurador (BootInfo 0xE5207C22), no soportado");
  if (magic != 0x0D15EA5Eu)
    g.write32(sda(g, -20516), 1);
}

// BOOL DVDReadAbsAsyncPrio(DVDCommandBlock*, void* addr, s32 length, s32 offset,
//                          DVDCBCallback, s32 prio) — 8020F380. Rellena el bloque como el
// original (8020F3A4-8020F3BC) y lo deja en curso; el desplazamiento es del disco. Devuelve TRUE
// (lo que devuelve __DVDPushWaitingQueue, 8020F410). La prioridad no cambia nada: las lecturas
// terminan en orden.
void DVDReadAbsAsyncPrio(Guest& g) {
  auto& c = g.cpu();
  g.dvd_submit(c.gpr[3], kCommandRead, c.gpr[6], c.gpr[4], c.gpr[5], c.gpr[7]);
  c.gpr[3] = 1;
}

// BOOL DVDReadAsyncPrio(DVDFileInfo*, void* addr, s32 length, s32 offset, DVDCallback, s32 prio)
// — 8020D4FC. Comprueba el rango como el original (8020D50C-8020D578: OSPanic con "DVDReadAsync():
// specified area is out of the file"), guarda el callback en DVDFileInfo (0x38, 8020D57C) y lee
// desde startAddr + offset con el callback interno cbForReadAsync (8020D5BC, cargado en
// 8020D580-8020D584), que llama al de DVDFileInfo con (resultado, fileInfo). Devuelve TRUE.
void DVDReadAsyncPrio(Guest& g) {
  auto& c = g.cpu();
  const uint32_t fi = c.gpr[3], addr = c.gpr[4], length = c.gpr[5], callback = c.gpr[7];
  const int32_t offset = int32_t(c.gpr[6]);
  const uint32_t file_length = g.read32(fi + 0x34);
  const int64_t end = int64_t(offset) + int32_t(length);
  if (offset < 0 || uint32_t(offset) >= file_length || end < 0 || end >= int64_t(file_length) + 32) {
    char text[160];
    std::snprintf(text, sizeof text,
                  "DVDReadAsync(): specified area is out of the file (desplazamiento %d, %u bytes, fichero de %u)",
                  offset, length, file_length);
    g.stop(text);
  }
  g.write32(fi + 0x38, callback);
  g.dvd_submit(fi, kCommandRead, uint64_t(g.read32(fi + 0x30)) + uint32_t(offset), addr, length, 0x8020D5BCu);
  c.gpr[3] = 1;
}

// BOOL DVDReadDiskID(DVDCommandBlock*, DVDDiskID*, DVDCBCallback) — 8020F52C: orden 5, 32
// bytes desde el desplazamiento 0 (8020F534-8020F564). Devuelve TRUE.
void DVDReadDiskID(Guest& g) {
  auto& c = g.cpu();
  g.dvd_submit(c.gpr[3], kCommandReadId, 0, c.gpr[4], 32, c.gpr[5]);
  c.gpr[3] = 1;
}

// BOOL DVDInquiryAsync(DVDCommandBlock*, DVDDriveInfo*, DVDCBCallback) — 8020F6BC: orden 14,
// 32 bytes en info (8020F6C4-8020F6F0). Devuelve TRUE. La respuesta es la que da Dolphin
// (Source/Core/Core/HW/DVD/DVDInterface.cpp, DICommand::Inquiry: 00000002 20060526 41000000), la
// misma que ve el juego en ModernGekko (traza del 23-12-2026, DVDDriveInfo al volver):
// revisionLevel 0, deviceCode 2 y releaseDate 20060526. OSInit solo usa deviceCode: su callback
// (801FED68) lo guarda en 0x800030E6.
void DVDInquiryAsync(Guest& g) {
  auto& c = g.cpu();
  std::vector<uint8_t> info(32, 0);
  const uint8_t head[] = {0x00, 0x00, 0x00, 0x02, 0x20, 0x06, 0x05, 0x26, 0x41, 0x00, 0x00, 0x00};
  std::copy(std::begin(head), std::end(head), info.begin());
  g.dvd_submit_data(c.gpr[3], kCommandInquiry, std::move(info), c.gpr[4], c.gpr[5]);
  c.gpr[3] = 1;
}

// BOOL DVDCancelAsync(DVDCommandBlock*, DVDCBCallback) — 8020F928. Con las interrupciones
// desactivadas (8020F948), según el estado del bloque:
// - en curso: el original lo saca de la cola de espera (8020F9DC-8020FA20, estado WAITING),
//   pone DVD_STATE_CANCELED, llama al callback del bloque con -3 y al de la cancelación con 0;
// - terminado o cancelado: solo el callback de la cancelación con 0 (8020F978-8020F990).
// Aquí todas las lecturas en curso están en la cola nativa, así que no hay el caso de una orden
// a medias en DI (8020F998-8020F9D8). Devuelve TRUE.
void DVDCancelAsync(Guest& g) {
  auto& c = g.cpu();
  const uint32_t block = c.gpr[3], callback = c.gpr[4];
  if (g.read32(block + 0x0C) == kStateBusy && g.dvd_cancel(block)) {
    g.write32(block + 0x0C, kStateCanceled);
    if (const uint32_t cb = g.read32(block + 0x28))
      g.call(cb, {uint32_t(-3), block});
  }
  if (callback)
    g.call(callback, {0, block});
  c.gpr[3] = 1;
}

// s32 DVDGetDriveStatus(void) — 8020F81C: el estado del bloque que se está ejecutando, o
// DVD_STATE_END (0) si no hay ninguno (8020F860-8020F888). Aquí: BUSY si hay lecturas en curso.
// Los indicadores de error fatal y pausa (r13-20552, r13-20560) no se ponen nunca.
void DVDGetDriveStatus(Guest& g) { g.cpu().gpr[3] = g.dvd_busy() ? kStateBusy : kStateEnd; }

// BOOL DVDCheckDisk(void) — 8020FC7C: TRUE si hay disco. El original mira el estado del bloque
// en curso y, en reposo, la tapa en DI (CC006004, 8020FD1C-8020FD34). El disco del jugador
// siempre está.
void DVDCheckDisk(Guest& g) { g.cpu().gpr[3] = 1; }

// void DVDReset(void) — 8020F78C: reinicia el lector (DVDLowReset 8020CD90 y DI) y pone a 0
// r13-20520 y r13-20536 (8020F7B8-8020F7BC). Solo queda esto último.
void DVDReset(Guest& g) {
  g.write32(sda(g, -20520), 0);
  g.write32(sda(g, -20536), 0);
}

constexpr Native kNatives[] = {
    {"DVDInit", &DVDInit},
    {"DVDReadAbsAsyncPrio", &DVDReadAbsAsyncPrio},
    {"DVDReadAsyncPrio", &DVDReadAsyncPrio},
    {"DVDReadDiskID", &DVDReadDiskID},
    {"DVDInquiryAsync", &DVDInquiryAsync},
    {"DVDCancelAsync", &DVDCancelAsync},
    {"DVDGetDriveStatus", &DVDGetDriveStatus},
    {"DVDCheckDisk", &DVDCheckDisk},
    {"DVDReset", &DVDReset},
};

}  // namespace

std::span<const Native> dvd_natives() { return kNatives; }

}  // namespace gatcha::sdk
