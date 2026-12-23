// Tiempo y alarmas (paso 4 del M0, docs/RUNTIME-NATIVO.md 17.10). El tiempo sale del reloj del
// host (Guest::timebase_now, a la frecuencia de la base de tiempo de la consola). Las alarmas van
// en una cola nativa, sin decrementador; el disparo lo hace Guest en el punto seguro del bucle.
//
// OSAlarm (os/OSAlarm.h de aurora): handler 0x00, tag 0x04, fire 0x08, prev 0x10, next 0x14,
// period 0x18, start 0x20. En este DOL solo OSSetAlarm (801FF8D0) y el manejador del
// decrementador (801FFB54) llaman a InsertAlarm (801FF638), y solo las funciones de alarmas
// escriben el decrementador (801FEA0C): con estas cuatro nativas la cola del SDK no se usa.
#include "sdk.hpp"

#include "../guest.hpp"

namespace gatcha::sdk {
namespace {

void set_r3_r4(Guest& g, uint64_t v) {
  g.cpu().gpr[3] = uint32_t(v >> 32);
  g.cpu().gpr[4] = uint32_t(v);
}

// OSTime OSGetTime(void) — 80207040 (mftbu/mftb/mftbu hasta que coincidan, 80207040-80207054).
// También la copia de CRI, 802A9654-802A9668 (aprobado el 21-12-2026).
void OSGetTime(Guest& g) { set_r3_r4(g, g.timebase_now()); }

// OSTick OSGetTick(void) — 80207058: mftb r3 (la mitad baja).
void OSGetTick(Guest& g) { g.cpu().gpr[3] = uint32_t(g.timebase_now()); }

// OSTime __OSGetSystemTime(void) — 80207060: OSGetTime() + el desfase de 0x800030D8 (u64),
// con las interrupciones desactivadas (80207078-8020709C).
void OSGetSystemTime(Guest& g) { set_r3_r4(g, g.system_time()); }

// void OSInitAlarm(void) — 801FF5DC. Si el manejador de la excepción 8 (decrementador) no es
// todavía DecrementerExceptionHandler (801FFC3C), vacía la cola (r13-20896 y r13-20892) y lo
// instala con __OSSetExceptionHandler (801FF424); lo compara con __OSGetExceptionHandler
// (801FF440). La entrada de la tabla queda como en el original, aunque aquí no se usa.
void OSInitAlarm(Guest& g) {
  constexpr uint32_t kDecrementerHandler = 0x801FFC3Cu;
  if (g.call(0x801FF440u, {8u}) == kDecrementerHandler)
    return;
  const uint32_t r13 = g.cpu().gpr[13];
  g.write32(r13 - 20896u, 0);
  g.write32(r13 - 20892u, 0);
  g.alarm_clear();
  g.call(0x801FF424u, {8u, kDecrementerHandler});
}

// void OSCreateAlarm(OSAlarm*) — 801FF628: handler y tag a 0.
void OSCreateAlarm(Guest& g) {
  const uint32_t a = g.cpu().gpr[3];
  g.write32(a + 0x00, 0);
  g.write32(a + 0x04, 0);
}

// void OSSetAlarm(OSAlarm*, OSTime tick, OSAlarmHandler) — 801FF888. r3 alarma, r5:r6 plazo
// (64 bits), r7 manejador. Periodo a 0 (801FF8AC-801FF8B8) y disparo en __OSGetSystemTime() +
// tick (801FF8BC-801FF8C4); InsertAlarm guarda handler y fire (801FF638).
void OSSetAlarm(Guest& g) {
  auto& c = g.cpu();
  const uint32_t a = c.gpr[3], handler = c.gpr[7];
  const uint64_t tick = (uint64_t(c.gpr[5]) << 32) | c.gpr[6];
  const uint64_t fire = g.system_time() + tick;
  g.write32(a + 0x00, handler);
  g.write64(a + 0x08, fire);
  g.write32(a + 0x10, 0);
  g.write32(a + 0x14, 0);
  g.write64(a + 0x18, 0);
  g.alarm_insert(a, fire, handler);
}

// void OSCancelAlarm(OSAlarm*) — 801FF8F0. Sin manejador no hace nada (801FF910-801FF928); si
// no, la saca de la cola y pone handler a 0 (801FF9E0-801FF9E4).
void OSCancelAlarm(Guest& g) {
  const uint32_t a = g.cpu().gpr[3];
  if (g.read32(a) == 0)
    return;
  g.alarm_cancel(a);
  g.write32(a, 0);
}

constexpr Native kNatives[] = {
    {"OSGetTime", &OSGetTime},
    {"OSGetTime_CRI", &OSGetTime},
    {"OSGetTick", &OSGetTick},
    {"__OSGetSystemTime", &OSGetSystemTime},
    {"OSInitAlarm", &OSInitAlarm},
    {"OSCreateAlarm", &OSCreateAlarm},
    {"OSSetAlarm", &OSSetAlarm},
    {"OSCancelAlarm", &OSCancelAlarm},
};

}  // namespace

std::span<const Native> alarm_natives() { return kNatives; }

}  // namespace gatcha::sdk
