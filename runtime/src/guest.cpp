#include "guest.hpp"

#include "disc.hpp"
#include "gg4e08_module.h"
#include "sdk/sdk.hpp"

#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <iterator>

namespace gatcha {
namespace {

// Puntos de entrada del SDK: runtime/sdk/GG4E08-hooks.txt (solo direcciones confirmadas).
constexpr SdkHook kHooks[] = {
#include "sdk_hooks.inc"
};

constexpr uint32_t kMem1Size = 0x01800000;  // 24 MiB (GC_MAIN_RAM_SIZE)
constexpr uint32_t kTimebaseHz = 40500000;  // bus 162 MHz / 4 (Boot_BS2Emu.cpp, PresetTimeBaseTicks)

uint32_t be32(std::span<const uint8_t> b, size_t at) {
  return (uint32_t(b[at]) << 24) | (uint32_t(b[at + 1]) << 16) | (uint32_t(b[at + 2]) << 8) | b[at + 3];
}

uint32_t align32(uint32_t v) { return (v + 31u) & ~31u; }

// Bloque de hardware de una dirección 0xCCxxxxxx, solo para el informe. Mapa de Dolphin
// (Source/Core/Core/HW/HW.cpp, RegisterMMIO): CP 0x0000, PE 0x1000, VI 0x2000, PI 0x3000,
// MI 0x4000, DSP 0x5000, DI 0x6000, SI 0x6400, EXI 0x6800, AI 0x6C00, gather pipe 0x8000.
const char* hw_block(uint32_t ea) {
  if ((ea & 0xFFFF0000u) != 0xCC000000u)
    return (ea & 0xF0000000u) == 0xE0000000u ? "caché bloqueada (L1)" : "fuera de MEM1";
  const uint32_t o = ea & 0xFFFFu;
  if (o < 0x1000) return "CP";
  if (o < 0x2000) return "PE";
  if (o < 0x3000) return "VI";
  if (o < 0x4000) return "PI";
  if (o < 0x5000) return "MI";
  if (o < 0x6000) return "DSP/ARAM";
  if (o < 0x6400) return "DI";
  if (o < 0x6800) return "SI";
  if (o < 0x6C00) return "EXI";
  if (o < 0x7000) return "AI";
  if (o >= 0x8000 && o < 0x8008) return "gather pipe de GX";
  return "desconocido";
}

// Segundos de la hora local desde el 1-1-1970, como Dolphin (EXI_DeviceIPL.cpp,
// GetEmulatedTime: Common::Timer::GetLocalTimeSinceJan1970).
int64_t local_time_since_1970() {
  const std::time_t now = std::time(nullptr);
  std::tm local{};
#if defined(_WIN32)
  localtime_s(&local, &now);
  return static_cast<int64_t>(_mkgmtime(&local));
#else
  localtime_r(&now, &local);
  return static_cast<int64_t>(timegm(&local));
#endif
}

}  // namespace

Guest::Guest() : natives_(std::size(kHooks), nullptr), ram_(kMem1Size, 0), hook_calls_(std::size(kHooks), 0) {
  // Cada sustitución nativa va a la dirección confirmada de su función (runtime/sdk/
  // GG4E08-hooks.txt). Una sustitución sin dirección confirmada no se puede usar (17.3).
  for (const sdk::Native& n : sdk::natives()) {
    const auto it = std::find_if(std::begin(kHooks), std::end(kHooks),
                                 [&](const SdkHook& h) { return std::strcmp(h.name, n.name) == 0; });
    if (it == std::end(kHooks)) {
      std::fprintf(stderr, "gatcha: la sustitución %s no tiene dirección confirmada\n", n.name);
      std::_Exit(2);
    }
    natives_[size_t(it - std::begin(kHooks))] = n.fn;
  }
  ctx_.ram = ram_.data();
  ctx_.ram_size = kMem1Size;
  ctx_.external_user_data = this;
  ctx_.external_read = &on_external_read;
  ctx_.external_write = &on_external_write;
  ctx_.external_pointer = &on_external_pointer;
  ctx_.instruction_fallback = &on_instruction_fallback;
  ctx_.host_call = &on_host_call;
  ctx_.spr_read = &on_spr_read;
  ctx_.spr_write = &on_spr_write;
  ctx_.cache_control = &on_cache_control;
}

// ---- Memoria -------------------------------------------------------------------------------

uint8_t* Guest::ptr(uint32_t address, uint32_t size) {
  const uint32_t off = (address & ~0x40000000u) - 0x80000000u;
  if (off > kMem1Size || size > kMem1Size - off)
    return nullptr;
  return ram_.data() + off;
}

uint8_t Guest::read8(uint32_t a) { return *ptr(a, 1); }
uint16_t Guest::read16(uint32_t a) {
  const uint8_t* p = ptr(a, 2);
  return uint16_t((p[0] << 8) | p[1]);
}
uint32_t Guest::read32(uint32_t a) {
  const uint8_t* p = ptr(a, 4);
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
}
void Guest::write8(uint32_t a, uint8_t v) { *ptr(a, 1) = v; }
void Guest::write16(uint32_t a, uint16_t v) {
  uint8_t* p = ptr(a, 2);
  p[0] = uint8_t(v >> 8);
  p[1] = uint8_t(v);
}
void Guest::write32(uint32_t a, uint32_t v) {
  uint8_t* p = ptr(a, 4);
  p[0] = uint8_t(v >> 24);
  p[1] = uint8_t(v >> 16);
  p[2] = uint8_t(v >> 8);
  p[3] = uint8_t(v);
}
void Guest::write64(uint32_t a, uint64_t v) {
  write32(a, uint32_t(v >> 32));
  write32(a + 4, uint32_t(v));
}

// ---- Cargador ------------------------------------------------------------------------------
//
// Sin IPL: el runtime deja la memoria como la dejarían el IPL y el apploader del disco del
// jugador. Fuentes:
// - IPL: lo que escribe el BS2 emulado de Dolphin (lib/ModernGekko/vendor/dolphin/Source/Core/
//   Core/Boot/Boot_BS2Emu.cpp: SetupGCMemory, EmulatedBS2_GC, SetupMSR, SetupHID, SetupBAT).
// - Apploader: el de esta ISO (2003/04/17), analizado con tools/boot/lowmem.py. Las direcciones
//   entre corchetes son las instrucciones del apploader que lo hacen (docs/RUNTIME-NATIVO.md,
//   17.7).

bool Guest::load(const Disc& disc, uint32_t console_type, std::string& error) {
  const auto boot = disc.boot();
  const auto bi2 = disc.bi2();
  const auto dol = disc.dol();

  // El módulo se generó con un main.dol concreto: tiene que ser el de este disco.
  if (dol.size() != gatcha_module_dol_size() || fnv1a64(dol) != gatcha_module_dol_fnv1a64()) {
    char text[200];
    std::snprintf(text, sizeof text,
                  "el main.dol del disco (%zu bytes, FNV-1a 0x%016" PRIX64
                  ") no es el del módulo (%u bytes, 0x%016" PRIX64 "): vuelve a generar el módulo",
                  dol.size(), fnv1a64(dol), gatcha_module_dol_size(), gatcha_module_dol_fnv1a64());
    error = text;
    return false;
  }

  // IPL. Cabecera del disco (0x20 bytes) en 0x80000000: DVDReadDiscID.
  std::memcpy(ptr(0x80000000u, 0x20), boot.data(), 0x20);
  write32(0x80000020u, 0x0D15EA5Eu);  // arrancado desde la bootrom
  write32(0x80000028u, kMem1Size);    // memoria física
  // Tipo de consola: por defecto LatestDevkit (0x10000006), el que pone Dolphin (con un TODO
  // porque algunos juegos fallan con el de venta), para poder comparar con ModernGekko. Se cambia
  // con --console.
  write32(0x8000002Cu, console_type);
  write32(0x800000CCu, 0);            // modo de vídeo del IPL: NTSC (GG4E08 es de EE. UU.)
  write32(0x800000D0u, 0x01000000u);  // ARAM: 16 MiB
  write32(0x800000F8u, 0x09A7EC80u);  // reloj del bus: 162 MHz
  write32(0x800000FCu, 0x1CF7C580u);  // reloj de la CPU: 486 MHz
  write32(0x80000300u, 0x4C000064u);  // manejadores por defecto (DSI, FPU, syscall): rfi
  write32(0x80000800u, 0x4C000064u);
  write32(0x80000C00u, 0x4C000064u);
  // Hora inicial para el OS (PresetTimeBaseTicks): segundos desde el 1-1-2000 × 40,5 MHz.
  const int64_t gc_epoch = 0x386D4380;  // 2000-01-01 00:00:00 (EXI_DeviceIPL.h, GC_EPOCH)
  write64(0x800030D8u, uint64_t(uint32_t(local_time_since_1970() - gc_epoch)) * kTimebaseHz);

  // Apploader.
  const uint32_t dol_offset = be32(boot, 0x420);
  const uint32_t fst_offset = be32(boot, 0x424);
  const uint32_t fst_size = be32(boot, 0x428);
  const uint32_t fst_max = be32(boot, 0x42C);

  // [81200884-812008B0] bi2: tamaño del monitor de depuración y de la memoria simulada.
  const uint32_t debug_monitor = be32(bi2, 0x00);
  write32(0x800000E8u, debug_monitor);
  write32(0x800000ECu, (0x80000000u + kMem1Size - debug_monitor) & ~31u);
  write32(0x800000F0u, be32(bi2, 0x04));
  // [81200944-8120095C] sin memoria simulada, la física.
  if (read32(0x800000F0u) == 0)
    write32(0x800000F0u, kMem1Size);
  // [81200960-81200A48] dónde va la FST: bajo la memoria simulada si es menor que la física;
  // si no, bajo el monitor de depuración (recortando la simulada a la física si se pasa).
  uint32_t fst_address;
  const uint32_t simulated = read32(0x800000F0u);
  if (simulated < kMem1Size) {
    fst_address = (0x80000000u + simulated - fst_max) & ~31u;
  } else {
    if (simulated > kMem1Size)
      write32(0x800000F0u, kMem1Size);
    fst_address = (read32(0x800000ECu) - fst_max) & ~31u;
  }
  // [81200A4C-81200A74] bi2 entero (0x2000 bytes) justo debajo de la FST.
  const uint32_t bi2_address = fst_address - 0x2000u;
  write32(0x800000F4u, bi2_address);
  std::memcpy(ptr(bi2_address, 0x2000), bi2.data(), 0x2000);
  // [81200A90-81200AA8] desplazamiento del DOL en el disco.
  if (read32(0x800030ECu) == 0)
    write32(0x800030ECu, dol_offset);

  // [81200D74-81200DB0 y siguientes] secciones del DOL: 7 de texto y 11 de datos, cada una con
  // su tamaño redondeado a 32 bytes y leída desde el disco (desplazamiento del DOL + el de la
  // sección). Las que tienen desplazamiento 0 no existen.
  uint32_t loaded = 0;
  for (int i = 0; i < 18; ++i) {
    const uint32_t off = be32(dol, size_t(4 * i));
    const uint32_t addr = be32(dol, size_t(0x48 + 4 * i));
    const uint32_t size = be32(dol, size_t(0x90 + 4 * i));
    if (off == 0)
      continue;
    const uint32_t len = align32(size);
    uint8_t* dst = ptr(addr, len);
    if (!dst || size_t(off) + len > dol.size()) {
      char text[160];
      std::snprintf(text, sizeof text, "sección %d del DOL fuera de rango (dirección %08X, %u bytes)", i,
                    addr, len);
      error = text;
      return false;
    }
    std::memcpy(dst, dol.data() + off, len);
    loaded += len;
  }
  // [81200AB4-81200AC4] ¿el DOL va antes que la FST en el disco? Entonces se carga la FST.
  const bool fst_after_dol = read32(0x800030ECu) < fst_offset;
  // [81200530, 81200C00-81200C2C] tamaño de lo cargado.
  write32(0x800030D4u, fst_after_dol ? loaded + align32(fst_size) : loaded);
  if (fst_after_dol) {
    // [81200F40-81200F5C] la FST, con su tamaño redondeado a 32 bytes, desde el disco.
    std::vector<uint8_t> fst(align32(fst_size));
    if (!disc.read(fst_offset, fst, error))
      return false;
    std::memcpy(ptr(fst_address, uint32_t(fst.size())), fst.data(), fst.size());
  }
  // [81200FE4-81200FF8] botones del mando pulsados al arrancar (lo lee de SI): ninguno, el M0
  // va sin mandos (17.4, paso 3).
  write16(0x800030E4u, 0);
  // [81200728, llamada en 81200FD4] cabecera de arranque.
  write32(0x80000020u, 0x0D15EA5Eu);
  write32(0x80000024u, 1);
  write32(0x80000030u, 0);  // arena baja: la decide el OS
  write32(0x80000034u, fst_address);  // arena alta: la FST
  write32(0x80000038u, fst_address);
  write32(0x8000003Cu, fst_max);

  // CPU al salir del BS2 (EmulatedBS2_GC). MSR: RI, DR, IR y FP (0x00002032).
  ctx_.msr = PPC_MSR_RI | PPC_MSR_DR | PPC_MSR_IR | PPC_MSR_FP;
  spr_[1008] = 0x0011C464u;  // HID0 en GameCube (SetupHID)
  spr_[1009] = 0x80000000u;  // HID1 (PowerPC.cpp)
  ctx_.hid2 = 0xE0000000u;   // HID2: LSQE, WPE y PSE (SetupHID)
  spr_[528] = 0x80001FFFu;   // IBAT0U  (SetupBAT)
  spr_[529] = 0x00000002u;   // IBAT0L
  spr_[536] = 0x80001FFFu;   // DBAT0U
  spr_[537] = 0x00000002u;   // DBAT0L
  spr_[538] = 0xC0001FFFu;   // DBAT1U
  spr_[539] = 0x0000002Au;   // DBAT1L
  ctx_.gpr[1] = 0x81566550u;   // pila del BS2 (NTSC)
  ctx_.gpr[2] = 0x81465CC0u;   // SDA2 del BS2
  ctx_.gpr[13] = 0x81465320u;  // SDA del BS2
  // El apploader devuelve el punto de entrada del DOL al cerrarse (RunApploader: pc = r3).
  ctx_.pc = be32(dol, 0xE0);
  if (ctx_.pc != gatcha_module_entry_point()) {
    error = "el punto de entrada del DOL no coincide con el del módulo";
    return false;
  }

  std::printf("[gatcha] cargado: %u bytes del DOL, FST de %u bytes en %08X, bi2 en %08X, entrada %08X\n",
              loaded, fst_size, fst_address, bi2_address, ctx_.pc);
  return true;
}

// ---- Bucle de despacho ---------------------------------------------------------------------

uint64_t Guest::timebase_now() const {
  const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() -
                                                                       tb_origin_).count();
  return tb_at_origin_ + uint64_t(ns) * kTimebaseHz / 1000000000ull;
}

void Guest::set_timebase(uint64_t value) {
  tb_origin_ = std::chrono::steady_clock::now();
  tb_at_origin_ = value;
}

void Guest::run() {
  started_ = std::chrono::steady_clock::now();
  set_timebase(0);
  std::printf("[gatcha] arranque en %08X\n", ctx_.pc);
  std::fflush(stdout);
  for (;;)
    dispatch_once();
}

void Guest::dispatch_once() {
  if ((dispatches_ & 0x3FF) == 0) {
    ctx_.timebase = timebase_now();
    if (stop_requested.load(std::memory_order_relaxed))
      stop("ventana cerrada");
  }
  ctx_.downcount = 0;
  ++dispatches_;
  if (!gatcha_module_call(&ctx_, ctx_.pc))
    stop("no hay código traducido en pc");
  if (ctx_.exception)
    stop("excepción del PowerPC");
}

uint32_t Guest::call(uint32_t address, std::initializer_list<uint32_t> args) {
  // Dirección de vuelta que no es código: el bucle sabe que la función ha terminado cuando el
  // blr la deja en pc.
  constexpr uint32_t kReturnSentinel = 0xFFFF0000u;
  const uint32_t saved_lr = ctx_.lr;
  const uint32_t saved_pc = ctx_.pc;
  uint32_t r = 3;
  for (uint32_t a : args)
    ctx_.gpr[r++] = a;
  ctx_.lr = kReturnSentinel;
  ctx_.pc = address;
  while (ctx_.pc != kReturnSentinel)
    dispatch_once();
  ctx_.lr = saved_lr;
  ctx_.pc = saved_pc;
  return ctx_.gpr[3];
}

std::string Guest::read_cstr(uint32_t address, size_t max) {
  std::string out;
  for (size_t i = 0; i < max; ++i) {
    const uint8_t* p = ptr(address + uint32_t(i), 1);
    if (!p || *p == 0)
      break;
    out.push_back(char(*p));
  }
  return out;
}

void Guest::stop(const std::string& reason) {
  const double ms =
      std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started_).count();
  std::printf("\n[gatcha] PARADA: %s\n", reason.c_str());
  std::printf("  pc %08X  lr %08X  r1 %08X  msr %08X  excepción %08X  srr0 %08X\n", ctx_.pc, ctx_.lr,
              ctx_.gpr[1], ctx_.msr, ctx_.exception, ctx_.srr0);
  if (last_sdk_)
    std::printf("  última función del SDK enganchada: %s (%08X), llamada desde %08X\n", last_sdk_->name,
                last_sdk_->address, last_sdk_lr_);
  std::printf("  %" PRIu64 " despachos en %.1f ms\n", dispatches_, ms);
  std::printf("  funciones del SDK enganchadas que se han llamado:\n");
  for (size_t i = 0; i < std::size(kHooks); ++i)
    if (hook_calls_[i])
      std::printf("    %08X %-28s paso %d  %u llamada%s\n", kHooks[i].address, kHooks[i].name, kHooks[i].step,
                  hook_calls_[i], hook_calls_[i] == 1 ? "" : "s");
  std::fflush(stdout);
  std::fflush(stderr);
  std::_Exit(3);
}

// ---- Lo que pide el código traducido --------------------------------------------------------

const SdkHook* Guest::find_hook(uint32_t address) const {
  const auto it = std::lower_bound(std::begin(kHooks), std::end(kHooks), address,
                                   [](const SdkHook& h, uint32_t a) { return h.address < a; });
  return it != std::end(kHooks) && it->address == address ? it : nullptr;
}

bool Guest::on_host_call(CPUState* cpu, u32 address) {
  Guest& g = from(cpu);
  const SdkHook* hook = g.find_hook(address);
  if (!hook)
    return false;
  // El despachador (dolrecomp_call) y la etiqueta del gancho preguntan los dos por la misma
  // entrada: se cuenta una vez por llamada.
  if (address != g.last_hook_ || cpu->lr != g.last_hook_lr_ || cpu->gpr[1] != g.last_hook_sp_) {
    g.last_hook_ = address;
    g.last_hook_lr_ = cpu->lr;
    g.last_hook_sp_ = cpu->gpr[1];
    const size_t i = size_t(hook - kHooks);
    if (g.hook_calls_[i]++ == 0)
      std::printf("[sdk] %08X %s (paso %d%s), primera llamada desde %08X\n", hook->address, hook->name,
                  hook->step, g.natives_[i] ? ", nativa" : "", cpu->lr);
    g.last_sdk_ = hook;
    g.last_sdk_lr_ = cpu->lr;
  }
  const size_t i = size_t(hook - kHooks);
  if (!g.natives_[i])
    return false;  // sin sustitución todavía: se ejecuta la función traducida
  // Sustitución nativa: hace lo de la función del SDK y vuelve a quien la llamó.
  const uint32_t lr = cpu->lr;
  g.last_hook_ = 0;  // la siguiente llamada, aunque sea igual, es otra
  g.natives_[i](g);
  cpu->pc = lr;
  return true;
}

u64 Guest::on_external_read(CPUState* cpu, u32 ea, u8 size) {
  char text[160];
  std::snprintf(text, sizeof text, "lectura de hardware sin sustituir: %08X (%s), %u bytes", ea, hw_block(ea),
                unsigned(size));
  from(cpu).stop(text);
}

void Guest::on_external_write(CPUState* cpu, u32 ea, u64 value, u8 size) {
  char text[200];
  std::snprintf(text, sizeof text, "escritura de hardware sin sustituir: %08X (%s), %u bytes, valor %0*" PRIX64,
                ea, hw_block(ea), unsigned(size), int(size) * 2, value);
  from(cpu).stop(text);
}

void* Guest::on_external_pointer(CPUState*, u32, u32) {
  return nullptr;  // sin caché bloqueada todavía: cae en external_read/write y para
}

u32 Guest::on_spr_read(CPUState* cpu, u16 spr, u32) {
  Guest& g = from(cpu);
  switch (spr) {
  case 22:  // DEC: sin interrupciones en el paso 2; se lee lo último escrito
    return g.spr_[22];
  case 287:  // PVR del Gekko (GXRuntime, ppc_mfspr: 0x00083214)
    return 0x00083214u;
  default:
    return g.spr_[spr & 1023];
  }
}

void Guest::on_spr_write(CPUState* cpu, u16 spr, u32 value, u32) {
  Guest& g = from(cpu);
  switch (spr) {
  case 923:  // DMA_L: con el bit de disparo, una transferencia de la caché bloqueada
    if (value & 2u) {
      char text[96];
      std::snprintf(text, sizeof text, "DMA de la caché bloqueada (DMA_U %08X, DMA_L %08X)", g.spr_[922], value);
      g.stop(text);
    }
    break;
  default:
    break;
  }
  g.spr_[spr & 1023] = value;
}

void Guest::on_cache_control(CPUState*, u8, u32, u32) {
  // dcbst/dcbf/dcbi/icbi: en el host la memoria es coherente; no hay nada que hacer.
}

void Guest::on_instruction_fallback(CPUState* cpu, u32 raw, u32 cia) {
  Guest& g = from(cpu);
  const u32 op = raw >> 26;
  const u32 rd = (raw >> 21) & 31u;
  const u32 rb = (raw >> 11) & 31u;
  bool handled = false;
  if (op == 31) {
    const u32 xo = (raw >> 1) & 0x3FFu;
    const u16 spr = u16(((raw >> 16) & 31u) | (((raw >> 11) & 31u) << 5));
    switch (xo) {
    case 339:  // mfspr
      cpu->gpr[rd] = ppc_mfspr(cpu, spr, cia);
      handled = true;
      break;
    case 371:  // mftb
      cpu->gpr[rd] = spr == 269 ? u32(g.timebase_now() >> 32) : u32(g.timebase_now());
      handled = true;
      break;
    case 467:  // mtspr
      if (spr == 284 || spr == 285) {  // TBL/TBU (escritura)
        const uint64_t now = g.timebase_now();
        const uint64_t v = cpu->gpr[rd];
        g.set_timebase(spr == 284 ? (now & 0xFFFFFFFF00000000ull) | v : (v << 32) | (now & 0xFFFFFFFFull));
        cpu->timebase = g.timebase_now();
      } else {
        ppc_mtspr(cpu, spr, cpu->gpr[rd], cia);
      }
      handled = true;
      break;
    case 54:   // dcbst
    case 86:   // dcbf
    case 246:  // dcbtst
    case 278:  // dcbt
    case 470:  // dcbi
    case 982:  // icbi
    case 598:  // sync
    case 854:  // eieio
    case 306:  // tlbie
    case 566:  // tlbsync
      handled = true;
      break;
    case 83:  // mfmsr
      cpu->gpr[rd] = cpu->msr;
      handled = true;
      break;
    case 146:  // mtmsr
      cpu->msr = cpu->gpr[rd];
      handled = true;
      break;
    case 595:  // mfsr
      cpu->gpr[rd] = cpu->sr[(raw >> 16) & 15u];
      handled = true;
      break;
    case 210:  // mtsr
      cpu->sr[(raw >> 16) & 15u] = cpu->gpr[rd];
      handled = true;
      break;
    case 659:  // mfsrin
      cpu->gpr[rd] = cpu->sr[cpu->gpr[rb] >> 28];
      handled = true;
      break;
    case 242:  // mtsrin
      cpu->sr[cpu->gpr[rb] >> 28] = cpu->gpr[rd];
      handled = true;
      break;
    default:
      break;
    }
  }
  if (!handled) {
    char text[96];
    std::snprintf(text, sizeof text, "instrucción sin traducir %08X en %08X", raw, cia);
    g.stop(text);
  }
  // El código generado vuelve al despachador con pc en la propia instrucción: se avanza aquí,
  // salvo que la instrucción haya provocado una excepción (ppc_mtspr/ppc_mfspr privilegiadas).
  if (!cpu->exception)
    cpu->pc = cia + 4u;
}

}  // namespace gatcha
