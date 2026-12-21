// SPDX-License-Identifier: GPL-3.0-or-later
// Prueba de equivalencia bit a bit del parche patches/DolRecomp/GXRuntime/0002
// (paired single y simple precisión en línea) contra lo que hace hoy el código generado:
// las psq_l/psq_st en línea de la cabecera actual y las llamadas fuera de línea a
// ppc_fadds, ppc_ps_add_op & co. (cpu.c y cpu_interpreter_float.c no cambian).
//
// Este fichero incluye core/cpu.h con las macros del parche: ppc_ps_add_op & co. son aquí
// las versiones nuevas, como en el código generado. Las de referencia se llaman a través
// de ref.c, compilado contra la cabecera sin el parche (la actual). Cada caso parte de dos copias
// idénticas del estado (CPUState y RAM), aplica la nueva a una y la de referencia a la otra,
// y compara el estado entero (registros, FPSCR, excepciones) y la RAM, byte a byte.
//
// Compilar y ejecutar: make fpcheck (mismas opciones que el módulo).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "core/cpu.h"

void ref_fadds(CPUState*, u8, u8, u8);
void ref_fsubs(CPUState*, u8, u8, u8);
void ref_fmuls(CPUState*, u8, u8, u8);
void ref_ps_add(CPUState*, u8, u8, u8);
void ref_ps_sub(CPUState*, u8, u8, u8);
void ref_ps_mul(CPUState*, u8, u8, u8);
bool ref_psq_load(CPUState*, u8, u32, bool, u8, bool, u32);
bool ref_psq_store(CPUState*, u8, u32, bool, u8, bool, u32);
void ref_arm_fp_mode(CPUState*);

#define RAM_SIZE 0x10000u
static u8 ram_a[RAM_SIZE], ram_b[RAM_SIZE];
static CPUState sa, sb;

static uint64_t rng = 0x9E3779B97F4A7C15ull;
static uint64_t rnd(void) {  // xorshift64*
  rng ^= rng >> 12; rng ^= rng << 25; rng ^= rng >> 27;
  return rng * 0x2545F4914F6CDD1Dull;
}

static f64 dv(u64 b) { f64 v; memcpy(&v, &b, 8); return v; }
static u64 db(f64 v) { u64 b; memcpy(&b, &v, 8); return b; }

// Valores especiales, en bits de f64.
static const u64 SPECIAL[] = {
  0x0000000000000000ull, 0x8000000000000000ull,                  // ±0
  0x0000000000000001ull, 0x800FFFFFFFFFFFFFull, 0x0008000000000000ull,  // desnormales f64
  0x36A0000000000000ull, 0xB6A0000000000000ull,                  // 2^-149 (mín. desnormal f32)
  0x380FFFFFE0000000ull, 0x3810000000000000ull, 0xB810000000000000ull,  // en torno al mín. normal f32
  0x37F0000000000000ull, 0x3800000000000000ull,                  // desnormales f32 en f64
  0x47EFFFFFE0000000ull, 0xC7EFFFFFE0000000ull,                  // máx. f32
  0x47EFFFFFF0000000ull, 0x47F0000000000000ull,                  // desborda f32
  0x7FEFFFFFFFFFFFFFull, 0xFFEFFFFFFFFFFFFFull,                  // máx. f64 (25 bits redondea a inf)
  0x7FF0000000000000ull, 0xFFF0000000000000ull,                  // ±inf
  0x7FF8000000000000ull, 0xFFF8000000000001ull,                  // qNaN
  0x7FF0000000000001ull, 0x7FF4000000000000ull, 0xFFF0000000000123ull,  // sNaN
  0x3FF0000000000000ull, 0xBFF0000000000000ull, 0x3FE0000000000000ull,  // ±1, 0.5
  0x3FF0000008000000ull, 0x3FF0000007FFFFFFull, 0x3FF0000018000000ull,  // bits de redondeo a 25
  0x3FF0000010000000ull, 0x3FF00000F0000000ull, 0x400FFFFFF8000000ull,
  0x4060000000000000ull, 0xC060000000000000ull, 0x406FE00000000000ull,  // 128, -128, 255
  0x40EFFFE000000000ull, 0x40DFFFC000000000ull, 0xC0E0000000000000ull,  // 65535, 32767, -32768
  0x406FF00000000000ull, 0x40EFFFF000000000ull, 0x3FDFFFFFFFFFFFFFull,  // 255.5, 65535.5, 0.4999
  0x41E0000000000000ull, 0xC1E0000000000000ull,                  // ±2^31
};
#define NSPECIAL (sizeof(SPECIAL) / sizeof(SPECIAL[0]))

static f64 pick_value(void) {
  switch (rnd() % 6) {
  case 0: case 1: return dv(SPECIAL[rnd() % NSPECIAL]);
  case 2: { u32 b = (u32)rnd(); f32 f; memcpy(&f, &b, 4); return (f64)f; }  // f32 cualquiera
  case 3: return dv(rnd());                                                 // f64 cualquiera
  case 4: return (f64)(int32_t)(rnd() % 140000) - 70000.0 + (f64)(rnd() % 8) / 8.0;
  default: { f32 f = (f32)((int32_t)(rnd() % 2000001) - 1000000) / 4096.0f; return (f64)f; }
  }
}

static void random_state(void) {
  memset(&sa, 0, sizeof sa);
  for (int i = 0; i < 32; i++) { sa.fpr[i] = pick_value(); sa.ps1[i] = pick_value(); sa.gpr[i] = (u32)rnd(); }
  // FPSCR: modo de redondeo, NI, bits de habilitación y bits pegajosos al azar.
  u32 f = (u32)rnd();
  if (rnd() % 4) f &= ~0x000000F8u;  // casi siempre sin excepciones habilitadas, como el juego
  sa.fpscr = f & ~0x00000700u;       // FPSCR[21-23] reservados
  sa.hid2 = (rnd() % 8) ? PPC_HID2_LSQE : 0u;
  for (int i = 0; i < 8; i++) sa.gqr[i] = (u32)rnd() & 0x3F073F07u;
  sa.ram = ram_a; sa.ram_size = RAM_SIZE;
  for (u32 i = 0; i < RAM_SIZE; i += 8) { u64 v = rnd(); memcpy(ram_a + i, &v, 8); }
  memcpy(ram_b, ram_a, RAM_SIZE);
  sb = sa; sb.ram = ram_b;
  ref_arm_fp_mode(&sa);  // MXCSR según FPSCR (redondeo, FTZ/DAZ), igual para las dos
}

static long fails = 0;
static int compare(const char* what, long n) {
  CPUState x = sa, y = sb;
  x.ram = y.ram = NULL;
  int bad = memcmp(&x, &y, sizeof x) != 0 || memcmp(ram_a, ram_b, RAM_SIZE) != 0;
  if (bad && fails++ < 10) {
    fprintf(stderr, "DIFERENCIA en %s, caso %ld\n", what, n);
    for (int i = 0; i < 32; i++)
      if (db(x.fpr[i]) != db(y.fpr[i]) || db(x.ps1[i]) != db(y.ps1[i]))
        fprintf(stderr, "  f%d: nueva %016llx %016llx, ref %016llx %016llx\n", i,
                (unsigned long long)db(x.fpr[i]), (unsigned long long)db(x.ps1[i]),
                (unsigned long long)db(y.fpr[i]), (unsigned long long)db(y.ps1[i]));
    if (x.fpscr != y.fpscr) fprintf(stderr, "  fpscr: nueva %08x, ref %08x\n", x.fpscr, y.fpscr);
    for (u32 i = 0; i < RAM_SIZE; i++)
      if (ram_a[i] != ram_b[i]) fprintf(stderr, "  ram[%04x]: nueva %02x, ref %02x\n", i, ram_a[i], ram_b[i]);
    if (memcmp(&x, &y, sizeof x)) {
      const u8 *p = (const u8*)&x, *q = (const u8*)&y;
      for (size_t i = 0; i < sizeof x; i++)
        if (p[i] != q[i]) { fprintf(stderr, "  CPUState+%zu difiere\n", i); break; }
    }
  }
  return bad;
}

// Barrido exhaustivo de psq_l/psq_st con tipos enteros (4-7), sin azar:
//  - carga: todos los valores crudos (256 o 65536) con las 64 escalas;
//  - almacenamiento: 2^24 patrones f32 (los 24 bits altos de cada f32 posible, con bits
//    bajos variables) por tipo y escala, en los cuatro modos de redondeo con NI 0 y 1
//    (el modo se rota por escala para que el barrido no tarde horas).
static void sweep(void) {
  long nl = 0, ns = 0;
  memset(&sa, 0, sizeof sa);
  sa.ram = ram_a; sa.ram_size = RAM_SIZE; sa.hid2 = PPC_HID2_LSQE;
  for (u32 type = 4; type < 8; type++)
    for (u32 scale = 0; scale < 64; scale++) {
      u32 lim = (type & 1) ? 65536u : 256u, size = (type & 1) ? 2u : 1u;
      sa.fpscr = (scale & 3u) | ((scale & 4u) ? 4u : 0u);  // RN y NI
      sb = sa; sb.ram = ram_b;
      ref_arm_fp_mode(&sa);
      sa.gqr[0] = sb.gqr[0] = (scale << 24) | (type << 16) | (scale << 8) | type;
      for (u32 raw = 0; raw < lim; raw++) {
        if (size == 2) { ram_a[0] = ram_b[0] = (u8)(raw >> 8); ram_a[1] = ram_b[1] = (u8)raw; }
        else ram_a[0] = ram_b[0] = (u8)raw;
        ppc_psq_load_inline(&sa, 1, 0x80000000u, true, 0, false, 0);
        ref_psq_load(&sb, 1, 0x80000000u, true, 0, false, 0);
        if (db(sa.fpr[1]) != db(sb.fpr[1]) || db(sa.ps1[1]) != db(sb.ps1[1])) {
          if (fails++ < 10) fprintf(stderr, "barrido psq_l: tipo %u escala %u crudo %u\n", type, scale, raw);
        }
        nl++;
      }
      for (u32 hi = 0; hi < (1u << 24); hi++) {
        u32 bits = (hi << 8) | ((hi * 0x9E37u) & 0xFFu);
        f32 f; memcpy(&f, &bits, 4);
        sa.fpr[1] = sb.fpr[1] = (f64)f;
        ppc_psq_store_inline(&sa, 1, 0x80000000u, true, 0, false, 0);
        ref_psq_store(&sb, 1, 0x80000000u, true, 0, false, 0);
        if (memcmp(ram_a, ram_b, 2) != 0) {
          if (fails++ < 10) fprintf(stderr, "barrido psq_st: tipo %u escala %u f32 %08x\n", type, scale, bits);
        }
        ns++;
      }
    }
  printf("barrido psq_l %ld casos, psq_st %ld casos\n", nl, ns);
}

int main(int argc, char** argv) {
  long N = argc > 1 ? atol(argv[1]) : 2000000;
  static const char* names[] = {"fadds", "fsubs", "fmuls", "ps_add", "ps_sub", "ps_mul"};
  long count[6] = {0};
  for (long n = 0; n < N; n++) {
    random_state();
    int op = (int)(rnd() % 6);
    u8 d = rnd() % 32, a = rnd() % 32, b = rnd() % 32;
    if (rnd() % 4 == 0) d = a;      // solapamientos
    if (rnd() % 8 == 0) b = a;
    switch (op) {
    case 0: ppc_fadds(&sa, d, a, b); ref_fadds(&sb, d, a, b); break;
    case 1: ppc_fsubs(&sa, d, a, b); ref_fsubs(&sb, d, a, b); break;
    case 2: ppc_fmuls(&sa, d, a, b); ref_fmuls(&sb, d, a, b); break;
    case 3: ppc_ps_add_op(&sa, d, a, b); ref_ps_add(&sb, d, a, b); break;
    case 4: ppc_ps_sub_op(&sa, d, a, b); ref_ps_sub(&sb, d, a, b); break;
    default: ppc_ps_mul_op(&sa, d, a, b); ref_ps_mul(&sb, d, a, b); break;
    }
    count[op]++;
    compare(names[op], n);
  }
  for (int i = 0; i < 6; i++) printf("%-7s %ld casos\n", names[i], count[i]);

  // psq_l / psq_st: todos los tipos (0-7) y escalas (64) de GQR, W, indexado y LSQE, con
  // valores especiales y de saturación en los registros y bytes al azar en memoria.
  long ql = 0, qs = 0;
  for (u32 type = 0; type < 8; type++)
    for (u32 scale = 0; scale < 64; scale++)
      for (int k = 0; k < 600; k++) {
        random_state();
        u8 gi = rnd() % 8, fr = rnd() % 32;
        bool w = rnd() & 1, indexed = (rnd() % 4) == 0;
        sa.gqr[gi] = sb.gqr[gi] = (scale << 24) | (type << 16) | (scale << 8) | type;
        u32 ea;
        switch (rnd() % 8) {
        case 0: ea = 0x90001000u + (u32)(rnd() % 64); break;            // fuera de la RAM
        case 1: ea = 0x80000000u + RAM_SIZE - 1 - (u32)(rnd() % 8); break;  // borde de la RAM
        case 2: ea = 0xC0000000u + (u32)(rnd() % (RAM_SIZE - 16)); break;   // espejo sin caché
        default: ea = 0x80000000u + (u32)(rnd() % (RAM_SIZE - 16)); break;
        }
        if (k & 1) {
          bool r1 = ppc_psq_load_inline(&sa, fr, ea, w, gi, indexed, 0x80001234u);
          bool r2 = ref_psq_load(&sb, fr, ea, w, gi, indexed, 0x80001234u);
          if (r1 != r2 && fails++ < 10) fprintf(stderr, "psq_l: retorno distinto\n");
          compare("psq_l", k); ql++;
        } else {
          bool r1 = ppc_psq_store_inline(&sa, fr, ea, w, gi, indexed, 0x80001234u);
          bool r2 = ref_psq_store(&sb, fr, ea, w, gi, indexed, 0x80001234u);
          if (r1 != r2 && fails++ < 10) fprintf(stderr, "psq_st: retorno distinto\n");
          if (compare("psq_st", k) && fails <= 10)
            fprintf(stderr, "  tipo %u escala %u w=%d f%d=%016llx %016llx ea=%08x\n", type, scale, w, fr,
                    (unsigned long long)db(sb.fpr[fr]), (unsigned long long)db(sb.ps1[fr]), ea);
          qs++;
        }
      }
  printf("psq_l   %ld casos\npsq_st  %ld casos\n", ql, qs);
  sweep();
  printf(fails ? "FALLO: %ld diferencias\n" : "OK: sin diferencias\n", fails);
  return fails != 0;
}
