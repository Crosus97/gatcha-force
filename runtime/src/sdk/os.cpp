// OS: consola, interrupciones (paso 3 del M0).
#include "sdk.hpp"

#include "../guest.hpp"

#include <chrono>
#include <cstdio>
#include <fstream>
#include <cstring>

namespace gatcha::sdk {
namespace {

// Máscaras de interrupción del OS en la memoria baja (las lee __OSMaskInterrupts en 80203BA0 y
// 80203BA8): 0x800000C4, las del OS; 0x800000C8, las del usuario.
constexpr uint32_t kOsMask = 0x800000C4u;
constexpr uint32_t kUserMask = 0x800000C8u;

// void OSReport(const char* fmt, ...) — 802013F4. El original monta la va_list y llama al vprintf
// del juego (80201460), que escribe por la consola de depuración (EXI). Aquí se formatea con los
// mismos argumentos y sale por la salida estándar.
void OSReport(Guest& g) {
  const std::string text = format_guest(g, g.read_cstr(g.cpu().gpr[3]), 4);
  std::fwrite(text.data(), 1, text.size(), stdout);
  std::fflush(stdout);
}

// void OSPanic(const char* file, int line, const char* fmt, ...) — 80201474. El original
// escribe el mensaje, " in \"file\" on line N.", la pila de llamadas, y para la CPU. Aquí para el
// runtime con el mismo mensaje.
void OSPanic(Guest& g) {
  const auto& c = g.cpu();
  const std::string file = g.read_cstr(c.gpr[3]);
  const int line = int(c.gpr[4]);
  const std::string msg = format_guest(g, g.read_cstr(c.gpr[5]), 6);
  g.stop("OSPanic: " + msg + " in \"" + file + "\" on line " + std::to_string(line));
}

// u32 __OSMaskInterrupts(u32 mask) — 80203B7C. Con las interrupciones desactivadas: OS |= mask,
// recalcula los registros de máscara del hardware con SetInterruptMask (802038A4, quitado: no hay
// hardware) y devuelve la máscara anterior del OS (80203BE4).
void OSMaskInterrupts(Guest& g) {
  const uint32_t old = g.read32(kOsMask);
  g.write32(kOsMask, old | g.cpu().gpr[3]);
  g.cpu().gpr[3] = old;
}

// u32 __OSUnmaskInterrupts(u32 mask) — 80203C04. Igual, con OS &= ~mask (80203C3C). La de VI (la 24) la
// desenmascara VIInit al terminar: desde ahí llegan los retrazados.
void OSUnmaskInterrupts(Guest& g) {
  const uint32_t old = g.read32(kOsMask);
  g.write32(kOsMask, old & ~g.cpu().gpr[3]);
  if (g.cpu().gpr[3] & (0x80000000u >> 24))
    g.vi_start();
  g.cpu().gpr[3] = old;
}

// void __OSInterruptInit(void) — 80203830.
void OSInterruptInit(Guest& g) {
  // 80203840-80203848: tabla de manejadores en 0x80003040, apuntada desde r13-20848.
  constexpr uint32_t kTable = 0x80003040u;
  g.write32(g.cpu().gpr[13] - 20848u, kTable);
  // 8020384C-80203858: memset(tabla, 0, 128).
  std::memset(g.ptr(kTable, 128), 0, 128);
  // 8020385C-8020386C: máscaras del OS y del usuario a cero.
  g.write32(kOsMask, 0);
  g.write32(kUserMask, 0);
  // 80203870-80203878: PI INTMR = 0xF0 (hardware: quitado).
  // 8020387C: __OSMaskInterrupts(0xFFFFFFE0): todas las fuentes enmascaradas.
  g.cpu().gpr[3] = 0xFFFFFFE0u;
  OSMaskInterrupts(g);
  // 80203880-8020388C: __OSSetExceptionHandler(4, 80203FD0): manejador de la interrupción
  // externa. Es código traducido (801FF424) que solo escribe en la tabla de excepciones del OS.
  g.call(0x801FF424u, {4u, 0x80203FD0u});
}

// SRAM de la consola: 64 bytes en el bloque de control 803D6C60 (__OSInitSram, 802050C4), con
// +64 posición de escritura, +68 nivel de interrupciones guardado, +72 bloqueada y +76 sincronizada.
constexpr uint32_t kSram = 0x803D6C60u;

// El chip que guarda la SRAM, al otro lado de EXI (exi_write).
struct SramChip {
  uint8_t data[64] = {};
  uint32_t select = 0, word = 0;
  int position = -1;  // siguiente byte; -1, falta la orden
  bool written = false;
} chip;

// Valores por defecto propios (no se lee de ningún sitio): idioma 0 (inglés), sin desplazamiento de
// imagen, flags 0x2C = bit 5 + configuración inicial hecha (bit 3) + estéreo (bit 2), sin tarjetas.
// Distribución de campos y significado de los bits: Sram.h de Dolphin (solo como referencia).
void fill_default_sram(Guest& g) {
  uint8_t s[64] = {};
  s[0x13] = 0x2C;                    // flags
  s[0x26] = 0xFF;                    // suma de control del ID de tarjeta A (ceros ^ 0xFF)
  s[0x27] = 0xFF;                    // ídem tarjeta B
  uint16_t sum = 0, inv = 0;         // suma de 16 bits big endian de 0x04 a 0x13
  for (int i = 0x04; i < 0x14; i += 2) {
    const uint16_t v = uint16_t((s[i] << 8) | s[i + 1]);
    sum = uint16_t(sum + v);
    inv = uint16_t(inv + uint16_t(~v));
  }
  s[0] = uint8_t(sum >> 8); s[1] = uint8_t(sum);
  s[2] = uint8_t(inv >> 8); s[3] = uint8_t(inv);
  for (uint32_t i = 0; i < 64; ++i)
    g.write8(kSram + i, s[i]);
}

void load_sram(Guest& g);

// void __OSInitSram(void) — 802050A4.
void OSInitSram(Guest& g) {
  // 802050CC-802050D0: sin bloqueo.
  g.write32(kSram + 68u, 0);
  g.write32(kSram + 72u, 0);
  // 802050D4-802051B0: lectura de los 64 bytes por EXI (canal 0, dispositivo 1, orden 0x20000100);
  // aquí, los valores por defecto. 802051B4: sincronizada = 1 si todo fue bien.
  fill_default_sram(g);
  load_sram(g);
  std::memcpy(chip.data, g.ptr(kSram, sizeof chip.data), sizeof chip.data);
  g.write32(kSram + 76u, 1);
  // 802051B8-802051BC: posición de escritura al final.
  g.write32(kSram + 64u, 64);
  // 802051C0-802051C4: OSSetGbsMode(OSGetGbsMode()) (80205B94 y 80205B24, por sus bl). Con el
  // mismo valor no escribe la SRAM (80205C0C-80205C1C).
  g.call(0x80205B94u, {g.call(0x80205B24u)});
}

// Cachés: en el PC la memoria del guest es coherente y el código está traducido, así que
// DCEnable, DCInvalidateRange, DCFlushRange, ICInvalidateRange, ICFlashInvalidate, ICEnable y
// LCDisable no tienen nada que hacer (el original usa dcbi, dcbf, icbi, sc, HID0 y HID2).
void Nothing(Guest&) {}

// DCFlushRangeNoSync(addr, size): igual, pero cuando la llama 801B79EC (vuelta 801B7AE8) es que acaba de convertir un
// cuadro del vídeo (mwPlyFxCnvFrmYUV422, 802AB110) y va a dibujarlo. En su estructura (r31), el ancho (+20), el alto
// (+24), y el tamaño (+28) y la dirección (+32) del plano de luz, una textura I8. El de color va después y no se toca.
void DCFlushRangeNoSync(Guest& g) {
  const auto& c = g.cpu();
  if (c.lr != 0x801B7AE8u || !g.fix_video)
    return;
  const uint32_t w = g.read32(c.gpr[31] + 20), h = g.read32(c.gpr[31] + 24), size = c.gpr[4];
  uint8_t* luma = g.ptr(c.gpr[3], size);
  if (luma == nullptr || w > 720 || h > 576 || size != w * h)
    return;
  const auto start = std::chrono::steady_clock::now();
  ++g.video_results[size_t(g.video_fields.fix(luma, w, h))];
  g.video_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
}

// DCInvalidateRange(addr, size): nada que hacer en la caché, pero la CPU va a leer esa zona: si es
// el destino de una copia de EFB a textura, el puente GX avisa (docs/RUNTIME-NATIVO.md 17.13).
void DCInvalidateRange(Guest& g) { g.check_copy_read(g.cpu().gpr[3], g.cpu().gpr[4]); }

// void __OSInitAudioSystem(void) — 8020035C. El original guarda los 128 bytes de 81000000 en
// ArenaHi-128 (8020036C-8020037C), pone allí el código de arranque del DSP de 803A3850, arranca y
// para el DSP por sus registros, y devuelve los 128 bytes a 81000000 (802004F0-80200500). Queda
// solo el efecto en RAM que sobrevive: la copia en ArenaHi-128. ArenaHi está en r13-20872
// (OSGetArenaHi, 80200310).
void OSInitAudioSystem(Guest& g) {
  const uint32_t dst = g.read32(g.cpu().gpr[13] - 20872u) - 128u;
  for (uint32_t i = 0; i < 128; ++i)
    g.write8(dst + i, g.read8(0x81000000u + i));
}

// void __OSInitMemoryProtection(void) — 80204204.
void OSInitMemoryProtection(Guest& g) {
  // 8020421C y 80204304: OSDisableInterrupts/OSRestoreInterrupts: sin interrupciones reales que
  // cortar, no hacen falta. 80204220-80204238: registros de MI (hardware: quitado).
  // 8020423C-80204240: __OSMaskInterrupts(0xF0000000), las de MI.
  g.call(0x80203B7Cu, {0xF0000000u});
  // 80204244-80204284: __OSSetInterruptHandler (80203800) de las interrupciones 0 a 4 a 80204080.
  for (uint32_t i = 0; i < 5; ++i)
    g.call(0x80203800u, {i, 0x80204080u});
  // 80204288-80204290: OSRegisterResetFunction (802046E8) con la entrada 803A4B38.
  g.call(0x802046E8u, {0x803A4B38u});
  // 80204294-802042C0: con 24 MB simulados y más físicos, DCInvalidateRange y un registro de MI;
  // 802042C4-802042F4: BAT 0 y 2 según la memoria (802040EC/8020416C, mtdbat/mtibat y rfi). En el
  // PC la memoria del guest no pasa por BAT: no hay nada que hacer.
  // 802042F8-802042FC: __OSUnmaskInterrupts(0x08000000).
  g.call(0x80203C04u, {0x08000000u});
}

// u32 OSGetResetCode(void) — 80204B70. Con el byte 800030E2 distinto de 0 devuelve 0x80000000
// (80204B74-80204B84); si no, el código de reset de PI (CC003024) desplazado 3 bits
// (80204B88-80204B98). Aquí siempre es un arranque en frío: código 0.
void OSGetResetCode(Guest& g) {
  g.cpu().gpr[3] = g.read8(0x800030E2u) != 0 ? 0x80000000u : 0u;
}

// u16 OSGetFontEncode(void) — 80202A60. Con la caché (r13-22816) a 0 o 1 la devuelve
// (80202A60-80202A68). Si no, con el modo de TV de 0x800000CC en NTSC lee el bit ntsc_j de
// CC00206E (80202A84-80202A9C) y si no pone 0 (80202AA8); lo guarda en la caché y lo devuelve.
// Aquí no se lee VI: ntsc_j es 0 fuera de Japón (Dolphin) y esta ISO es USA, así que 0 = ANSI
// (OS_FONT_ENCODE_ANSI, os/OSFont.h de aurora).
void OSGetFontEncode(Guest& g) {
  const uint32_t cache = g.cpu().gpr[13] + uint32_t(-22816);
  uint16_t v = g.read16(cache);
  if (v > 1) {
    v = 0;
    g.write16(cache, v);
  }
  g.cpu().gpr[3] = v;
}

// Registro de causas de interrupción de PI (CC003000), que OSGetResetButtonState (80204C94) lee para saber si el botón
// de reset está pulsado: bit 16 a 1 = suelto (INT_CAUSE_RST_BUTTON, HW/ProcessorInterface.h de Dolphin). Siempre suelto.
uint32_t pi_read(Guest&, uint32_t) { return 0x00010000u; }

// SRAM guardada de otra ejecución. Solo vale si su suma cuadra (802052D8-80205468).
uint32_t sram_sum(Guest& g) {
  uint16_t sum = 0, inv = 0;
  for (uint32_t i = 12; i < 20; i += 2) {
    const uint16_t v = g.read16(kSram + i);
    sum = uint16_t(sum + v);
    inv = uint16_t(inv + uint16_t(~v));
  }
  return uint32_t(sum) << 16 | inv;
}

void load_sram(Guest& g) {
  if (g.sram_path.empty())
    return;
  std::ifstream f(g.sram_path, std::ios::binary);
  char data[64];
  if (!f.read(data, sizeof data) || f.peek() != std::ifstream::traits_type::eof())
    return;
  for (uint32_t i = 0; i < sizeof data; ++i)
    g.write8(kSram + i, uint8_t(data[i]));
  if (g.read32(kSram) != sram_sum(g)) {
    std::fprintf(stderr, "[sram] fichero dañado: se usan los ajustes por defecto\n");
    fill_default_sram(g);
  }
}

void save_sram(Guest& g) {
  if (g.sram_path.empty())
    return;
  std::ofstream f(g.sram_path, std::ios::binary | std::ios::trunc);
  f.write(reinterpret_cast<const char*>(chip.data), sizeof chip.data);
  if (!f.flush())
    std::fprintf(stderr, "[sram] no se han podido guardar los ajustes de la consola\n");
}

// UnlockSram (80205298), la traducida, corrige la SRAM y la escribe en su chip por EXI (canal 0, dispositivo 1) con
// EXISelect, EXIImm, EXISync y EXIDeselect, también traducidas. Aquí está el chip: al soltarlo, lo escrito va a
// sram_path. Registros del canal 0: CC006800 selección, CC00680C control y CC006810 datos (HW/EXI de Dolphin).
constexpr uint32_t kExiSelect = 0xCC006800u, kExiControl = 0xCC00680Cu, kExiData = 0xCC006810u;

uint32_t exi_read(Guest&, uint32_t address) {
  // El control se lee para esperar el fin del envío, que es inmediato: bit 0 a 0.
  return address == kExiSelect ? chip.select : address == kExiData ? chip.word : 0;
}

void exi_write(Guest& g, uint32_t address, uint32_t value) {
  if (address == kExiSelect) {
    const uint32_t device = value >> 7 & 7;  // un bit por dispositivo
    if (device != 0 && device != 2)
      g.stop("EXI: dispositivo sin sustituir en el canal 0");
    if (device == 0 && chip.written)
      save_sram(g);
    chip.select = value;
    chip.position = -1;
    chip.written = false;
  } else if (address == kExiData) {
    chip.word = value;
  } else if (address == kExiControl && (value & 1)) {
    const uint32_t bytes = (value >> 4 & 3) + 1;
    if ((value >> 2 & 3) != 1 || (value & 2))
      g.stop("EXI: solo se escribe en la SRAM, sin DMA");
    if (chip.position < 0) {  // la orden: 0xA0000100 + posición * 64
      const uint32_t offset = (chip.word - 0xA0000100u) >> 6;
      if (bytes != 4 || offset > sizeof chip.data)
        g.stop("EXI: orden desconocida para la SRAM");
      chip.position = int(offset);
      return;
    }
    for (uint32_t i = 0; i < bytes && chip.position < int(sizeof chip.data); ++i)
      chip.data[chip.position++] = uint8_t(chip.word >> (24 - 8 * i));
    chip.written = true;
  }
}

// Configuración de DI (CC006024), que EXISync consulta con __OSGetDIConfig (801FF59C). Solo distingue 0xFF; en una
// consola normal vale 1 (DVDInterface.cpp de Dolphin).
uint32_t di_read(Guest&, uint32_t) { return 1; }

void no_write(Guest&, uint32_t, uint32_t) {}

constexpr Registers kRegisters[] = {
    {0x80204C94u, 0x80204F2Cu, 0xCC003000u, 0xCC003000u, &pi_read, &no_write},
    {0x801FF59Cu, 0x801FF5ACu, 0xCC006024u, 0xCC006024u, &di_read, &no_write},
    {0x802075ECu, 0x80207844u, kExiSelect, kExiData, &exi_read, &exi_write},  // EXIImm
    {0x802079D4u, 0x80207C1Cu, kExiSelect, kExiData, &exi_read, &exi_write},  // EXISync
    {0x80208154u, 0x8020838Cu, kExiSelect, kExiData, &exi_read, &exi_write},  // EXISelect y EXIDeselect
};

constexpr Native kNatives[] = {
    {"OSGetFontEncode", &OSGetFontEncode},
    {"OSGetResetCode", &OSGetResetCode},
    {"__OSInitMemoryProtection", &OSInitMemoryProtection},
    {"DCEnable", &Nothing},
    {"DCInvalidateRange", &DCInvalidateRange},
    {"DCFlushRange", &Nothing},
    {"DCStoreRange", &Nothing},
    {"DCFlushRangeNoSync", &DCFlushRangeNoSync},
    {"ICInvalidateRange", &Nothing},
    {"ICFlashInvalidate", &Nothing},
    {"ICEnable", &Nothing},
    {"LCDisable", &Nothing},
    {"__OSInitAudioSystem", &OSInitAudioSystem},
    {"__OSInitSram", &OSInitSram},
    {"OSReport", &OSReport},
    {"OSPanic", &OSPanic},
    {"__OSMaskInterrupts", &OSMaskInterrupts},
    {"__OSUnmaskInterrupts", &OSUnmaskInterrupts},
    {"__OSInterruptInit", &OSInterruptInit},
};

}  // namespace

std::span<const Native> os_natives() { return kNatives; }
std::span<const Registers> os_registers() { return kRegisters; }

}  // namespace gatcha::sdk
