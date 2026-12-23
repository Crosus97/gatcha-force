// Contextos con cambio de FPU inmediato (docs/RUNTIME-NATIVO.md 17.12, aprobado el 24-12-2026).
//
// El SDK cambia la FPU entre hilos de forma perezosa: OSSaveContext y OSLoadContext no tocan los
// registros de coma flotante, OSSetCurrentContext quita MSR[FP] a quien no es el dueño de la FPU
// (__OSFPUContext, 0x800000D8) y el primer uso salta a la excepción "FPU no disponible", cuyo
// manejador (802011FC) guarda la FPU del dueño anterior y carga la del nuevo. Aquí no hay esa
// excepción: OSSaveContext guarda también la FPU, OSLoadContext la carga y deja MSR[FP] activo,
// y __OSFPUContext apunta siempre al contexto cuyo estado está en la FPU.
//
// OSContext (os/OSContext.h de aurora): gpr 0x000, cr 0x080, lr 0x084, ctr 0x088, xer 0x08C,
// fpr 0x090, fpscr 0x190 (mitad baja en 0x194), srr0 0x198, srr1 0x19C, state 0x1A2 (FPSAVED 1,
// EXC 2), gqr 0x1A4, psf 0x1C8.
#include "sdk.hpp"

#include "../guest.hpp"

namespace gatcha::sdk {
namespace {

constexpr uint32_t kCr = 0x80, kLr = 0x84, kCtr = 0x88, kXer = 0x8C, kSrr0 = 0x198, kSrr1 = 0x19C, kState = 0x1A2,
                   kGqr = 0x1A4;
constexpr uint16_t kStateExc = 0x02;
constexpr uint32_t kFpuContext = 0x800000D8u;
// OSDisableInterrupts (802037B4-802037C0): si se interrumpió dentro, se repite desde el principio.
constexpr uint32_t kRasBegin = 0x802037B4u, kRasEnd = 0x802037C0u;

// u32 OSSaveContext(OSContext*) — 80200CE4. Como el original: r13-r31 (stmw), GQR1-7, CR, LR
// (también como srr0), MSR como srr1, CTR, XER, r1, r2 y gpr[3] = 1, para que al retomarlo con
// OSLoadContext "vuelva" con 1; devuelve 0 (y deja r0 = 1). Además guarda la FPU y el contexto
// pasa a ser el dueño de lo que hay en ella.
void OSSaveContext(Guest& g) {
  auto& c = g.cpu();
  const uint32_t ctx = c.gpr[3];
  for (uint32_t r = 13; r < 32; ++r)
    g.write32(ctx + 4 * r, c.gpr[r]);
  for (uint32_t i = 1; i < 8; ++i)
    g.write32(ctx + kGqr + 4 * i, c.gqr[i]);
  g.write32(ctx + kCr, c.cr);
  g.write32(ctx + kLr, c.lr);
  g.write32(ctx + kSrr0, c.lr);
  g.write32(ctx + kSrr1, c.msr);
  g.write32(ctx + kCtr, c.ctr);
  g.write32(ctx + kXer, c.xer);
  g.write32(ctx + 4, c.gpr[1]);
  g.write32(ctx + 8, c.gpr[2]);
  g.write32(ctx + 12, 1);
  g.save_fpu(ctx);
  g.write32(kFpuContext, ctx);
  c.gpr[0] = 1;
  c.gpr[3] = 0;
}

// void OSLoadContext(OSContext*) — 80200D64. Como el original, que no vuelve (rfi):
// - 80200D64-80200D88: srr0 dentro de OSDisableInterrupts se lleva a su principio;
// - 80200D8C-80200DB4: r0-r2 y, con OS_CONTEXT_STATE_EXC (que se borra), r5-r31; si no, r13-r31;
// - 80200DB8-80200E0C: GQR1-7, CR, LR, CTR y XER;
// - 80200E20-80200E38: pc = srr0, MSR = srr1, r4 y por último r3.
// Además carga la FPU (si el contexto la tiene guardada), lo hace dueño de ella y deja MSR[FP]
// activo: sin excepción "FPU no disponible".
void OSLoadContext(Guest& g) {
  auto& c = g.cpu();
  const uint32_t ctx = c.gpr[3];
  const uint32_t srr0 = g.read32(ctx + kSrr0);
  if (srr0 > kRasBegin && srr0 < kRasEnd)
    g.write32(ctx + kSrr0, kRasBegin);
  c.gpr[0] = g.read32(ctx + 0);
  c.gpr[1] = g.read32(ctx + 4);
  c.gpr[2] = g.read32(ctx + 8);
  const uint16_t state = g.read16(ctx + kState);
  uint32_t first = 13;
  if (state & kStateExc) {
    g.write16(ctx + kState, uint16_t(state & ~kStateExc));
    first = 5;
  }
  for (uint32_t r = first; r < 32; ++r)
    c.gpr[r] = g.read32(ctx + 4 * r);
  for (uint32_t i = 1; i < 8; ++i)
    c.gqr[i] = g.read32(ctx + kGqr + 4 * i);
  c.cr = g.read32(ctx + kCr);
  c.lr = g.read32(ctx + kLr);
  c.ctr = g.read32(ctx + kCtr);
  c.xer = g.read32(ctx + kXer);
  g.load_fpu(ctx);
  g.write32(kFpuContext, ctx);
  c.msr = g.read32(ctx + kSrr1) | PPC_MSR_FP;
  c.gpr[4] = g.read32(ctx + 16);
  c.gpr[3] = g.read32(ctx + 12);
  g.native_jump(g.read32(ctx + kSrr0));
}

constexpr Native kNatives[] = {
    {"OSSaveContext", &OSSaveContext},
    {"OSLoadContext", &OSLoadContext},
};

}  // namespace

std::span<const Native> context_natives() { return kNatives; }

}  // namespace gatcha::sdk
