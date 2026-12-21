// SPDX-License-Identifier: GPL-3.0-or-later
// Referencia para ps_equiv.c: lo que hace hoy el código generado. Se compila contra la
// cabecera de GXRuntime SIN el parche que se prueba (make fpcheck la prepara en
// build/fpcheck/base), así que ppc_psq_load_inline/ppc_psq_store_inline son las versiones
// en línea actuales y ppc_fadds, ppc_ps_add_op & co. son las llamadas fuera de línea.
#include "core/cpu.h"

void ppc_fpscr_control_updated(CPUState* cpu);

void ref_fadds(CPUState* c, u8 d, u8 a, u8 b) { ppc_fadds(c, d, a, b); }
void ref_fsubs(CPUState* c, u8 d, u8 a, u8 b) { ppc_fsubs(c, d, a, b); }
void ref_fmuls(CPUState* c, u8 d, u8 a, u8 b) { ppc_fmuls(c, d, a, b); }
void ref_ps_add(CPUState* c, u8 d, u8 a, u8 b) { ppc_ps_add_op(c, d, a, b); }
void ref_ps_sub(CPUState* c, u8 d, u8 a, u8 b) { ppc_ps_sub_op(c, d, a, b); }
void ref_ps_mul(CPUState* c, u8 d, u8 a, u8 b) { ppc_ps_mul_op(c, d, a, b); }
bool ref_psq_load(CPUState* c, u8 f, u32 ea, bool w, u8 g, bool i, u32 cia) {
  return ppc_psq_load_inline(c, f, ea, w, g, i, cia);
}
bool ref_psq_store(CPUState* c, u8 f, u32 ea, bool w, u8 g, bool i, u32 cia) {
  return ppc_psq_store_inline(c, f, ea, w, g, i, cia);
}
// Fija el MXCSR según FPSCR (redondeo y FTZ/DAZ con NI), como hace el módulo con mtfsf.
void ref_arm_fp_mode(CPUState* c) {
  u32 f = c->fpscr;
  ppc_fpscr_control_updated(c);
  c->fpscr = f;  // ppc_fpscr_updated recalcula VX/FEX; se deja FPSCR como estaba
}
