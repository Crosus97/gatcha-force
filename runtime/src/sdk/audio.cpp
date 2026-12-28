// Audio (docs/RUNTIME-NATIVO.md 17.4 y 17.15): AI, DSP, AX y ARAM sustituidos a nivel de función. No
// hay DSP: las funciones guardan en la RAM del juego lo mismo que el original y no tocan el hardware.
// AX sigue traducido salvo su ciclo de 5 ms (__AXOutNewFrame), que mezcla en nativo (src/ax/mixer).
#include "sdk.hpp"

#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#include "../ax/mixer.hpp"
#include "../guest.hpp"

namespace gatcha::sdk {
namespace {

uint32_t sda(Guest& g, int32_t offset) { return g.cpu().gpr[13] + uint32_t(offset); }

constexpr uint32_t kOSRegisterVersion = 0x801FF5B0u;     // salto de 8021C6B4
constexpr uint32_t kOSDisableInterrupts = 0x802037B4u;   // salto de 8021C6B8
constexpr uint32_t kOSRestoreInterrupts = 0x802037DCu;   // salto de 8021C724
constexpr uint32_t kOSSetInterruptHandler = 0x80203800u; // salto de 8021C6CC
constexpr uint32_t kOSUnmaskInterrupts = 0x80203C04u;    // salto de 8021C6D4

// void DSPInit(void) — 8021C678.
// - 8021C67C-8021C6A0: mensaje de depuración (8021C87C) con la fecha de compilación;
// - 8021C6A4-8021C6AC: si ya está iniciado (r13-19944 == 1), vuelve;
// - 8021C6B0-8021C6B4: OSRegisterVersion(r13-22616);
// - 8021C6B8-8021C6D4: con interrupciones desactivadas, instala el manejador del DSP (__OS_INTERRUPT
//   DSP_DSP = 7, 8021C8CC) y desenmascara su interrupción (0x01000000);
// - 8021C6D8-8021C70C: reinicia el DSP con su registro de control (CC00500A): se quita;
// - 8021C710-8021C720: la lista de tareas a 0 (r13-19928, -19916, -19924, -19920) y la marca de
//   iniciado a 1 (r13-19944).
// Sin DSP, su interrupción no llega nunca.
void DSPInit(Guest& g) {
  constexpr uint32_t kStrings = 0x803AA140u;  // lis r3,-32709; addi r5,r3,-24256 (8021C67C-8021C684)
  g.call(0x8021C87Cu, {kStrings + 72, kStrings + 104, kStrings + 116});
  if (g.read32(sda(g, -19944)) == 1)
    return;
  g.call(kOSRegisterVersion, {g.read32(sda(g, -22616))});
  const uint32_t level = g.call(kOSDisableInterrupts);
  g.call(kOSSetInterruptHandler, {7, 0x8021C8CCu});
  g.call(kOSUnmaskInterrupts, {0x01000000u});
  for (int32_t off : {-19928, -19916, -19924, -19920})
    g.write32(sda(g, off), 0);
  g.write32(sda(g, -19944), 1);
  g.call(kOSRestoreInterrupts, {level});
}

// ---- AI ----
// Estado de AI que el original guarda en sus registros (AICR CC006C00, AIVR CC006C04) y vuelve a
// leer: aquí, en variables nativas. Valores tras AIInit (80214AC8-80214AF8): volúmenes 0, flujo
// parado, flujo a 48 kHz (AISetStreamSampleRate(1)) y DSP a 32 kHz (AISetDSPSampleRate(0)).
struct AiState {
  uint32_t dsp_rate = 0;     // AIGetDSPSampleRate: 0 = 32 kHz, 1 = 48 kHz (bit 6 de AICR invertido)
  uint32_t stream_rate = 1;  // AIGetStreamSampleRate: bit 1 de AICR
  uint32_t play = 0;         // AIGetStreamPlayState: bit 0 de AICR
  uint32_t vol_left = 0, vol_right = 0;  // AIVR bits 0-7 y 8-15
} ai;

// void AIInit(u8* stack) — 802149EC.
// - 80214A04-80214A0C: si ya está iniciado (r13-20328 == 1), vuelve;
// - 80214A10-80214A14: OSRegisterVersion(r13-22664);
// - 80214A18-80214A9C: con el reloj del bus (0x800000F8) calcula cinco tiempos y los guarda en
//   r13-20316, -20308, -20300, -20292 y -20284 (copiados aquí operación por operación);
// - 80214AB4-80214AC4: pone a 0 r13-20320, -20312, -20304, -20296 y -20288;
// - 80214AA4-80214AF8: AICR, AIVR y AISCNT, y las frecuencias de flujo y DSP: solo hardware, aquí
//   el estado nativo de arriba;
// - 80214B00-80214B10: callbacks a 0 (r13-20344, -20340) y la pila (r13-20336) = r3;
// - 80214B0C-80214B34: manejadores de AI DMA (5, 80214BD4) y de flujo de AI (8, 80214B58), y
//   desenmascara sus interrupciones (0x04000000 y 0x00800000);
// - 80214B38-80214B3C: marca de iniciado.
void AIInit(Guest& g) {
  const uint32_t stack = g.cpu().gpr[3];
  if (g.read32(sda(g, -20328)) == 1)
    return;
  g.call(kOSRegisterVersion, {g.read32(sda(g, -22664))});
  auto mulhwu = [](uint32_t a, uint32_t b) { return uint32_t((uint64_t(a) * b) >> 32); };
  const uint32_t r9 = mulhwu(0x431BDE83u, g.read32(0x800000F8u) >> 2) >> 15;
  auto t = [&](uint32_t k) { return mulhwu(0x10624DD3u, r9 * k) >> 9; };
  g.write32(sda(g, -20316), t(31524));
  g.write32(sda(g, -20308), t(42024));
  g.write32(sda(g, -20300), t(42000));
  g.write32(sda(g, -20292), t(63000));
  g.write32(sda(g, -20284), t(3000));
  for (int32_t off : {-20320, -20312, -20304, -20296, -20288})
    g.write32(sda(g, off), 0);
  ai = AiState{};
  g.write32(sda(g, -20344), 0);
  g.write32(sda(g, -20340), 0);
  g.write32(sda(g, -20336), stack);
  g.call(kOSSetInterruptHandler, {5, 0x80214BD4u});
  g.call(kOSUnmaskInterrupts, {0x04000000u});
  g.call(kOSSetInterruptHandler, {8, 0x80214B58u});
  g.call(kOSUnmaskInterrupts, {0x00800000u});
  g.write32(sda(g, -20328), 1);
}

// void AIInitDMA(u32 addr, u32 length) — 80214634: dirección y longitud del bloque de DMA en DSP
// (CC005030-CC005036). El bloque se envía a la salida en la siguiente interrupción (deliver_ai).
void AIInitDMA(Guest& g) { g.ai_set_dma(g.cpu().gpr[3], g.cpu().gpr[4]); }

// void AIStartDMA(void) — 802146BC: pone en marcha el DMA (bit 15 de CC005036). Desde aquí
// llega la interrupción de fin de bloque cada 5 ms (Guest::ai_dma_started).
void AIStartDMA(Guest& g) { g.ai_dma_started(); }

// void AISetStreamPlayState(u32) — 802146D4 y u32 AIGetStreamPlayState(void) — 802147AC: bit 0
// de AICR. Sin flujo de disco, solo el estado.
void AISetStreamPlayState(Guest& g) { ai.play = g.cpu().gpr[3] & 1; }
void AIGetStreamPlayState(Guest& g) { g.cpu().gpr[3] = ai.play; }
// void AISetDSPSampleRate(u32) — 802147BC y u32 AIGetDSPSampleRate(void) — 8021489C.
void AISetDSPSampleRate(Guest& g) { ai.dsp_rate = g.cpu().gpr[3] & 1; }
void AIGetDSPSampleRate(Guest& g) { g.cpu().gpr[3] = ai.dsp_rate; }
// u32 AIGetStreamSampleRate(void) — 80214984: bit 1 de AICR.
void AIGetStreamSampleRate(Guest& g) { g.cpu().gpr[3] = ai.stream_rate; }
// Volumen del flujo: AISetStreamVolLeft 80214994 / AIGetStreamVolLeft 802149B0 (bits 0-7 de AIVR),
// AISetStreamVolRight 802149C0 / AIGetStreamVolRight 802149DC (bits 8-15).
void AISetStreamVolLeft(Guest& g) { ai.vol_left = g.cpu().gpr[3] & 0xFF; }
void AIGetStreamVolLeft(Guest& g) { g.cpu().gpr[3] = ai.vol_left; }
void AISetStreamVolRight(Guest& g) { ai.vol_right = g.cpu().gpr[3] & 0xFF; }
void AIGetStreamVolRight(Guest& g) { g.cpu().gpr[3] = ai.vol_right; }

// ---- ARAM ----
// u32 ARInit(u32* stack, u32 entries) — 802150CC.
// - 802150EC-802150FC: si ya está iniciado (r13-20252 == 1), devuelve 0x4000;
// - 80215100-80215104: OSRegisterVersion(r13-22656);
// - 80215108-8021512C: con interrupciones desactivadas, callback de DMA a 0 (r13-20280),
//   manejador de ARAM (__OS_INTERRUPT_DSP_ARAM = 6, 80215190) y desenmascara 0x02000000;
// - 80215130-80215144: pila de bloques (r13-20256 = r3, r13-20260 = r4) y primer libre 0x4000
//   (r13-20264);
// - 80215148-80215158: refresco de ARAM (CC00501A): solo hardware, se quita;
// - 8021515C: __ARChecksize (80215208) mide la ARAM con DMA. Sin expansión (la comparación de
//   80215578 falla y salta a 802169DC) deja: r13-20272 = 0x01000000 (80215240), r13-20268 = 0
//   (80215328), r13-20276 = 0x01000000 y el tamaño en 0x800000D0 (802169DC-802169E4). Aquí los
//   mismos valores: 16 MiB, sin expansión;
// - 80215160-80215170: marca de iniciado y devuelve r13-20264.
void ARInit(Guest& g) {
  const uint32_t stack = g.cpu().gpr[3], entries = g.cpu().gpr[4];
  if (g.read32(sda(g, -20252)) == 1) {
    g.cpu().gpr[3] = 0x4000;
    return;
  }
  g.call(kOSRegisterVersion, {g.read32(sda(g, -22656))});
  const uint32_t level = g.call(kOSDisableInterrupts);
  g.write32(sda(g, -20280), 0);
  g.call(kOSSetInterruptHandler, {6, 0x80215190u});
  g.call(kOSUnmaskInterrupts, {0x02000000u});
  g.write32(sda(g, -20260), entries);
  g.write32(sda(g, -20264), 0x4000);
  g.write32(sda(g, -20256), stack);
  g.write32(sda(g, -20272), Guest::kAramSize);
  g.write32(sda(g, -20268), 0);
  g.write32(sda(g, -20276), Guest::kAramSize);
  g.write32(0x800000D0u, Guest::kAramSize);
  g.write32(sda(g, -20252), 1);
  g.call(kOSRestoreInterrupts, {level});
  g.cpu().gpr[3] = g.read32(sda(g, -20264));
}

// void ARStartDMA(u32 type, u32 mainmem, u32 aram, u32 length) — 80214F00: escribe las dos
// direcciones, el sentido y la longitud en los registros de DMA de ARAM (CC005020-CC00502A). Aquí
// la copia se hace en el host y el fin llega en el siguiente punto seguro (Guest::ar_dma).
void ARStartDMA(Guest& g) {
  const auto& r = g.cpu().gpr;
  g.ar_dma(r[3], r[4], r[5], r[6]);
}

// ---- Tareas del DSP, sin DSP ----
// Los correos con el DSP no existen: el buzón hacia el DSP está siempre libre, nunca hay correo del
// DSP y lo que se le envía se descarta. DSPCheckMailToDSP 8021C62C (bit 15 de CC005000),
// DSPCheckMailFromDSP 8021C63C (bit 15 de CC005004), DSPReadMailFromDSP 8021C64C (CC005004-6) y
// DSPSendMailToDSP 8021C664 (CC005000-2).
void DSPCheckMailToDSP(Guest& g) { g.cpu().gpr[3] = 0; }
void DSPCheckMailFromDSP(Guest& g) { g.cpu().gpr[3] = 0; }
void DSPReadMailFromDSP(Guest& g) { g.stop("DSPReadMailFromDSP sin correo del DSP (no hay DSP)"); }
void DSPSendMailToDSP(Guest&) {}

constexpr uint32_t kDspInsertTask = 0x8021D01Cu;  // salto de 8021C768

// DSPTaskInfo* DSPAddTask(DSPTaskInfo*) — 8021C744. Con interrupciones desactivadas mete la tarea
// en la lista (__DSP_insert_task, 8021C768), estado 0 y flags 1 (8021C76C-8021C77C); si es la
// primera de la lista (r13-19920), __DSP_boot_task (8021CE90) carga su código en el DSP por correo
// (8021C784-8021C794). Aquí no hay arranque: la tarea "arranca" al momento y en el siguiente punto
// seguro llega lo que haría __DSPHandler con su correo de iniciada (init_cb).
void DSPAddTask(Guest& g) {
  const uint32_t task = g.cpu().gpr[3];
  const uint32_t level = g.call(kOSDisableInterrupts);
  g.call(kDspInsertTask, {task});
  g.write32(task + 0, 0);
  g.write32(task + 8, 1);
  g.call(kOSRestoreInterrupts, {level});
  if (task == g.read32(sda(g, -19920)))
    g.dsp_event(Guest::DspEvent::kInit, task);
  g.cpu().gpr[3] = task;
}

// DSPTaskInfo* DSPAssertTask(DSPTaskInfo*) — 8021C7B4. Si es la tarea actual (r13-19916), la marca
// como afirmada (r13-19932 = tarea, r13-19936 = 1, 8021C7E0-8021C7F4) y la devuelve: el DSP cede al
// acabar su trabajo y __DSPHandler llama a res_cb. Aquí cede al momento (Guest::dsp_event). La otra
// rama (otra tarea con más prioridad, que interrumpe al DSP por CC00500A) no se usa con una sola
// tarea: si llega, para.
void DSPAssertTask(Guest& g) {
  const uint32_t task = g.cpu().gpr[3];
  const uint32_t level = g.call(kOSDisableInterrupts);
  if (g.read32(sda(g, -19916)) != task)
    g.stop("DSPAssertTask con una tarea que no es la actual: sin sustituir");
  g.write32(sda(g, -19932), task);
  g.write32(sda(g, -19936), 1);
  g.call(kOSRestoreInterrupts, {level});
  g.dsp_event(Guest::DspEvent::kYield, task);
  g.cpu().gpr[3] = task;
}

// ---- AX ----
ax::Mixer mixer;
struct AxStats {
  uint64_t frames = 0, loud = 0;  // ciclos mezclados y ciclos con alguna muestra distinta de cero
} ax_stats;

// Lo que el juego pide y no está hecho: un aviso la primera vez, y el sonido sigue sin ese efecto.
std::map<std::string, uint64_t> ax_missing;  // ciclos en que se ha pedido
void ax_warn(const std::string& what) {
  if (++ax_missing[what] > 1)
    return;
  std::printf("[audio] aviso: el juego pide %s, sin hacer: sigue sonando sin eso (ciclo %" PRIu64 ")\n", what.c_str(),
              ax_stats.frames);
  std::fflush(stdout);
}

// --prueba-ax: activa en la RAM lo que el juego no usa, desde los 20 s, para comprobar que solo avisa.
void ax_force(Guest& g, uint32_t voices) {
  if (g.ax_test.empty() || ax_stats.frames < 4000)
    return;
  const auto on = [&](const char* name) { return g.ax_test.find(name) != std::string::npos; };
  if (on("dolby"))
    g.write32(sda(g, -0x4EA0), 2);
  if (on("aux"))
    g.write32(sda(g, -0x4EE8), 0x80217300u);  // un callback que solo escribe en lo que recibe: __AXGetAuxAInput
  for (uint32_t n = 0; voices != 0 && n < ax::kVoices; ++n, voices = g.read32(voices)) {
    if (on("itd"))
      g.write16(voices + 0x36, 1);
    if (on("cambios") && ax_stats.frames % 200 == 0) {  // un cambio programado en una dirección que no existe
      g.write16(voices + 0x44, 1);
      g.write32(voices + 0x4E, 0x10000000u);
    }
  }
}

// void __AXOutNewFrame(u32 lessDspCycles) — 80217DD8: el ciclo de 5 ms de AX. El original manda al
// DSP la lista de órdenes que construyó al final del ciclo anterior; aquí no hay lista ni correos:
// el mezclador lee las voces en el mismo punto. En orden:
// - 80217DF8-80217E00: hora de inicio en el perfil (AXPROFILE, 803DB100 + 0x4A50);
// - 80217E08-80217E0C: __AXSyncPBs(r3) pasa los cambios del juego a los bloques de voz, y
//   __AXPrintStudio deja los valores iniciales de los canales. Traducidas;
// - 80217E10-80217E40: __AXGetCommandListAddress y los dos correos: se quitan. En su lugar, la mezcla;
// - 80217E44-80217E8C: __AXServiceCallbackStack (voces liberadas), __AXProcessAux (canales
//   auxiliares, sin callbacks registrados) y el callback de AXRegisterCallback (r13-0x4E80), con
//   sus horas. Traducidas;
// - 80217E90-80217EA0: __AXNextFrame construye la lista siguiente: se quita. Lo único suyo que usa
//   el resto de AX es el coste de la lista en ciclos del DSP (r13-0x4EA8), con el que __AXSyncPBs
//   decide cuántas voces caben: se calcula igual;
// - 80217EA4-80217EFC: siguiente búfer (r13-0x4E98, de 2 o de 3 según r13-0x4E68) y AIInitDMA;
// - 80217F00-80217F74: hora final, número de voces y copia del perfil si el juego lo pidió.
void AXOutNewFrame(Guest& g) {
  constexpr uint32_t kOutput = 0x803DB100u;  // lis r4,-32706; addi r31,r4,-20224 (80217DDC-80217DEC)
  constexpr uint32_t kSurround = kOutput + 0x780, kProfile = kOutput + 0x4A50;
  constexpr uint32_t kBlock = 0x280;  // 640 bytes: 5 ms a 32 kHz en estéreo de 16 bits
  auto now_to = [&](uint32_t offset) {
    const uint32_t hi = g.call(0x80207040u);  // OSGetTime: r3 parte alta, r4 parte baja
    g.write32(kProfile + offset, hi);
    g.write32(kProfile + offset + 4, g.cpu().gpr[4]);
  };
  const uint32_t less_cycles = g.cpu().gpr[3];
  now_to(0x00);
  g.call(0x80219168u, {less_cycles});  // __AXSyncPBs
  g.call(0x8021855Cu);                 // __AXPrintStudio

  const uint32_t voices = g.call(0x802193E0u);  // __AXGetPBs
  ax_force(g, voices);
  // Lo que el juego puede activar y el mezclador no hace. Con Dolby se mezcla en estéreo; de los canales
  // auxiliares falta lo que vuelve de sus callbacks (reverberación, eco), y las voces suenan sin efecto.
  const uint32_t mode = g.read32(sda(g, -0x4EA0));  // AXSetMode (80217DC4)
  if (mode != 0)
    ax_warn(mode == 1 ? "modo Dolby Surround" : "modo Dolby Pro Logic II");
  if (g.read32(sda(g, -0x4EE8)) != 0 || g.read32(sda(g, -0x4EE4)) != 0)
    ax_warn("canales auxiliares");

  // El búfer que nombraba la lista del ciclo anterior: el previo a r13-0x4E98 (80217E90-80217EDC;
  // la primera, en __AXOutInit, 802184A8-802184CC).
  const bool three = g.read32(sda(g, -0x4E68)) == 1;
  const uint32_t buffers = three ? 3 : 2, index = g.read32(sda(g, -0x4E98));
  const bool compressor = g.read32(sda(g, -0x4EA4)) != 0;
  ax::Frame frame;
  frame.studio = g.call(0x80218550u);  // __AXGetStudio
  frame.voices = voices;
  frame.surround = kSurround;
  frame.output = kOutput + (index + buffers - 1) % buffers * kBlock;
  frame.compressor = compressor;       // 80217C40-80217CBC: umbral, pasos y tabla
  frame.threshold = 0x8000;
  frame.release = 10;
  frame.ramps = 0x803A5C80u;
  if (const ax::Missing missing = mixer.mix(g.ax_memory(), frame); missing != ax::Missing::kNone)
    ax_warn(ax::missing_text(missing));
  ++ax_stats.frames;
  uint8_t* out = g.ptr(frame.output, kBlock);
  if (!mixer.output())
    std::memset(out, 0, kBlock);  // silencio, y no lo que quedara del ciclo anterior
  for (uint32_t i = 0; i < kBlock; ++i)
    if (out[i] != 0) {
      ++ax_stats.loud;
      break;
    }

  g.call(0x80216E20u);  // __AXServiceCallbackStack
  now_to(0x08);
  g.call(0x80217458u);  // __AXProcessAux
  now_to(0x10);
  now_to(0x18);
  if (const uint32_t callback = g.read32(sda(g, -0x4E80)))
    g.call(callback);
  now_to(0x20);

  // Coste de la lista (__AXNextFrame): base 802176F8, canales 80217774, envolvente 802177E0,
  // compresor 80217CCC, salida 80217D58 y fin 80217D74. Sin auxiliares ni Dolby.
  g.write32(sda(g, -0x4EA8), 0x1A9 + 0x2E44 + 0x546 + (compressor ? 0xBB8 : 0) + 0x2710 + 2);

  const uint32_t next = (index + 1) % buffers;
  g.write32(sda(g, -0x4E98), next);
  if (!three)
    g.call(0x80214634u, {kOutput + next * kBlock, kBlock});  // AIInitDMA
  now_to(0x28);
  g.write32(kProfile + 0x30, g.call(0x80218A14u));    // __AXGetNumVoices
  if (const uint32_t copy = g.call(0x80219DA4u))      // __AXGetCurrentProfile
    for (uint32_t i = 0; i < 7 * 8; i += 4)
      g.write32(copy + i, g.read32(kProfile + i));
}

constexpr Native kNatives[] = {
    {"__AXOutNewFrame", &AXOutNewFrame},
    {"DSPCheckMailToDSP", &DSPCheckMailToDSP},
    {"DSPCheckMailFromDSP", &DSPCheckMailFromDSP},
    {"DSPReadMailFromDSP", &DSPReadMailFromDSP},
    {"DSPSendMailToDSP", &DSPSendMailToDSP},
    {"DSPAddTask", &DSPAddTask},
    {"DSPAssertTask", &DSPAssertTask},
    {"ARInit", &ARInit},
    {"ARStartDMA", &ARStartDMA},
    {"DSPInit", &DSPInit},
    {"AIInit", &AIInit},
    {"AIInitDMA", &AIInitDMA},
    {"AIStartDMA", &AIStartDMA},
    {"AISetStreamPlayState", &AISetStreamPlayState},
    {"AIGetStreamPlayState", &AIGetStreamPlayState},
    {"AISetDSPSampleRate", &AISetDSPSampleRate},
    {"AIGetDSPSampleRate", &AIGetDSPSampleRate},
    {"AIGetStreamSampleRate", &AIGetStreamSampleRate},
    {"AISetStreamVolLeft", &AISetStreamVolLeft},
    {"AIGetStreamVolLeft", &AIGetStreamVolLeft},
    {"AISetStreamVolRight", &AISetStreamVolRight},
    {"AIGetStreamVolRight", &AIGetStreamVolRight},
};

}  // namespace

std::span<const Native> audio_natives() { return kNatives; }

void report_audio() {
  std::printf("  AX: %" PRIu64 " ciclos mezclados, %" PRIu64 " con sonido\n", ax_stats.frames, ax_stats.loud);
  for (const auto& [what, cycles] : ax_missing)
    std::printf("  AX sin hacer: %s, en %" PRIu64 " ciclos\n", what.c_str(), cycles);
}

}  // namespace gatcha::sdk
