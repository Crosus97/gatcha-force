// GX (paso 7 del M0, docs/RUNTIME-NATIVO.md 17.13): las órdenes que el juego escribe en la FIFO
// (0xCC008000) las captura el puente GX (runtime/src/gxbridge.cpp) y van a aurora. Aquí se
// sustituyen las funciones de GX que tocan los registros de CP, PI y PE: guardan en la RAM del
// juego lo mismo que el original y no tocan el hardware.
#include "sdk.hpp"

#include "../guest.hpp"

namespace gatcha::sdk {
namespace {

uint32_t sda(Guest& g, int32_t offset) { return g.cpu().gpr[13] + uint32_t(offset); }

// Variables de GX en el área de datos pequeños (r13), de __GXFifoInit (8022565C-80225694),
// GXSetCPUFifo y GXSetGPFifo: la FIFO de la CPU (r13-19864), la de la GPU (r13-19860) y si las
// dos son la misma (r13-19852, byte).
constexpr int32_t kCpuFifo = -19864, kGpFifo = -19860, kLinked = -19852;

// void GXSetCPUFifo(GXFifoObj*) — 80225378. Guarda la FIFO (8022539C) y, si es también la de la
// GPU, marca el enlace (802253F4); si no, lo quita (8022542C). Se quitan las escrituras a PI
// (base, final y puntero de escritura de la FIFO: CC00300C-CC003014) y a CP (__GXWriteFifoIntReset,
// __GXFifoLink, __GXWriteFifoIntEnable) y el PPCSync final.
void GXSetCPUFifo(Guest& g) {
  const uint32_t fifo = g.cpu().gpr[3];
  g.write32(sda(g, kCpuFifo), fifo);
  g.write8(sda(g, kLinked), fifo == g.read32(sda(g, kGpFifo)) ? 1 : 0);
}

// void GXSetGPFifo(GXFifoObj*) — 802254A0. Guarda la FIFO (802254D0) y la marca de enlace según
// sea la de la CPU (8022559C-802255D0). Se quitan las escrituras a CP (CC000020-CC00003A: base,
// final, marcas y punteros de la FIFO de la GPU) y la activación de la lectura.
void GXSetGPFifo(Guest& g) {
  const uint32_t fifo = g.cpu().gpr[3];
  g.write32(sda(g, kGpFifo), fifo);
  g.write8(sda(g, kLinked), fifo == g.read32(sda(g, kCpuFifo)) ? 1 : 0);
}

// void __GXPEInit(void) — 80227518. Registra los manejadores de las interrupciones de PE (18:
// token, 802273CC; 19: fin de dibujo, 80227498), inicia la cola de GXWaitDrawDone (r13-19820,
// OSInitThreadQueue 80205F04) y desenmascara las dos (nativa, no toca PI). Se quita la escritura
// al control de interrupciones de PE (CC00100A). Los manejadores no se ejecutan nunca: lo que
// hacen en la RAM lo hace el puente GX al ver las órdenes en la FIFO.
void GXPEInit(Guest& g) {
  g.call(0x80203800u, {18u, 0x802273CCu});
  g.call(0x80203800u, {19u, 0x80227498u});
  g.call(0x80205F04u, {sda(g, -19820)});
  g.call(0x80203C04u, {0x2000u});
  g.call(0x80203C04u, {0x1000u});
}

// void __GXAbort(void) — 80226E98: vacía la FIFO de la GPU y espera a que pare (PI CC003018,
// contadores de MI CC00404E/CC004050). Aquí no hay una cola de GPU que vaciar: no hace nada.
void GXAbort(Guest&) {}

// GXPoke*: escriben los registros de PE que usa el acceso directo de la CPU a la EFB (modo de Z,
// mezcla, alfa, dither…; 80227264-80227368). aurora no tiene ese acceso: no hacen nada. Si el
// juego llega a leer la EFB con la CPU, para la red de seguridad (0xC8000000).
void GXPoke(Guest&) {}

// void GXClearGPMetric(void) — 8022CAE8: borra los contadores de rendimiento de la GPU escribiendo
// 4 en el registro de borrado de CP (CC000004, bit ClearMetrics). Sin contadores, no hace nada.
// GXSetGPMetric (8022C2A0) se queda traducida: solo la llama GXInit (80225138) sin métricas, y por
// ese camino no toca el hardware (si lo tocara, para la red de seguridad).
void GXClearGPMetric(Guest&) {}

constexpr Native kNatives[] = {
    {"GXSetCPUFifo", &GXSetCPUFifo},
    {"GXSetGPFifo", &GXSetGPFifo},
    {"__GXPEInit", &GXPEInit},
    {"__GXAbort", &GXAbort},
    {"GXPokeAlphaMode", &GXPoke},
    {"GXPokeAlphaRead", &GXPoke},
    {"GXPokeAlphaUpdate", &GXPoke},
    {"GXPokeBlendMode", &GXPoke},
    {"GXPokeColorUpdate", &GXPoke},
    {"GXPokeDstAlpha", &GXPoke},
    {"GXPokeDither", &GXPoke},
    {"GXPokeZMode", &GXPoke},
    {"GXClearGPMetric", &GXClearGPMetric},
};

}  // namespace

std::span<const Native> gx_natives() { return kNatives; }

}  // namespace gatcha::sdk
