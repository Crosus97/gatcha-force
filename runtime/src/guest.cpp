#include "guest.hpp"

#include "crash.hpp"

#include "disc.hpp"
#include "gg4e08_module.h"
#include "sdk/sdk.hpp"

#if defined(__x86_64__) || defined(_M_X64)
#include <immintrin.h>
#endif
#include <aurora/texture_upscale.hpp>

#include <algorithm>
#include <array>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <iterator>
#include <thread>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <sys/resource.h>
#endif

namespace gatcha {
namespace {

// Puntos de entrada del SDK: runtime/sdk/GG4E08-hooks.txt (solo direcciones confirmadas).
constexpr SdkHook kHooks[] = {
#include "sdk_hooks.inc"
};

constexpr uint32_t kMem1Size = 0x01800000;  // 24 MiB (GC_MAIN_RAM_SIZE)
static_assert(kMem1Size == GXRT_MEM1_SIZE);  // el módulo la lleva como constante
constexpr uint32_t kTimebaseHz = 40500000;  // bus 162 MHz / 4 (Boot_BS2Emu.cpp, PresetTimeBaseTicks)

uint32_t be32(std::span<const uint8_t> b, size_t at) {
  return (uint32_t(b[at]) << 24) | (uint32_t(b[at + 1]) << 16) | (uint32_t(b[at + 2]) << 8) | b[at + 3];
}

uint32_t align32(uint32_t v) { return (v + 31u) & ~31u; }

// ---- Constantes del paso 4 (docs/RUNTIME-NATIVO.md, 17.10) ----
// Direcciones de vuelta que no son código, atendidas por el propio despachador.
constexpr uint32_t kRescheduleReturn = 0xFFFF0010u;  // vuelta de __OSReschedule tras una alarma
// DVDCommandBlock (dvd.h de aurora): command 0x08, state 0x0C, offset 0x10, length 0x14,
// addr 0x18, transferredSize 0x20, callback 0x28. DVD_STATE_END 0, DVD_STATE_BUSY 1.
constexpr uint32_t kDvdCommand = 0x08, kDvdState = 0x0C, kDvdOffset = 0x10, kDvdLength = 0x14, kDvdAddr = 0x18,
                   kDvdTransferredSize = 0x20, kDvdCallback = 0x28;
constexpr uint32_t kDvdStateEnd = 0, kDvdStateBusy = 1;
constexpr uint32_t kTestHandler = 0xFFFF0020u;       // manejador de la prueba de alarmas
constexpr uint32_t kTestEntry = 0xFFFF0030u;         // entrada a la prueba de alarmas
constexpr uint32_t kDvdTestHandler = 0xFFFF0040u;    // callback de la prueba de disco
constexpr uint32_t kDvdTestEntry = 0xFFFF0050u;      // entrada a la prueba de disco
// Prueba de FPU: cuerpos de los hilos A y B, manejador de su alarma, vuelta del hilo principal
// (no debe darse) y entrada.
constexpr uint32_t kFpuThreadA = 0xFFFF0060u, kFpuThreadB = 0xFFFF0070u, kFpuAlarm = 0xFFFF0080u,
                   kFpuMain = 0xFFFF0090u, kFpuTestEntry = 0xFFFF00A0u;
// Bucle de espera de SelectThread: con las interrupciones activadas (OSEnableInterrupts en
// 8020634C) mira RunQueueBits (r13-20760) hasta que haya un hilo listo (80206350-80206358).
constexpr uint32_t kIdleLoop = 0x80206350u;
constexpr int32_t kRunQueueBits = -20760;
// Funciones traducidas de la secuencia que el SDK hace al disparar una alarma
// (DecrementerExceptionCallback, 801FFBD4-801FFC18). Direcciones de sus bl.
constexpr uint32_t kOSDisableScheduler = 0x80205F20u;
constexpr uint32_t kOSEnableScheduler = 0x80205F60u;
constexpr uint32_t kOSClearContext = 0x80200E74u;
constexpr uint32_t kOSSetCurrentContext = 0x80200C7Cu;
constexpr uint32_t kOSReschedule = 0x8020642Cu;
// OSWakeupThread: la dirección sale del salto del manejador de fin de dibujo (80227500, bl
// 0x80206DC8), como las demás llamadas de las nativas a código no sustituido (17.8).
constexpr uint32_t kOSWakeupThread = 0x80206DC8u;
constexpr uint32_t kOSLoadContext = 0x80200D64u;
// OSContext (os/OSContext.h de aurora): gpr 0x000, cr 0x080, lr 0x084, ctr 0x088, xer 0x08C,
// srr0 0x198, srr1 0x19C, state 0x1A2 (OS_CONTEXT_STATE_EXC = 2), gqr 0x1A4.
constexpr uint32_t kCtxCr = 0x080, kCtxLr = 0x084, kCtxCtr = 0x088, kCtxXer = 0x08C;
constexpr uint32_t kCtxSrr0 = 0x198, kCtxSrr1 = 0x19C, kCtxState = 0x1A2, kCtxGqr = 0x1A4;
constexpr uint16_t kCtxStateExc = 0x02, kCtxStateFpSaved = 0x01;
constexpr uint32_t kCtxFpr = 0x90, kCtxFpscr = 0x190, kCtxPsf = 0x1C8;
// Contexto actual del OS: OSGetCurrentContext lee 800000D4 (80200CD8-80200CDC).
constexpr uint32_t kCurrentContext = 0x800000D4u;
constexpr uint32_t kFpuContext = 0x800000D8u;  // __OSFPUContext: dueño de lo que hay en la FPU
// Límite de retraso: si el host lleva más de esto sin pasar por el punto seguro (ventana
// arrastrada, depurador, tirón), el tiempo del juego no avanza por encima de este margen.
constexpr auto kStallLimit = std::chrono::milliseconds(50);
// Espera máxima de una vez en el bucle de espera (para atender el cierre de la ventana).
constexpr auto kIdleMaxWait = std::chrono::milliseconds(20);

inline void cpu_pause() {
#if defined(__x86_64__) || defined(_M_X64)
  _mm_pause();
#endif
}
// Cada cuántos despachos se mira el reloj fuera del bucle de espera.
constexpr uint64_t kServiceEvery = 64;

double ticks_to_ms(uint64_t t) { return double(t) * 1000.0 / kTimebaseHz; }
uint64_t ms_to_ticks(double ms) { return uint64_t(ms * kTimebaseHz / 1000.0); }

// Tiempo de CPU del hilo que llama.
double thread_cpu_seconds() {
#if defined(_WIN32)
  FILETIME c, e, k, u;
  GetThreadTimes(GetCurrentThread(), &c, &e, &k, &u);
  auto v = [](FILETIME f) { return double((uint64_t(f.dwHighDateTime) << 32) | f.dwLowDateTime) / 1e7; };
  return v(k) + v(u);
#else
  timespec t{};
  clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
  return double(t.tv_sec) + double(t.tv_nsec) / 1e9;
#endif
}

// Tiempo de CPU del proceso (usuario + sistema).
double process_cpu_seconds() {
#if defined(_WIN32)
  FILETIME c, e, k, u;
  GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u);
  auto v = [](FILETIME f) { return double((uint64_t(f.dwHighDateTime) << 32) | f.dwLowDateTime) / 1e7; };
  return v(k) + v(u);
#else
  rusage r{};
  getrusage(RUSAGE_SELF, &r);
  return double(r.ru_utime.tv_sec + r.ru_stime.tv_sec) + double(r.ru_utime.tv_usec + r.ru_stime.tv_usec) / 1e6;
#endif
}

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
#if defined(_WIN32)
  // Temporizador de alta resolución (Windows 10 1803 o posterior); si no lo hay, uno normal.
  // Viven lo que el proceso: run() no vuelve.
  wait_timer_ = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
  if (!wait_timer_)
    wait_timer_ = CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);
  wake_event_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
#endif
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
  hook_index_.assign((kHooks[std::size(kHooks) - 1].address - kTextStart) / 4 + 1, 0);  // van por orden de dirección
  for (size_t i = 0; i < std::size(kHooks); ++i)
    hook_index_[(kHooks[i].address - kTextStart) / 4] = uint16_t(i + 1);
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
  disc_ = &disc;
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
  // 40,5 MHz / 1 GHz = 81 / 2000: multiplicar por la frecuencia entera desborda a los 455 s.
  static_assert(kTimebaseHz / 500000u == 81u && kTimebaseHz % 500000u == 0);
  return tb_at_origin_ + uint64_t(ns) * 81u / 2000u;
}

void Guest::set_timebase(uint64_t value) {
  const uint64_t before = timebase_now();
  tb_origin_ = std::chrono::steady_clock::now();
  tb_at_origin_ = value;
  // La rejilla de VI va en ticks de la base de tiempo: se mueve con ella para no saltar campos.
  vi_base_ += value - before;
  vi_next_ += value - before;
  ai_base_ += value - before;
  ai_next_ += value - before;
}

void Guest::run() {
  started_ = std::chrono::steady_clock::now();
  last_service_ = started_;
  // Como en Dolphin (SystemTimers.cpp, SetFakeTBStartValue): la base de tiempo arranca con la fecha,
  // en segundos desde el 1-1-2000. OSGetTime la usa para fechar las partidas. Con --semilla arranca en
  // 0, para que las pruebas se repitan.
  set_timebase(test_seed != 0 ? 0 : uint64_t(uint32_t(local_time_since_1970() - 0x386D4380)) * kTimebaseHz);
  tb_origin_ -= std::chrono::seconds(clock_test_s);
  fast_ = fast_until > 0;
  std::printf("[gatcha] arranque en %08X\n", ctx_.pc);
  std::fflush(stdout);
  for (;;) {
    step();
    if (ctx_.pc == kTestEntry)
      run_alarm_test();
    else if (ctx_.pc == kDvdTestEntry)
      run_dvd_test();
    else if (ctx_.pc == kFpuTestEntry)
      run_fpu_test();
  }
}

// Una vuelta del bucle principal. Solo aquí (y no dentro de Guest::call) se atienden las
// alarmas: entre dos despachos todo el estado está en CPUState y pc apunta a una instrucción
// entera.
void Guest::step() {
  dispatch_once();
  if (ctx_.pc == kRescheduleReturn) {
    // __OSReschedule ha vuelto sin cambiar de hilo: se retoma el contexto interrumpido
    // (DecrementerExceptionCallback, 801FFC14-801FFC18: OSLoadContext(context)).
    ctx_.gpr[3] = pending_context_;
    ctx_.pc = kOSLoadContext;
  } else if (ctx_.pc == kIdleLoop || dispatches_ % kServiceEvery == 0) {
    service_events();
  }
}

uint64_t Guest::system_time() {
  const uint64_t bias = (uint64_t(read32(0x800030D8u)) << 32) | read32(0x800030DCu);
  return timebase_now() + bias;
}

void Guest::alarm_insert(uint32_t alarm, uint64_t fire, uint32_t handler) {
  alarm_cancel(alarm);
  Alarm a{alarm, handler, fire, alarm_order_++};
  const auto at = std::upper_bound(alarms_.begin(), alarms_.end(), a, [](const Alarm& x, const Alarm& y) {
    return x.fire != y.fire ? int64_t(x.fire - y.fire) < 0 : x.order < y.order;
  });
  alarms_.insert(at, a);
}

bool Guest::alarm_cancel(uint32_t alarm) {
  const auto it = std::find_if(alarms_.begin(), alarms_.end(), [&](const Alarm& a) { return a.alarm == alarm; });
  if (it == alarms_.end())
    return false;
  alarms_.erase(it);
  return true;
}

void Guest::alarm_clear() { alarms_.clear(); }

void Guest::wake() {
#if defined(_WIN32)
  if (wake_event_) {
    SetEvent(static_cast<HANDLE>(wake_event_));
    return;
  }
#endif
  {
    std::lock_guard<std::mutex> lock(wake_mutex_);
    wake_flag_ = true;
  }
  wake_cv_.notify_one();
}

void Guest::service_events() {
  if (stop_requested.load(std::memory_order_relaxed))
    stop("ventana cerrada");
  // Paradas del host: el tiempo entre dos pasos por aquí, sin contar lo que el propio runtime ha
  // dormido, no debería pasar de unos pocos milisegundos. Si pasa del límite, la base de tiempo
  // se corre hacia delante lo que sobra: el tiempo del juego no avanza mientras el host está
  // parado (más allá del límite) y no se juntan de golpe las alarmas de todo ese rato.
  const auto host_now = std::chrono::steady_clock::now();
  const auto gap = host_now - last_service_ - slept_since_service_;
  if (gap > kStallLimit) {
    const auto lost = gap - kStallLimit;
    tb_origin_ += std::chrono::duration_cast<std::chrono::steady_clock::duration>(lost);
    ++stalls_;
    stall_total_ += lost;
  }
  last_service_ = host_now;
  slept_since_service_ = {};
  // Las órdenes de GX capturadas: se procesan aquí (órdenes enteras) y dejan los sucesos de PE.
  gx_.process();
  if (fast_ && gx_.frames_closed() >= fast_until) {
    fast_ = false;
    std::printf("[prueba] fin del avance rápido en el fotograma %" PRIu64 ", a los %.1f s\n", gx_.frames_closed(),
                std::chrono::duration<double>(std::chrono::steady_clock::now() - started_).count());
    std::fflush(stdout);
  }

  // Las alarmas solo saltan con las interrupciones del juego activadas (MSR[EE]):
  // OSDisableInterrupts las quita con mtmsr, así que se respetan las secciones críticas.
  if (!(ctx_.msr & PPC_MSR_EE))
    return;
  const uint64_t now = system_time();
  if (!alarms_.empty() && int64_t(now - alarms_.front().fire) >= 0) {
    deliver_alarm(now);
    return;
  }
  if (!dvd_queue_.empty()) {
    deliver_dvd();
    return;
  }
  if (gx_.pe_ready()) {
    deliver_pe();
    return;
  }
  if (ar_pending_) {
    deliver_ar();
    return;
  }
  if (!card_events_.empty()) {
    deliver_card();
    return;
  }
  if (card_.pending() && card_idle())
    sync_card();
  if (!dsp_events_.empty()) {
    const auto t0 = std::chrono::steady_clock::now();
    deliver_dsp();  // aquí corre el ciclo de AX entero
    ax_ms_ += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return;
  }
  if (ai_active_ && int64_t(timebase_now() - ai_next_) >= 0) {
    deliver_ai();
    return;
  }
  if (vi_active_ && int64_t(timebase_now() - vi_next_) >= 0) {
    deliver_retrace();
    return;
  }
  if (ctx_.pc == kIdleLoop && idle_sleep && read32(ctx_.gpr[13] + uint32_t(kRunQueueBits)) == 0)
    idle_wait(now);
}

// Dispara la primera alarma de la cola, como DecrementerExceptionCallback (801FFA0C) cuando salta
// el decrementador, pero sin decrementador ni excepción: desde el punto seguro del bucle.
void Guest::deliver_alarm(uint64_t now) {
  const Alarm a = alarms_.front();
  alarms_.erase(alarms_.begin());
  const uint64_t late = now - a.fire;
  ++alarms_fired_;
  late_sum_ += late;
  late_max_ = std::max(late_max_, late);
  // 801FFB14-801FFB20: el campo handler se pone a 0 antes de llamarlo.
  write32(a.alarm, 0);
  // handler(alarm, context)
  deliver_interrupt(a.handler, a.alarm, 0, true);
}

// Termina la primera lectura de disco de la cola: los datos con nod, el bloque en DVD_STATE_END
// con transferredSize y su callback(resultado, bloque), como al final de __DVDInterruptHandler
// (8020C0BC): estado, contexto de excepción (8020C33C-8020C384) y callback.
void Guest::deliver_dvd() {
  const DvdRequest r = dvd_queue_.front();
  dvd_queue_.pop_front();
  std::vector<uint8_t> data = r.data;
  const bool from_disc = data.empty();
  std::string error;
  if (from_disc) {
    const auto t0 = std::chrono::steady_clock::now();
    data.resize(r.length);
    if (!disc_ || !disc_->read(r.offset, data, error))
      stop("lectura de disco fallida: " + error);
    dvd_ms_ += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  }
  uint8_t* dst = ptr(r.addr, r.length);
  if (!dst) {
    char text[96];
    std::snprintf(text, sizeof text, "lectura de disco a una dirección fuera de MEM1: %08X, %u bytes", r.addr,
                  r.length);
    stop(text);
  }
  std::memcpy(dst, data.data(), data.size());
  ++dvd_reads_;
  dvd_bytes_ += r.length;
  if (dvd_log && !from_disc)
    std::printf("[dvd] orden %u, %u bytes a %08X\n", read32(r.block + kDvdCommand), r.length, r.addr);
  else if (dvd_log)
    std::printf("[dvd] %s +0x%" PRIX64 ", %u bytes a %08X (lectura %" PRIu64 " del mando)\n",
                disc_->name_at(r.offset).c_str(), r.offset - disc_->file_start(r.offset), r.length, r.addr,
                pad_reads_);
  write32(r.block + kDvdTransferredSize, r.length);
  write32(r.block + kDvdState, kDvdStateEnd);
  if (r.callback)
    deliver_interrupt(r.callback, r.length, r.block, false);
}

// Llama a un manejador de interrupción del SDK desde el punto seguro, sin excepción del
// procesador. Es lo que hacen el prólogo de excepción del OS, __OSDispatchInterrupt
// (80203F84-80203FA8) y los manejadores de alarma (801FFA0C) y de DI (8020C0BC):
// - el estado interrumpido va al contexto actual del OS, marcado como guardado por excepción
//   (OS_CONTEXT_STATE_EXC): así lo restaura entero OSLoadContext (80200D98-80200DAC) y
//   SelectThread no lo vuelve a guardar (802062F8-80206300);
// - OSDisableScheduler, contexto de excepción en la pila, handler, contexto de vuelta,
//   OSEnableScheduler y __OSReschedule sin anidar.
// `a1_is_context`: el segundo argumento es el contexto interrumpido (manejadores de alarma).
void Guest::deliver_interrupt(uint32_t handler, uint32_t a0, uint32_t a1, bool a1_is_context, uint32_t wake_queue) {
  run_as_interrupt(
      [&](uint32_t context) {
        if (handler != 0)
          call(handler, {a0, a1_is_context ? context : a1});
      },
      wake_queue);
}

template <typename F>
void Guest::run_as_interrupt(F&& body, uint32_t wake_queue) {
  const uint32_t context = read32(kCurrentContext);
  for (uint32_t r = 0; r < 32; ++r)
    write32(context + 4 * r, ctx_.gpr[r]);
  write32(context + kCtxCr, ctx_.cr);
  write32(context + kCtxLr, ctx_.lr);
  write32(context + kCtxCtr, ctx_.ctr);
  write32(context + kCtxXer, ctx_.xer);
  write32(context + kCtxSrr0, ctx_.pc);
  write32(context + kCtxSrr1, ctx_.msr);
  write16(context + kCtxState, uint16_t(read16(context + kCtxState) | kCtxStateExc));
  for (uint32_t i = 1; i < 8; ++i)
    write32(context + kCtxGqr + 4 * i, ctx_.gqr[i]);

  // Lo que hace el procesador al entrar en una excepción y no hace el código: sin EE.
  ctx_.msr &= ~PPC_MSR_EE;
  // Marco en la pila del hilo interrumpido, como DecrementerExceptionCallback (stwu r1,-752 y el
  // contexto de excepción en r1+24, 801FFA14 y 801FFBD8) y __DVDInterruptHandler (8020C0C8).
  const uint32_t sp = (ctx_.gpr[1] - 8u - 752u) & ~7u;
  write32(sp, ctx_.gpr[1]);
  ctx_.gpr[1] = sp;
  const uint32_t exc = sp + 24u;
  // La FPU del código interrumpido va a su contexto (cambio de FPU inmediato, 17.12): la carga
  // OSLoadContext al retomarlo, sea ahora o después de que el planificador cambie de hilo.
  save_fpu(context);

  call(kOSDisableScheduler);
  call(kOSClearContext, {exc});
  call(kOSSetCurrentContext, {exc});
  // OSSetCurrentContext quita MSR[FP] si el contexto no es el dueño de la FPU (80200CB4-80200CCC):
  // en el SDK, el primer uso de coma flotante del manejador saltaría al cambio perezoso. Aquí la
  // FPU ya está guardada, así que el manejador la usa directamente y pasa a ser su dueño.
  ctx_.msr |= PPC_MSR_FP;
  write32(kFpuContext, exc);
  body(context);
  call(kOSClearContext, {exc});
  call(kOSSetCurrentContext, {context});
  // Como el manejador de fin de dibujo (802274F4-80227500): con el contexto interrumpido ya puesto.
  if (wake_queue != 0)
    call(kOSWakeupThread, {wake_queue});
  call(kOSEnableScheduler);
  // __OSReschedule sin anidar: si cambia de hilo, ya no vuelve (OSLoadContext del otro hilo); si
  // no, vuelve a kRescheduleReturn y el bucle retoma el contexto interrumpido.
  pending_context_ = context;
  ctx_.lr = kRescheduleReturn;
  ctx_.pc = kOSReschedule;
}

// Un suceso de PE capturado en la FIFO, como sus manejadores de interrupción, sin hardware:
// - fin de dibujo (80227498): marca r13-19824 = 1, el callback de GXSetDrawDoneCallback
//   (r13-19828) en un contexto de excepción si lo hay, y OSWakeupThread de la cola de
//   GXWaitDrawDone (r13-19820). Se quita lo que toca PE (borrar la interrupción, CC00100A);
// - token (802273CC): el callback de GXSetDrawSyncCallback (r13-19832) con el token, si lo hay.
//   Se quita la lectura del token de PE (CC00100E): el token sale de la propia orden.
void Guest::deliver_pe() {
  const GxBridge::PeEvent e = gx_.pe_events.front();
  gx_.pe_events.pop_front();
  const uint32_t r13 = ctx_.gpr[13];
  if (e.draw_done) {
    ++pe_draw_done_;
    write8(r13 + uint32_t(-19824), 1);
    deliver_interrupt(read32(r13 + uint32_t(-19828)), 0, 0, false, r13 + uint32_t(-19820));
  } else {
    ++pe_tokens_;
    const uint32_t cb = read32(r13 + uint32_t(-19832));
    if (cb != 0)
      deliver_interrupt(cb, e.token, 0, false);
  }
}

// ---- ARAM (paso 8) ----
// ARStartDMA (80214F00): tipo 0 = de la RAM a ARAM, 1 = de ARAM a la RAM (r3; bit 15 del registro
// CC005028 en 80214FA4), dirección de la RAM (r4), de ARAM (r5) y longitud (r6).
void Guest::ar_dma(uint32_t type, uint32_t main, uint32_t aram, uint32_t length) {
  if (aram_.empty())
    aram_.assign(kAramSize, 0);
  if (aram >= kAramSize || length > kAramSize - aram) {
    char text[96];
    std::snprintf(text, sizeof text, "ARStartDMA fuera de ARAM: %08X + %u bytes", aram, length);
    stop(text);
  }
  uint8_t* mem = ptr(main, length);
  if (type == 0)
    std::memcpy(aram_.data() + aram, mem, length);
  else
    std::memcpy(mem, aram_.data() + aram, length);
  ++ar_pending_;
  ++ar_dmas_;
  ar_bytes_ += length;
}

ax::Memory Guest::ax_memory() {
  if (aram_.empty())
    aram_.assign(kAramSize, 0);
  return {ram_.data(), uint32_t(ram_.size()), aram_.data(), uint32_t(aram_.size())};
}

// Fin de un DMA de ARAM, como __ARHandler (80215190): quita la interrupción en el registro de
// control del DSP (802151B0-802151BC, se quita) y llama al callback (r13-20280) en el contexto de
// excepción (802151C0-802151F0).
void Guest::deliver_ar() {
  --ar_pending_;
  deliver_interrupt(read32(ctx_.gpr[13] + uint32_t(-20280)), 0, 0, false);
}

// ---- Perfil (--perfil) ----
void Guest::profile_to(const std::string& path) {
  std::thread([this, path] {
    std::ofstream out(path);
    out << "lectura,hilo,pc,lr\n";
    for (uint64_t i = 1;; ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
      const uint8_t* t = ram_.data() + 0xE4;  // OSGetCurrentThread: 800000E4
      char line[64];
      std::snprintf(line, sizeof line, "%llu,%02X%02X%02X%02X,%08X,%08X\n", static_cast<unsigned long long>(pad_reads_),
                    t[0], t[1], t[2], t[3], ctx_.pc, ctx_.lr);
      out << line;
      if (i % 500 == 0)
        out.flush();
    }
  }).detach();
}

// ---- Tarjeta de memoria (17.26) ----
void Guest::deliver_card() {
  const auto [callback, chan] = card_events_.front();
  card_events_.pop_front();
  ++card_orders_;
  if (callback != 0)
    deliver_interrupt(callback, chan, 0, false);
}

// Con una operación en curso el resultado de la ranura es -1 (CARD_RESULT_BUSY): el directorio o los
// datos pueden estar a medias y no se llevan a la carpeta.
bool Guest::card_idle() { return card_events_.empty() && read32(card_control(0) + 4u) != 0xFFFFFFFFu; }

void Guest::request_pause(bool pause) {
  {
    std::lock_guard lock(pause_mutex_);
    pause_requested_ = pause;
  }
  pause_cv_.notify_one();
}

double Guest::pause_point() {
  // Con la tarjeta ocupada o sin volcar al fichero, se intenta en el siguiente fotograma: la partida no se queda a medias.
  if (!pause_requested_.load(std::memory_order_acquire) || !card_idle() || card_.pending())
    return 0;
  const auto start = std::chrono::steady_clock::now();
  audio_out_.pause(true);
  paused_.store(true, std::memory_order_release);
  {
    std::unique_lock lock(pause_mutex_);
    while (pause_requested_ && !stop_requested.load(std::memory_order_relaxed))
      pause_cv_.wait_for(lock, std::chrono::milliseconds(50));
  }
  paused_.store(false, std::memory_order_release);
  audio_out_.pause(false);
  // Para el juego no ha pasado el tiempo: se corren el origen de su reloj y las marcas de las medidas.
  const auto lost = std::chrono::steady_clock::now() - start;
  tb_origin_ += lost;
  last_service_ += lost;
  vi_first_ += lost;
  vi_last_ += lost;
  for (auto* mark : {&work_mark_, &mark_.at})
    if (mark->time_since_epoch().count() != 0)  // 0: sin empezar
      *mark += lost;
  ++pauses_;
  pause_total_ += lost;
  return std::chrono::duration<double, std::milli>(lost).count();
}

void Guest::sync_card() {
  card_.sync();
  for (const std::string& line : card_.log())
    std::printf("[tarjeta] %s\n", line.c_str());
  std::fflush(stdout);
  card_.clear_log();
}

// ---- Audio mudo (paso 8) ----
constexpr uint64_t kAiDmaTicks = 40500000ull * 5 / 1000;  // 5 ms en ticks de la base de tiempo

void Guest::ai_dma_started() {
  if (ai_active_)
    return;
  ai_active_ = true;
  ai_base_ = timebase_now();
  ai_n_ = 1;
  ai_next_ = ai_base_ + kAiDmaTicks;
}

// Fin de un bloque de DMA de AI, como __AIDHandler (80214BD4): quita la interrupción en el registro
// de control del DSP (80214BD8-80214C00, se quita) y, en el contexto de excepción y si no está ya
// dentro (r13-20324), llama al callback de AIRegisterDMACallback (r13-20340): en la pila de AI
// (80214C80) si AIInit recibió una (r13-20336), si no directamente (80214C14-80214C58).
// Aquí, sin salida de audio, no se mezcla nada: es donde irá el mezclador nativo.
//
// Si el host se retrasa, los ciclos atrasados se entregan seguidos: cada uno son 5 ms de sonido que la
// tarjeta va a pedir igual. Más allá de kAiMaxLate se dan por perdidos.
void Guest::deliver_ai() {
  constexpr uint64_t kAiMaxLate = 10;  // ciclos: 50 ms, algo más que el colchón de salida
  ++ai_ticks_;
  ++ai_n_;
  const uint64_t due = (timebase_now() - ai_base_) / kAiDmaTicks;  // último ciclo ya vencido
  if (due >= ai_n_) {
    ++ai_late_;
    if (due - ai_n_ >= kAiMaxLate) {
      ai_skipped_ += due + 1 - ai_n_;
      ai_n_ = due + 1;
    }
  }
  ai_next_ = ai_base_ + ai_n_ * kAiDmaTicks;
  // El DMA empieza ahora con el bloque que dejó programado AIInitDMA.
  if (ai_dma_len_ == AudioOut::kBlockFrames * 4 && !fast_)
    if (const uint8_t* block = ptr(ai_dma_addr_, ai_dma_len_))
      audio_out_.push(block);
  const uint32_t r13 = ctx_.gpr[13];
  run_as_interrupt(
      [&](uint32_t) {
        const uint32_t cb = read32(r13 + uint32_t(-20340));
        if (cb == 0 || read32(r13 + uint32_t(-20324)) != 0)
          return;
        write32(r13 + uint32_t(-20324), 1);
        if (read32(r13 + uint32_t(-20336)) != 0)
          call(0x80214C80u, {cb});
        else
          call(cb);
        write32(r13 + uint32_t(-20324), 0);
      },
      0);
}

void Guest::dsp_event(DspEvent event, uint32_t task) { dsp_events_.emplace_back(event, task); }

// Lo que hace __DSPHandler (8021C8CC) con cada correo, sin el DSP: la tarea actual es r13-19916.
// - 0xDCD10000 (8021C978-8021C998): estado = 1 (en marcha) e init_cb (tarea+40);
// - 0xDCD10002 con la tarea actual afirmada (r13-19936 y r13-19932 == actual, 8021C9C0-8021CA14):
//   el correo de continuar (0xCDD10003) se quita; afirmación a 0 y res_cb (tarea+44) con la tarea.
void Guest::deliver_dsp() {
  const auto [event, task] = dsp_events_.front();
  dsp_events_.pop_front();
  ++dsp_delivered_;
  const uint32_t r13 = ctx_.gpr[13];
  run_as_interrupt(
      [&](uint32_t) {
        const uint32_t cur = read32(r13 + uint32_t(-19916));
        if (cur != task)
          stop("DSP: el suceso no es de la tarea actual");
        if (event == DspEvent::kInit) {
          write32(cur, 1);
          if (const uint32_t cb = read32(cur + 40))
            call(cb, {cur});
        } else {
          write32(r13 + uint32_t(-19932), 0);
          write32(r13 + uint32_t(-19936), 0);
          if (const uint32_t cb = read32(cur + 44))
            call(cb, {cur});
        }
      },
      0);
}

// ---- VI: retrazado vertical (docs/RUNTIME-NATIVO.md 17.14) ----
// NTSC entrelazado: 59,94 campos por segundo (60/1,001), en ticks de la base de tiempo (40,5 MHz).
constexpr uint64_t kFieldTicks = 40500000ull * 1001ull / 60000ull;  // 675675

void Guest::vi_start() {
  if (vi_active_)
    return;
  vi_active_ = true;
  vi_base_ = timebase_now();
  vi_field_ = 1;
  vi_next_ = vi_base_ + kFieldTicks;
}

// Un retrazado, como __VIRetraceHandler (80210684) en la RAM y sin el hardware:
// - 802106AC-80210724: lee y borra las interrupciones de pantalla (CC002030-CC00203C). Aquí solo hay
//   retrazados (la 0): se quita, y la rama de las otras (80210728-80210774) no se da;
// - 80210778-80210784: cuenta de retrazados (r13-20476) + 1;
// - 80210794-802107A8: callback previo (r13-20460) con la cuenta, en el contexto de excepción;
// - 802107AC-802108A4: si hay cambios pendientes de VIFlush (r13-20472), escribe en VI los
//   registros sombra marcados (bucle 802107DC-80210868, se quita) y deja en la RAM lo mismo que el
//   original: marcas a 0 (r13-20416/-20412), r13-20424 = 0, el modo nuevo en r13-20408, -20404 y
//   -20396, cambios a 0 y la llamada a 8020ADEC (SIRefreshSamplingRate);
// - 802108A8-802108C8: callback posterior (r13-20456) con la cuenta;
// - 802108CC-802108D0: OSWakeupThread de la cola de VIWaitForRetrace (r13-20468).
void Guest::deliver_retrace() {
  const auto host_now = std::chrono::steady_clock::now();
  const uint64_t tb = timebase_now();
  const double late = double(tb - vi_next_) * 1000.0 / double(kTimebaseHz);
  vi_late_sum_ += late;
  vi_late_max_ = std::max(vi_late_max_, late);
  if (vi_retraces_ > 0) {
    const double ms = std::chrono::duration<double, std::milli>(host_now - vi_last_).count();
    vi_interval_sum_ += ms;
    vi_interval_max_ = std::max(vi_interval_max_, ms);
    vi_interval_min_ = std::min(vi_interval_min_, ms);
  } else {
    vi_first_ = host_now;
    vi_first_field_ = vi_field_;
  }
  vi_last_ = host_now;
  vi_last_field_ = vi_field_;
  ++vi_retraces_;
  if (vi_retraces_ % 600 == 0)
    report_vi_drift();
  // El siguiente se calcula desde el arranque (base + n campos), no desde esta entrega: los retrasos
  // de cada espera no se acumulan. Si el host se ha retrasado más de un campo, los campos perdidos se
  // saltan (no se entregan juntos) y se sigue en la misma rejilla.
  ++vi_field_;
  if (int64_t(tb - (vi_base_ + vi_field_ * kFieldTicks)) > 0) {
    const uint64_t n = (tb - vi_base_) / kFieldTicks + 1;
    vi_skipped_ += n - vi_field_;
    vi_field_ = n;
  }
  vi_next_ = vi_base_ + vi_field_ * kFieldTicks;
  const uint32_t r13 = ctx_.gpr[13];
  const uint32_t count = read32(r13 + uint32_t(-20476)) + 1;
  write32(r13 + uint32_t(-20476), count);
  run_as_interrupt(
      [&](uint32_t) {
        if (const uint32_t pre = read32(r13 + uint32_t(-20460)))
          call(pre, {count});
        if (read32(r13 + uint32_t(-20472)) != 0) {
          if (read32(r13 + uint32_t(-20424)) == 1)
            stop("VI: cambio de modo que espera al campo siguiente (802107B8-802107CC llama a 802123B0, que lee "
                 "la línea actual de VI): sin sustituir");
          constexpr uint32_t kShadow = 0x803D7B68u;
          write32(r13 + uint32_t(-20416), 0);
          write32(r13 + uint32_t(-20412), 0);
          write32(r13 + uint32_t(-20424), 0);
          write32(r13 + uint32_t(-20408), read32(kShadow + 324));
          write32(r13 + uint32_t(-20404), read32(kShadow + 280));
          write32(r13 + uint32_t(-20396), read32(r13 + uint32_t(-20400)));
          write32(r13 + uint32_t(-20472), 0);
          call(0x8020ADECu);
        }
        if (const uint32_t post = read32(r13 + uint32_t(-20456)))
          call(post, {count});
        call(kOSWakeupThread, {r13 + uint32_t(-20468)});
      },
      0);
}

void Guest::report_vi() {
  if (card_.present()) {
    if (card_.dirty() && card_idle())
      sync_card();
    std::printf("[tarjeta] %" PRIu64 " órdenes, %zu partidas%s\n", card_orders_, card_.files(),
                card_.dirty() ? "; HAY CAMBIOS SIN GUARDAR (operación a medias o error de escritura)" : "");
  }
  if (ai_active_ || ar_dmas_ || dsp_delivered_)
    std::printf("[audio] bloques de AI (5 ms): %" PRIu64 " (entregados con retraso: %" PRIu64
                ", saltados: %" PRIu64 "); sucesos de la tarea del DSP: %" PRIu64 "; DMA de ARAM: %" PRIu64 " (%.1f MiB)\n",
                ai_ticks_, ai_late_, ai_skipped_, dsp_delivered_, ar_dmas_, double(ar_bytes_) / (1024.0 * 1024.0));
  if (ai_active_) {
    sdk::report_audio();
    audio_out_.report();
  }
  if (!vi_retraces_)
    return;
  const double n = double(vi_retraces_ > 1 ? vi_retraces_ - 1 : 1);
  std::printf("[vi] retrazados: %" PRIu64 " (saltados por retraso del host: %" PRIu64
              "); intervalo medio %.3f ms (esperado %.3f), mínimo %.3f, máximo %.3f\n",
              vi_retraces_, vi_skipped_, vi_interval_sum_ / n, 1000.0 * 1.001 / 60.0, vi_interval_min_,
              vi_interval_max_);
  std::printf("[vi] retraso de entrega sobre la rejilla: medio %.3f ms, máximo %.3f ms\n",
              vi_late_sum_ / double(vi_retraces_), vi_late_max_);
  report_vi_drift();
}

// Deriva: tiempo real entre la primera y la última entrega menos los campos que hay entre ellas
// por el periodo exacto (1001/60 ms). Con la rejilla fija no debe crecer con el tiempo.
void Guest::report_vi_drift() {
  const double real = std::chrono::duration<double, std::milli>(vi_last_ - vi_first_).count();
  const double fields = double(vi_last_field_ - vi_first_field_);
  const double expected = fields * 1000.0 * 1.001 / 60.0;
  std::printf("[vi] a los %.1f s: %.0f campos, deriva %+.3f ms (%+.4f %%), periodo medio %.4f ms\n",
              real / 1000.0, fields, real - expected, expected > 0 ? 100.0 * (real - expected) / expected : 0.0,
              fields > 0 ? real / fields : 0.0);
  std::fflush(stdout);
}

void Guest::check_copy_read(uint32_t addr, uint32_t size) {
  const uint32_t phys = addr & 0x01FFFFFFu;
  for (const auto& d : gx_.copy_dests()) {
    if (phys < d.addr + d.size && d.addr < phys + size &&
        std::find(copy_reads_warned_.begin(), copy_reads_warned_.end(), d.addr) == copy_reads_warned_.end()) {
      copy_reads_warned_.push_back(d.addr);
      std::fprintf(stderr,
                   "[gx] AVISO: la CPU invalida la caché sobre una copia de EFB a textura (%08X, %u bytes, "
                   "copiada en el fotograma %" PRIu64 "): DCInvalidateRange(%08X, %u) desde %08X. Va a leerla: "
                   "habría que devolverla con GX_AURORA_READBACK_CAPTURE_COPIES.\n",
                   0x80000000u | d.addr, d.size, d.frame, addr, size, ctx_.lr);
    }
  }
}

// Hilos del SDK vivos: cola de hilos activos (0x800000DC), con los desplazamientos de OSThread.h.
void Guest::report_threads() {
  std::printf("  hilos del SDK activos:\n");
  uint32_t t = read32(0x800000DCu);
  for (int n = 0; n < 32 && ptr(t, 0x310) != nullptr; ++n) {
    std::printf("    %08X  estado %u  suspendido %d  prioridad %d (base %d)  pila %08X  srr0 %08X\n", t,
                read16(t + 0x2C8), int(read32(t + 0x2CC)), int(read32(t + 0x2D0)), int(read32(t + 0x2D4)),
                read32(t + 0x304), read32(t + 0x198));
    t = read32(t + 0x2FC);
  }
}

void Guest::report_gx() {
  const auto& st = gx_.stats;
  std::printf("[gx] fotogramas cerrados: %" PRIu64 ", fin de dibujo: %" PRIu64 ", tokens: %" PRIu64
              ", copias a textura: %zu destinos\n",
              gx_.frames_closed(), pe_draw_done_, pe_tokens_, gx_.copy_dests().size());
  if (st.empty())
    return;
  // Sin el primero (arranque: carga de estado y display lists) si hay más.
  const size_t from = st.size() > 1 ? 1 : 0;
  double w = 0, b = 0, ob = 0, pm = 0, d = 0, pmax = 0;
  for (size_t i = from; i < st.size(); ++i) {
    w += double(st[i].writes);
    b += double(st[i].bytes);
    ob += double(st[i].out_bytes);
    d += double(st[i].draws);
    pm += st[i].process_ms;
    pmax = std::max(pmax, st[i].process_ms);
  }
  const double n = double(st.size() - from);
  std::printf("[gx] por fotograma (media de %.0f): %.0f escrituras en la FIFO, %.0f bytes, %.0f dibujos, %.0f bytes "
              "para aurora; traducción %.3f ms (máx. %.3f)\n",
              n, w / n, b / n, d / n, ob / n, pm / n, pmax);
  double ab = 0, abmax = 0;
  for (size_t i = from; i < st.size(); ++i) {
    ab += double(st[i].array_bytes);
    abmax = std::max(abmax, double(st[i].array_bytes));
  }
  std::printf("[gx] arrays de vértices por fotograma: media %.2f MiB, máximo %.2f MiB (búfer de aurora: 8 MiB); espera al hilo "
              "principal %.1f ms en total\n",
              ab / n / 1048576.0, abmax / 1048576.0, gx_.total_wait_ms);
  std::printf("[gx] aurora por fotograma: media %.3f ms, máximo %.3f ms; fines de dibujo con el fotograma a medias: "
              "%" PRIu64 "\n",
              gx_.aurora_ms_sum / n, gx_.aurora_ms_max.load(), gx_.early_done);
  const auto up = aurora::texture_upscale_stats();
  std::printf("[gx] texturas ampliadas: %u, %.1f MB; %.1f ms en total, la más lenta %.1f ms\n", up.textures,
              double(up.bytes) / 1e6, up.ms, up.max_ms);
}

// ---- Contextos y FPU ----
void Guest::save_fpu(uint32_t context) {
  write16(context + kCtxState, uint16_t(read16(context + kCtxState) | kCtxStateFpSaved));
  for (uint32_t i = 0; i < 32; ++i)
    write64(context + kCtxFpr + 8 * i, f64_bits(ctx_.fpr[i]));
  // mffs/stfd en 400: FPSCR en la mitad baja (0x194).
  write32(context + kCtxFpscr, 0);
  gxrt_fprf_sync(&ctx_);
  write32(context + kCtxFpscr + 4, ctx_.fpscr);
  // psq_st fN, 456+8N(r5), 0, 0 con GQR0 = 0 (float sin escala): ps0 y ps1 en precisión simple,
  // con las mismas conversiones que el psq_st traducido de GXRuntime.
  if (ctx_.hid2 & PPC_HID2_PSE) {
    for (uint32_t i = 0; i < 32; ++i) {
      write32(context + kCtxPsf + 8 * i, convert_to_single_ftz(f64_bits(ctx_.fpr[i])));
      write32(context + kCtxPsf + 8 * i + 4, convert_to_single_ftz(f64_bits(ctx_.ps1[i])));
    }
  }
}

void Guest::load_fpu(uint32_t context) {
  if (!(read16(context + kCtxState) & kCtxStateFpSaved))
    return;  // como __OSLoadFPUContext: sin FPSAVED no hay nada que cargar
  ctx_.fpscr = read32(context + kCtxFpscr + 4);
  ctx_.fprf_pending = 0;
  ppc_fpscr_control_updated(&ctx_);
  // psq_l (ps0 y ps1) y después lfd de los FPR, que dejan ps0 en doble precisión.
  if (ctx_.hid2 & PPC_HID2_PSE)
    for (uint32_t i = 0; i < 32; ++i)
      ctx_.ps1[i] = f64_value(convert_to_double(read32(context + kCtxPsf + 8 * i + 4)));
  for (uint32_t i = 0; i < 32; ++i)
    ctx_.fpr[i] = f64_value((uint64_t(read32(context + kCtxFpr + 8 * i)) << 32) | read32(context + kCtxFpr + 8 * i + 4));
}

// ---- Disco (paso 5) ----
void Guest::dvd_submit(uint32_t block, uint32_t command, uint64_t disc_offset, uint32_t addr, uint32_t length,
                       uint32_t callback) {
  // Campos de DVDCommandBlock como los deja DVDReadAbsAsyncPrio (8020F3A4-8020F3BC): command,
  // addr, length, offset, transferredSize = 0 y callback. El estado pasa a BUSY: la lectura está
  // en curso hasta el siguiente punto seguro.
  write32(block + kDvdCommand, command);
  write32(block + kDvdAddr, addr);
  write32(block + kDvdLength, length);
  write32(block + kDvdOffset, uint32_t(disc_offset));
  write32(block + kDvdTransferredSize, 0);
  write32(block + kDvdCallback, callback);
  write32(block + kDvdState, kDvdStateBusy);
  dvd_queue_.push_back({block, addr, length, callback, disc_offset, {}});
}

void Guest::dvd_submit_data(uint32_t block, uint32_t command, std::vector<uint8_t> data, uint32_t addr,
                            uint32_t callback) {
  const uint32_t length = uint32_t(data.size());
  dvd_submit(block, command, 0, addr, length, callback);
  dvd_queue_.back().data = std::move(data);
}

bool Guest::dvd_cancel(uint32_t block) {
  for (auto it = dvd_queue_.begin(); it != dvd_queue_.end(); ++it) {
    if (it->block == block) {
      dvd_queue_.erase(it);
      return true;
    }
  }
  return false;
}

// Bucle de espera del SDK sin nada que ejecutar: el hilo del host duerme hasta la siguiente
// alarma (o un aviso de otro hilo, o kIdleMaxWait para mirar el cierre de la ventana).
void Guest::idle_wait(uint64_t now) {
  auto wait = std::chrono::duration_cast<std::chrono::steady_clock::duration>(kIdleMaxWait);
  if (!alarms_.empty()) {
    const auto until = std::chrono::nanoseconds(int64_t(ticks_to_ms(alarms_.front().fire - now) * 1e6));
    wait = std::min(wait, std::chrono::duration_cast<std::chrono::steady_clock::duration>(until));
  }
  if (vi_active_) {
    const uint64_t tb = timebase_now();
    const int64_t left = int64_t(vi_next_ - tb);
    const auto until = std::chrono::nanoseconds(left > 0 ? int64_t(ticks_to_ms(uint64_t(left)) * 1e6) : 0);
    wait = std::min(wait, std::chrono::duration_cast<std::chrono::steady_clock::duration>(until));
  }
  if (ai_active_) {
    const int64_t left = int64_t(ai_next_ - timebase_now());
    const auto until = std::chrono::nanoseconds(left > 0 ? int64_t(ticks_to_ms(uint64_t(left)) * 1e6) : 0);
    wait = std::min(wait, std::chrono::duration_cast<std::chrono::steady_clock::duration>(until));
  }
  // Espera activa (--espera-activa): el final de las esperas de cada fotograma (el retrazado o el fin
  // de dibujo que da aurora) se pasa dando vueltas en vez de durmiendo. Las demás (AI, alarmas) duermen.
  auto spin = std::chrono::steady_clock::duration::zero();
  const bool busy = spin_wait_ms == kSpinAuto && busy_frames_ &&
                    std::chrono::steady_clock::now() - work_mark_ < std::chrono::milliseconds(100);
  if ((spin_wait_ms > 0 || busy) && !fast_) {
    const auto limit = std::chrono::duration_cast<std::chrono::steady_clock::duration>(
        std::chrono::duration<double, std::milli>(busy ? 100.0 : spin_wait_ms));
    const bool all = busy || spin_wait_ms >= 100;
    const bool retrace = vi_active_ && ticks_to_ms(uint64_t(std::max<int64_t>(0, int64_t(vi_next_ - timebase_now())))) * 1e6 <=
                                           double(std::chrono::duration_cast<std::chrono::nanoseconds>(wait).count()) + 1e3;
    if (all || retrace)
      spin = std::min(wait, limit);
    if (!all && !gx_.pe_events.empty() && pe_spun_ < limit) {  // aurora avisa cuando puede: se empieza dando vueltas
      const auto t = std::chrono::steady_clock::now();
      const auto until = t + std::min(wait, limit - pe_spun_);
      auto n = t;
      while (n < until && !gx_.pe_ready()) {
        cpu_pause();
        n = std::chrono::steady_clock::now();
      }
      pe_spun_ += n - t;
      slept_total_ += n - t;
      slept_since_service_ += n - t;
      return;
    }
    if (gx_.pe_events.empty())
      pe_spun_ = {};
  }
  wait -= spin;
  // --avance: en vez de dormir, el reloj del juego salta al siguiente suceso. Si espera a aurora
  // (fin de dibujo pendiente), se duerme de verdad hasta su aviso.
  if (fast_ && gx_.pe_events.empty()) {
    tb_origin_ -= wait;
    return;
  }
  const auto t0 = std::chrono::steady_clock::now();
  if (spin > spin.zero() && wait <= wait.zero()) {
    while (std::chrono::steady_clock::now() - t0 < spin && !gx_.pe_ready())
      cpu_pause();
  } else
#if defined(_WIN32)
  if (wait_timer_ && wake_event_) {
    // Plazo relativo en unidades de 100 ns (negativo = relativo).
    LARGE_INTEGER due;
    due.QuadPart = -std::max<int64_t>(1, std::chrono::duration_cast<std::chrono::nanoseconds>(wait).count() / 100);
    SetWaitableTimer(static_cast<HANDLE>(wait_timer_), &due, 0, nullptr, nullptr, FALSE);
    const HANDLE handles[2] = {static_cast<HANDLE>(wait_timer_), static_cast<HANDLE>(wake_event_)};
    WaitForMultipleObjects(2, handles, FALSE, INFINITE);
  } else
#endif
  {
    std::unique_lock<std::mutex> lock(wake_mutex_);
    wake_cv_.wait_for(lock, wait, [this] { return wake_flag_; });
    wake_flag_ = false;
  }
  const auto slept = std::chrono::steady_clock::now() - t0;
  slept_total_ += slept;
  slept_since_service_ += slept;
}

// Una vez por fotograma del juego (PADRead). La CPU de la Steam Deck no sube de unos 2,4 GHz si el hilo
// del juego duerme en cada espera, y así un combate no cabe en 16,7 ms; sin dormir llega a 3,5
// (docs/RUNTIME-NATIVO.md, 17.24). Solo hace falta con fotogramas cargados: los menús siguen durmiendo.
void Guest::note_frame_work(std::chrono::steady_clock::time_point now) {
  constexpr double kBusyOn = 9.0, kBusyOff = 7.0;  // ms de trabajo por fotograma
  if (work_mark_.time_since_epoch().count() != 0) {
    const double ms = std::chrono::duration<double, std::milli>(now - work_mark_ - (slept_total_ - work_slept_)).count();
    work_ms_ += (std::min(ms, 50.0) - work_ms_) / 8;
    live.work_ms = ms;
    live.sound_ms = audio_out_.level_ms();
    live.cuts = audio_out_.underruns();
    live.dropped = audio_out_.dropped();
    busy_frames_ = work_ms_ > (busy_frames_ ? kBusyOff : kBusyOn);
  }
  work_mark_ = now;
  work_slept_ = slept_total_;
}

void Guest::report_alarms() {
  if (pauses_)
    std::printf("  pausas del menú: %" PRIu64 " (%.1f s)\n", pauses_, std::chrono::duration<double>(pause_total_).count());
  if (dvd_reads_ || !dvd_queue_.empty())
    std::printf("  lecturas de disco: %" PRIu64 " (%.1f MiB); en cola: %zu\n", dvd_reads_,
                double(dvd_bytes_) / (1024.0 * 1024.0), dvd_queue_.size());
  if (!alarms_fired_ && !stalls_)
    return;
  std::printf("  alarmas disparadas: %" PRIu64 "; retraso medio %.3f ms, máximo %.3f ms\n", alarms_fired_,
              alarms_fired_ ? ticks_to_ms(late_sum_) / double(alarms_fired_) : 0.0, ticks_to_ms(late_max_));
  std::printf("  paradas del host por encima de %lld ms: %" PRIu64 " (%.1f ms descontados)\n",
              (long long)kStallLimit.count(), stalls_,
              std::chrono::duration<double, std::milli>(stall_total_).count());
}

// ---- Prueba de alarmas (--prueba-alarmas) --------------------------------------------------
//
// El arranque todavía se para en DVDInit (paso 5), antes de que el juego use alarmas o espere.
// La prueba entra ahí, con OSInit ya hecho salvo el disco, y usa el mismo camino que el juego:
// OSSetAlarm nativo, disparo en el punto seguro con la secuencia del SDK (OSDisableScheduler,
// contextos, __OSReschedule, OSLoadContext) y el bucle de espera de SelectThread (80206350).
// El manejador es una dirección que atiende el despachador (kTestHandler) y anota la hora.
void Guest::run_alarm_test() {
  std::setvbuf(stdout, nullptr, _IONBF, 0);
  const uint32_t thread = read32(0x800000E4u), context = read32(kCurrentContext);
  const uint32_t runq = read32(ctx_.gpr[13] + uint32_t(kRunQueueBits));
  std::printf("\n[prueba] hilo actual %08X, contexto %08X, RunQueueBits %08X, msr %08X, espera %s\n", thread,
              context, runq, ctx_.msr, idle_sleep ? "durmiendo" : "dando vueltas");
  if (!context || runq != 0 || !(ctx_.msr & PPC_MSR_EE))
    stop("prueba de alarmas: el OS no está como se esperaba");
  // Alarmas de la prueba en una zona libre (donde iría el apploader, que aquí no se carga).
  constexpr uint32_t kAlarms = 0x81200000u, kAlarmSize = 0x28u;
  constexpr uint32_t kOSSetAlarm = 0x801FF888u, kOSCreateAlarm = 0x801FF628u;
  auto set_alarm = [&](uint32_t i, double ms) {
    const uint32_t a = kAlarms + i * kAlarmSize;
    call(kOSCreateAlarm, {a});
    const uint64_t t = ms_to_ticks(ms);
    call(kOSSetAlarm, {a, 0, uint32_t(t >> 32), uint32_t(t), kTestHandler});
  };
  // El juego se queda en el bucle de espera; las alarmas lo interrumpen y vuelve a él.
  const uint32_t idle_pc = kIdleLoop;
  ctx_.pc = idle_pc;
  auto run_for = [&](auto done) {
    const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    // Termina de vuelta en el bucle de espera, con la alarma ya retornada (OSLoadContext).
    while (!(done() && ctx_.pc == idle_pc && (ctx_.msr & PPC_MSR_EE))) {
      step();
      if (std::chrono::steady_clock::now() > limit) {
        std::printf("[prueba] sin terminar a los 30 s: pc %08X msr %08X cola %zu disparos %zu\n", ctx_.pc, ctx_.msr,
                    alarms_.size(), test_fires_.size());
        stop("prueba de alarmas atascada");
      }
    }
  };
  auto summary = [&](const char* name, size_t from) {
    uint64_t sum = 0, mx = 0;
    size_t n = 0, burst = 0, same = 0;
    uint64_t prev = 0;
    for (size_t i = from; i < test_fires_.size(); ++i) {
      const TestFire& f = test_fires_[i];
      const uint64_t late = f.at - f.fire;
      sum += late, mx = std::max(mx, late), ++n;
      same = (i > from && f.at - prev < ms_to_ticks(1.0)) ? same + 1 : 1;
      burst = std::max(burst, same);
      prev = f.at;
    }
    std::printf("[prueba] %s: %zu alarmas, retraso medio %.3f ms, máximo %.3f ms; como mucho %zu en el mismo ms\n",
                name, n, n ? ticks_to_ms(sum) / double(n) : 0.0, ticks_to_ms(mx), burst);
  };

  // 1. Precisión: plazos de 1 ms a 2 s, varias veces.
  const double delays[] = {1, 2, 5, 10, 16.683, 33.367, 50, 100, 250, 500, 1000, 2000};
  size_t from = test_fires_.size();
  for (int round = 0; round < 3; ++round) {
    const size_t start = test_fires_.size();
    uint32_t i = 0;
    for (double d : delays)
      set_alarm(i++, d);
    run_for([&] { return test_fires_.size() - start == std::size(delays); });
  }
  summary("precisión", from);

  // 2. CPU en reposo: 5 s en el bucle de espera con una sola alarma al final.
  {
    const auto t0 = std::chrono::steady_clock::now();
    const double p0 = process_cpu_seconds(), c0 = thread_cpu_seconds();
    const size_t start = test_fires_.size();
    set_alarm(0, 5000);
    run_for([&] { return test_fires_.size() > start; });
    const double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("[prueba] reposo %.2f s: CPU del proceso %.1f %% de un núcleo, del hilo del juego %.1f %%\n", wall,
                100.0 * (process_cpu_seconds() - p0) / wall, 100.0 * (thread_cpu_seconds() - c0) / wall);
  }

  // 3. Parada del host: 20 alarmas de 10 a 200 ms y el hilo parado 500 ms antes de atenderlas.
  {
    from = test_fires_.size();
    for (uint32_t i = 0; i < 20; ++i)
      set_alarm(i, 10.0 * (i + 1));
    const uint64_t stalls0 = stalls_;
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    run_for([&] { return test_fires_.size() - from == 20; });
    summary("tras una parada de 500 ms", from);
    std::printf("[prueba] paradas detectadas: %" PRIu64 "\n", stalls_ - stalls0);
  }
  stop("prueba de alarmas terminada");
}

// ---- Prueba de disco (--prueba-disco) ------------------------------------------------------
//
// El arranque llega a GXInit (paso 7) sin leer ningún fichero: la única orden de disco, la de
// OSInit, sigue en cola porque hasta ahí las interrupciones están desactivadas. La prueba entra
// en GXInit y usa el mismo camino que el juego: DVDOpen traducido sobre la FST de la RAM,
// lecturas nativas, entrega en el punto seguro del bucle de espera del SDK y callbacks con la
// secuencia de interrupción. Compara los datos con nod.
void Guest::run_dvd_test() {
  std::setvbuf(stdout, nullptr, _IONBF, 0);
  const uint32_t runq = read32(ctx_.gpr[13] + uint32_t(kRunQueueBits));
  std::printf("\n[disco] contexto %08X, RunQueueBits %08X, msr %08X, órdenes en cola %zu\n", read32(kCurrentContext),
              runq, ctx_.msr, dvd_queue_.size());
  if (runq != 0)
    stop("prueba de disco: hay hilos listos");
  // Como al salir de OSInit con las interrupciones activadas (OSRestoreInterrupts).
  const uint32_t saved_msr = ctx_.msr;
  ctx_.msr |= PPC_MSR_EE;
  ctx_.pc = kIdleLoop;
  auto run_until = [&](auto done) {
    const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (!(done() && ctx_.pc == kIdleLoop && (ctx_.msr & PPC_MSR_EE))) {
      step();
      if (std::chrono::steady_clock::now() > limit)
        stop("prueba de disco atascada");
    }
  };
  bool all_ok = true;
  auto check = [&](bool ok, const char* what) {
    std::printf("[disco] %s: %s\n", ok ? "bien" : "MAL", what);
    all_ok &= ok;
  };

  // 1. La orden de OSInit (DVDInquiryAsync): su callback (801FED68) guarda deviceCode | 0x8000 en
  //    0x800030E6 si el bloque terminó en DVD_STATE_END.
  run_until([&] { return dvd_queue_.empty(); });
  std::printf("[disco] 0x800030E6 = %04X\n", read16(0x800030E6u));
  check(read16(0x800030E6u) == 0x8002u, "DVDInquiryAsync de OSInit: callback con el bloque terminado (8002)");

  // 2. DVDOpen traducido (8020D1EC).
  constexpr uint32_t kPath = 0x81200000u, kFile = 0x81200100u, kBuf = 0x81201000u;
  const char* name = "afs_data.afs";
  std::memcpy(ptr(kPath, 32), name, std::strlen(name) + 1);
  const uint32_t opened = call(0x8020D1ECu, {kPath, kFile});
  const uint32_t start = read32(kFile + 0x30), length = read32(kFile + 0x34);
  std::printf("[disco] DVDOpen(\"%s\") = %u, startAddr %08X, length %u\n", name, opened, start, length);
  check(opened == 1 && disc_->name_at(start) == name && disc_->file_start(start) == start,
        "DVDOpen: devuelve TRUE y apunta al fichero de la FST");

  // 3. Lecturas con DVDReadAsyncPrio (8020D4FC, nativa) en varios sitios del fichero.
  struct Read {
    uint32_t offset, size;
  };
  const Read reads[] = {{0, 0x800}, {0x10000, 0x8000}, {0x123400, 0x20000}, {length - 0x4000, 0x4000}};
  double lat_sum = 0, lat_max = 0;
  for (const Read& r : reads) {
    dvd_test_calls_.clear();
    const auto t0 = std::chrono::steady_clock::now();
    const uint32_t ok = call(0x8020D4FCu, {kFile, kBuf, r.size, r.offset, kDvdTestHandler, 2});
    const uint32_t busy = call(0x8020F7D0u, {kFile});  // DVDGetCommandBlockStatus, traducida
    run_until([&] { return !dvd_test_calls_.empty(); });
    const double lat = std::chrono::duration<double, std::milli>(dvd_test_calls_[0].at - t0).count();
    lat_sum += lat, lat_max = std::max(lat_max, lat);
    const uint32_t done = call(0x8020F7D0u, {kFile});
    std::vector<uint8_t> want(r.size);
    std::string error;
    disc_->read(uint64_t(start) + r.offset, want, error);
    const bool same = std::memcmp(ptr(kBuf, r.size), want.data(), r.size) == 0;
    std::printf("[disco] lectura +0x%X de %u bytes: devuelve %u, estado %u → %u, callback(%d, %08X), "
                "datos %s, %.3f ms\n",
                r.offset, r.size, ok, busy, done, int32_t(dvd_test_calls_[0].result), dvd_test_calls_[0].block,
                same ? "iguales a nod" : "DISTINTOS", lat);
    check(ok == 1 && busy == 1 && done == 0 && dvd_test_calls_.size() == 1 &&
              dvd_test_calls_[0].result == r.size && dvd_test_calls_[0].block == kFile && same,
          "DVDReadAsyncPrio");
  }
  std::printf("[disco] retraso hasta el callback: medio %.3f ms, máximo %.3f ms\n",
              lat_sum / double(std::size(reads)), lat_max);

  // 4. Cuatro lecturas seguidas: terminan en orden.
  {
    constexpr uint32_t kFiles = 0x81200200u;  // cuatro DVDFileInfo
    dvd_test_calls_.clear();
    for (uint32_t i = 0; i < 4; ++i) {
      call(0x8020D1ECu, {kPath, kFiles + i * 0x40});
      call(0x8020D4FCu, {kFiles + i * 0x40, kBuf + i * 0x1000, 0x1000, i * 0x1000, kDvdTestHandler, 2});
    }
    run_until([&] { return dvd_test_calls_.size() == 4; });
    bool ordered = true;
    for (uint32_t i = 0; i < 4; ++i)
      ordered &= dvd_test_calls_[i].block == kFiles + i * 0x40;
    check(ordered, "cuatro lecturas seguidas terminan en el orden en que se pidieron");
  }

  // 5. DVDCancelAsync (8020F928, nativa) de una lectura en curso: estado CANCELED, callback de la
  //    lectura con -3 (a través de cbForReadAsync) y el de la cancelación con 0.
  {
    dvd_test_calls_.clear();
    call(0x8020D4FCu, {kFile, kBuf, 0x1000, 0, kDvdTestHandler, 2});
    const uint32_t r = call(0x8020F928u, {kFile, kDvdTestHandler});
    const uint32_t state = read32(kFile + 0x0C);
    check(r == 1 && state == 10 && dvd_queue_.empty() && dvd_test_calls_.size() == 2 &&
              int32_t(dvd_test_calls_[0].result) == -3 && dvd_test_calls_[1].result == 0,
          "DVDCancelAsync: CANCELED, callback de la lectura con -3 y el de la cancelación con 0");
  }

  ctx_.msr = saved_msr;
  stop(all_ok ? "prueba de disco terminada: todo bien" : "prueba de disco terminada CON FALLOS");
}

// ---- Prueba de FPU (--prueba-fpu) ----------------------------------------------------------
//
// Dos hilos del SDK (OSCreateThread 8020645C, OSResumeThread 802068E4, OSSleepThread 80206CDC,
// OSWakeupThread 80206DC8, todos traducidos) que usan la FPU y se alternan por los dos caminos:
// - A (prioridad 10) se duerme él solo: SelectThread → OSSaveContext → OSLoadContext de B;
// - B (prioridad 12) está ocupado hasta que salta una alarma: deliver_interrupt guarda su estado
//   (EXC), el manejador despierta a A y __OSReschedule cambia a A sin OSSaveContext.
// Cada hilo pone su patrón (32 FPR en doble precisión, 32 ps1, FPSCR y GQR1-7) y, al volver a
// ejecutarse, comprueba que sigue entero y que __OSFPUContext apunta a su contexto. Los cuerpos
// de los hilos son direcciones que atiende el despachador, porque no hay código del juego que
// haga esto.
namespace {
constexpr uint32_t kFpuThreadMem = 0x81210000u;  // OSThread de A y B (0x318 cada uno)
constexpr uint32_t kFpuQueue = 0x81212000u;      // OSThreadQueue de A
constexpr uint32_t kFpuAlarmMem = 0x81212100u;   // OSAlarm de B
constexpr uint32_t kFpuStackA = 0x81220000u, kFpuStackB = 0x81230000u, kFpuStackSize = 0x8000u;
constexpr uint32_t kOSCreateThread = 0x8020645Cu, kOSResumeThread = 0x802068E4u, kOSSleepThread = 0x80206CDCu;
constexpr int kFpuRounds = 200;
}  // namespace

void Guest::fpu_set_pattern(int t, int round) {
  for (int i = 0; i < 32; ++i) {
    ctx_.fpr[i] = (t + 1) * 1000.0 + i + round / 3.0;  // no cabe en precisión simple
    ctx_.ps1[i] = double(float(-(t + 1) * 100 - i - round));
  }
  ctx_.fpscr = uint32_t(t + 1) | (round & 1 ? 0x4u : 0u);  // modo de redondeo y NI
  ctx_.fprf_pending = 0;
  ppc_fpscr_control_updated(&ctx_);
  for (int i = 1; i < 8; ++i)
    ctx_.gqr[i] = uint32_t((t + 1) << 28 | (round & 0xFFF) << 12 | i);
}

void Guest::fpu_check(int t, int round) {
  ++fpu_checks_;
  std::string bad;
  for (int i = 0; i < 32 && bad.empty(); ++i) {
    const double f = (t + 1) * 1000.0 + i + round / 3.0;
    const double p = double(float(-(t + 1) * 100 - i - round));
    if (f64_bits(ctx_.fpr[i]) != f64_bits(f))
      bad = "fpr" + std::to_string(i);
    else if (f64_bits(ctx_.ps1[i]) != f64_bits(p))
      bad = "ps1[" + std::to_string(i) + "]";
  }
  gxrt_fprf_sync(&ctx_);
  if (bad.empty() && ctx_.fpscr != (uint32_t(t + 1) | (round & 1 ? 0x4u : 0u)))
    bad = "fpscr";
  for (int i = 1; i < 8 && bad.empty(); ++i)
    if (ctx_.gqr[i] != uint32_t((t + 1) << 28 | (round & 0xFFF) << 12 | i))
      bad = "gqr" + std::to_string(i);
  if (bad.empty() && read32(kFpuContext) != read32(kCurrentContext))
    bad = "__OSFPUContext no es el contexto actual";
  if (bad.empty() && !(ctx_.msr & PPC_MSR_FP))
    bad = "MSR[FP] inactivo";
  if (!bad.empty()) {
    if (fpu_errors_++ < 5)
      std::printf("[fpu] MAL: hilo %c, vuelta %d: %s\n", 'A' + t, round, bad.c_str());
  }
}

void Guest::run_fpu_test() {
  std::setvbuf(stdout, nullptr, _IONBF, 0);
  std::printf("\n[fpu] hilo actual %08X, contexto %08X, __OSFPUContext %08X, HID2 %08X\n", read32(0x800000E4u),
              read32(kCurrentContext), read32(kFpuContext), ctx_.hid2);
  write32(kFpuQueue, 0);
  write32(kFpuQueue + 4, 0);
  call(0x801FF628u, {kFpuAlarmMem});  // OSCreateAlarm
  const uint32_t a = kFpuThreadMem, b = kFpuThreadMem + 0x400;
  const uint32_t ca = call(kOSCreateThread, {a, kFpuThreadA, 0, kFpuStackA, kFpuStackSize, 10, 0});
  const uint32_t cb = call(kOSCreateThread, {b, kFpuThreadB, 0, kFpuStackB, kFpuStackSize, 12, 0});
  if (ca != 1 || cb != 1)
    stop("prueba de FPU: OSCreateThread no devuelve TRUE");
  // Con el planificador parado, los dos pasan a listos sin cambiar de hilo todavía; después,
  // __OSReschedule (sin anidar) cambia al de más prioridad.
  call(kOSDisableScheduler);
  call(kOSResumeThread, {a});
  call(kOSResumeThread, {b});
  call(kOSEnableScheduler);
  ctx_.msr |= PPC_MSR_EE;
  fpu_started_ = std::chrono::steady_clock::now();
  ctx_.lr = kFpuMain;
  ctx_.pc = kOSReschedule;
}

void Guest::fpu_test_step() {
  const uint32_t pc = ctx_.pc;
  if (pc == kFpuMain)
    stop("prueba de FPU: ha vuelto a ejecutarse el hilo principal");
  if (pc == kFpuAlarm) {  // manejador de la alarma de B: despierta a A
    ++fpu_alarms_;
    call(kOSWakeupThread, {kFpuQueue});
    ctx_.pc = ctx_.lr;
    return;
  }
  if (pc == kFpuThreadA) {  // entrada o vuelta de OSSleepThread
    if (fpu_round_a_ >= 0)
      fpu_check(0, fpu_round_a_);
    if (++fpu_round_a_ == kFpuRounds) {
      const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - fpu_started_).count();
      std::printf("[fpu] %d vueltas en %.1f ms: %" PRIu64 " comprobaciones, %" PRIu64 " cambios por alarma (B → A), "
                  "%" PRIu64 " fallos\n",
                  kFpuRounds, ms, fpu_checks_, fpu_alarms_, fpu_errors_);
      stop(fpu_errors_ ? "prueba de FPU terminada CON FALLOS" : "prueba de FPU terminada: todo bien");
    }
    fpu_set_pattern(0, fpu_round_a_);
    ctx_.gpr[3] = kFpuQueue;
    ctx_.lr = kFpuThreadA;
    ctx_.pc = kOSSleepThread;
    return;
  }
  // Hilo B: ocupado (pc se queda aquí) hasta que lo interrumpe la alarma y vuelve.
  if (fpu_round_b_ < 0 || fpu_alarms_ != fpu_seen_b_) {
    if (fpu_round_b_ >= 0)
      fpu_check(1, fpu_round_b_);
    fpu_seen_b_ = fpu_alarms_;
    ++fpu_round_b_;
    fpu_set_pattern(1, fpu_round_b_);
    const uint64_t t = ms_to_ticks(0.5);
    call(0x801FF888u, {kFpuAlarmMem, 0, uint32_t(t >> 32), uint32_t(t), kFpuAlarm});  // OSSetAlarm
  }
}

void Guest::dispatch_once() {
  if ((dispatches_ & 0x3FF) == 0) {
    ctx_.timebase = timebase_now();
    if (stop_requested.load(std::memory_order_relaxed))
      stop("ventana cerrada");
    if (gatcha_module_reserve_total() != reserve_total_)
      report_reserve(false);
  }
  ctx_.downcount = 0;
  ++dispatches_;
  if (ctx_.pc >= kFpuThreadA && ctx_.pc <= kFpuMain && (ctx_.pc & 0xF) == 0) {
    fpu_test_step();
    return;
  }
  if (ctx_.pc == kDvdTestHandler) {  // callback de la prueba de disco: (resultado, bloque)
    dvd_test_calls_.push_back({ctx_.gpr[3], ctx_.gpr[4], std::chrono::steady_clock::now()});
    ctx_.pc = ctx_.lr;
    return;
  }
  if (ctx_.pc == kTestHandler) {  // manejador de la prueba de alarmas
    const uint32_t a = ctx_.gpr[3];
    test_fires_.push_back({a, (uint64_t(read32(a + 8)) << 32) | read32(a + 12), system_time()});
    ctx_.pc = ctx_.lr;
    return;
  }
  if (!gatcha_module_call(&ctx_, ctx_.pc))
    stop("no hay código traducido en pc");
  if (ctx_.pc == 0x80279D20u)  // CRI se queda aquí para siempre (80279D20: b 80279D20)
    stop("ADX: la posición de una voz se ha salido de su búfer (bucle de 80279D20)");
  if (ctx_.exception == PPC_EXC_FP_UNAVAILABLE) {
    fpu_unavailable();
    return;
  }
  if (ctx_.exception == PPC_EXC_SYSTEM_CALL) {
    system_call();
    return;
  }
  if (ctx_.exception)
    stop("excepción del PowerPC");
}

// FPU no disponible: el SDK apaga MSR[FP] con mtmsr (OSInit, arranque de hilos) y la enciende de
// forma perezosa en la primera instrucción de coma flotante. El manejador del SDK es
// OSSwitchFPUContext (802011FC, instalado por __OSContextInit en 80201280-80201298 para la excepción
// 7) y aquí se hace lo mismo en nativo, sin vector ni prólogo de excepción:
// - 802011FC-80201214: FP activo, también en el MSR al volver (SRR1);
// - 80201218-80201238: si __OSFPUContext no es el contexto actual, guarda la FPU en el anterior
//   (__OSSaveFPUContext, si hay) y carga la del actual (__OSLoadFPUContext); __OSFPUContext = actual;
// - 8020123C-8020127C: vuelve a la instrucción que la provocó (SRR0) con su estado.
void Guest::fpu_unavailable() {
  const uint32_t cur = read32(kCurrentContext);
  const uint32_t owner = read32(kFpuContext);
  write32(kFpuContext, cur);
  if (owner != cur) {
    if (owner)
      save_fpu(owner);
    load_fpu(cur);
  }
  ctx_.msr = ctx_.srr1 | PPC_MSR_FP;
  ctx_.pc = ctx_.srr0;
  ctx_.exception = 0;
  ++fpu_switches_;
}

// sc (PPCSync en 801FEA14 y las funciones de caché del SDK): el manejador que instala el SDK en el
// vector 0xC00 es el código de 80205D24-80205D3C, que __OSInitSystemCall (80205D44) copia a
// 0x80000C00 (80205D54-80205D90): pone el bit 3 de HID0 (ABE), isync y sync, deja HID0 como estaba
// y vuelve (rfi). Aquí, sin vector: los mismos r9 (HID0) y r10 (HID0 | 8) y vuelta a la instrucción
// siguiente con el MSR de antes. La sincronización no hace falta: la memoria del host es coherente.
void Guest::system_call() {
  const uint32_t hid0 = ppc_mfspr(&ctx_, 1008, ctx_.srr0 - 4);  // HID0 = SPR 1008
  ctx_.gpr[9] = hid0;
  ctx_.gpr[10] = hid0 | 8u;
  ctx_.msr = ctx_.srr1;
  ctx_.pc = ctx_.srr0;
  ctx_.exception = 0;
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
  report_alarms();
  report_vi();
  report_threads();
  report_gx();
  report_reserve(true);
  if (const uint32_t n = video_results[0] + video_results[1] + video_results[2]; n != 0)
    std::printf("  vídeo: %u cuadros, %u rehechos y %u mezclados; %.3f ms de media\n", n, video_results[1], video_results[2],
                video_ms / n);
  std::printf("  funciones del SDK enganchadas que se han llamado:\n");
  for (size_t i = 0; i < std::size(kHooks); ++i)
    if (hook_calls_[i])
      std::printf("    %08X %-28s paso %d  %u llamada%s\n", kHooks[i].address, kHooks[i].name, kHooks[i].step,
                  hook_calls_[i], hook_calls_[i] == 1 ? "" : "s");
  std::fflush(stdout);
  std::fflush(stderr);
  const bool closed = stop_requested.load(std::memory_order_relaxed);
  if (!closed)
    crash::report(reason.c_str());
  std::_Exit(closed ? 0 : 3);
}

// ---- Lo que pide el código traducido --------------------------------------------------------

// Entradas por la copia de reserva del módulo: cada dirección, la primera vez; al salir, cuántas de cada una.
void Guest::report_reserve(bool summary) {
  u32 address = 0, count = 0;
  if (summary) {
    std::printf("  entradas por la copia de reserva del módulo: %u\n", gatcha_module_reserve_total());
    for (u32 i = 0; gatcha_module_reserve_entry(i, &address, &count); ++i)
      std::printf("    %08X  %u\n", address, count);
    return;
  }
  reserve_total_ = gatcha_module_reserve_total();
  for (; gatcha_module_reserve_entry(reserve_seen_, &address, &count); ++reserve_seen_)
    std::printf("[módulo] entrada por la copia de reserva en %08X\n", address);
}

const SdkHook* Guest::hook_at(size_t i) { return &kHooks[i]; }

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
  if (g.fpu_test && address == 0x80224094u) {
    // --prueba-fpu: en GXInit (OSInit hecho, hilos del SDK iniciados) se pasa a la prueba.
    cpu->pc = kFpuTestEntry;
    return true;
  }
  if (g.dvd_test && address == 0x80224094u) {
    // --prueba-disco: en GXInit (OSInit y DVDInit hechos) se pasa a la prueba.
    cpu->pc = kDvdTestEntry;
    return true;
  }
  if (g.alarm_test && address == 0x8020D798u) {
    // --prueba-alarmas: en DVDInit (OSInit ya ha iniciado hilos y alarmas) se pasa a la prueba.
    cpu->pc = kTestEntry;
    return true;
  }
  if (!g.natives_[i])
    return false;  // sin sustitución todavía: se ejecuta la función traducida
  // Sustitución nativa: hace lo de la función del SDK y vuelve a quien la llamó.
  const uint32_t lr = cpu->lr;
  g.last_hook_ = 0;  // la siguiente llamada, aunque sea igual, es otra
  g.native_jumped_ = false;
  g.natives_[i](g);
  if (!g.native_jumped_)
    cpu->pc = lr;
  return true;
}

u64 Guest::on_external_read(CPUState* cpu, u32 ea, u8 size) {
  if (const sdk::Registers* r = sdk::find_registers(cpu->pc, ea))
    return r->read(from(cpu), ea);
  char text[160];
  std::snprintf(text, sizeof text, "lectura de hardware sin sustituir: %08X (%s), %u bytes", ea, hw_block(ea),
                unsigned(size));
  from(cpu).stop(text);
}

void Guest::on_external_write(CPUState* cpu, u32 ea, u64 value, u8 size) {
  Guest& g = from(cpu);
  // FIFO de GX (tubería de escritura agrupada, WPAR = 0x0C008000, GXInit 801FEAA8): al puente.
  if ((ea & 0xFFFFF000u) == 0xCC008000u) {
    g.gx_.write(value, size);
    return;
  }
  // GXInit escribe 0 en el selector de contadores de CP (CC000006) con sth r12,6(r3): sin
  // contadores de rendimiento no hace nada (aprobado: docs/RUNTIME-NATIVO.md 17.13).
  if (ea == 0xCC000006u && cpu->pc == 0x80224798u)
    return;
  if (const sdk::Registers* r = sdk::find_registers(cpu->pc, ea)) {
    r->write(g, ea, u32(value));
    return;
  }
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
  case 22:  // DEC: no existe (paso 4, alarmas nativas). Fuera del SDK, 802311AC lo lee.
    g.stop("lectura del decrementador fuera de las alarmas nativas (sin aprobar)");
    return 0;
  case 287:  // PVR del Gekko (GXRuntime, ppc_mfspr: 0x00083214)
    return 0x00083214u;
  default:
    return g.spr_[spr & 1023];
  }
}

void Guest::on_spr_write(CPUState* cpu, u16 spr, u32 value, u32) {
  Guest& g = from(cpu);
  switch (spr) {
  case 22:  // DEC: las únicas escrituras del SDK (SetTimer, 801FEA0C) son de alarmas, ya nativas.
    g.stop("escritura del decrementador fuera de las alarmas nativas (sin aprobar)");
    break;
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
