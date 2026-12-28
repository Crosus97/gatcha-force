/* Compara, bit a bit, las versiones SSE2 de ps_add/ps_sub/ps_mul con las funciones originales de GXRuntime
 * (registros y FPSCR), también las de multiplicar y sumar (ps_madd*, ps_muls*, ps_sum0), y mide el coste de cada una. No usa la ISO.
 *   cc -O3 -ffp-contract=off -DDOLRECOMP_CPU_GEKKO -DDOLRECOMP_NO_MEM_WRITE_JOURNAL -DGXRUNTIME_NO_INLINE_FP_ALIASES \
 *      -Iruntime/third_party/GXRuntime/include tools/fpcheck/fpcheck.c runtime/third_party/GXRuntime/src/core/cpu*.c -lm
 */
#include "core/cpu.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static u64 rng = 0x9E3779B97F4A7C15ull;
static u64 next(void) {
    rng ^= rng << 13;
    rng ^= rng >> 7;
    rng ^= rng << 17;
    return rng;
}
static f64 from_bits(u64 b) {
    f64 v;
    memcpy(&v, &b, 8);
    return v;
}

static const u64 kEdge[] = {
    0, 0x8000000000000000ull, 1, 0x000FFFFFFFFFFFFFull, 0x0010000000000000ull, /* ceros y denormales f64 */
    0x3690000000000000ull, 0x36A0000000000000ull, 0x380FFFFFFFFFFFFFull, 0x380FFFFFF0000000ull, /* borde f32 */
    0x3810000000000000ull, 0x3810000000000001ull, 0xB80FFFFFFFFFFFFFull, 0x3820000000000000ull,
    0x47EFFFFFE0000000ull, 0x47EFFFFFEFFFFFFFull, 0x47EFFFFFF0000000ull, 0x47F0000000000000ull, /* máximo f32 */
    0x7FEFFFFFFFFFFFFFull, 0x7FF0000000000000ull, 0xFFF0000000000000ull, /* máximo f64 e infinitos */
    0x7FF0000000000001ull, 0x7FF8000000000000ull, 0xFFF4000000000000ull, 0xFFFFFFFFFFFFFFFFull, /* NaN */
    0x3FF0000000000000ull, 0xBFF0000000000000ull, 0x3FF0000008000000ull, 0x3FF0000004000000ull, /* redondeo de C */
    0x3FEFFFFFFFFFFFFFull, 0x3FF0000010000000ull, 0x3FF0000030000000ull};

static f64 value(void) {
    const u64 r = next();
    switch (r % 6) {
    case 0: return from_bits(kEdge[(r >> 8) % (sizeof kEdge / sizeof *kEdge)]);
    case 1: return from_bits(next()); /* cualquier patrón */
    case 2: { /* alrededor del menor normal de f32 */
        const u64 e = 0x37Eull + (r >> 8) % 6;
        return from_bits((next() & 0x800FFFFFFFFFFFFFull) | e << 52);
    }
    case 3: return (f64)(s16)(r >> 16); /* como el vídeo */
    default: { /* f32 corriente */
        const u32 b = (u32)((next() & 0x807FFFFFu) | (u32)(90 + (r >> 8) % 80) << 23);
        f32 f;
        memcpy(&f, &b, 4);
        return (f64)f;
    }
    }
}

typedef void (*Op)(CPUState*, u8, u8, u8);
/* Las de tres operandos, con el tercero (B) siempre en el registro 2. */
#define MADD(name, sub, neg) \
    static void ref_##name(CPUState* s, u8 d, u8 a, u8 c) { ppc_ps_madd_op(s, d, a, c, 2, sub, neg); } \
    static void new_##name(CPUState* s, u8 d, u8 a, u8 c) { gxrt_ps_madd_sse2(s, d, a, c, 2, sub, neg); }
MADD(madd, false, false)
MADD(msub, true, false)
MADD(nmadd, false, true)
MADD(nmsub, true, true)
static void ref_madds0(CPUState* s, u8 d, u8 a, u8 c) { ppc_ps_madds0(s, d, a, c, 2); }
static void new_madds0(CPUState* s, u8 d, u8 a, u8 c) { gxrt_ps_madds0_sse2(s, d, a, c, 2); }
static void ref_madds1(CPUState* s, u8 d, u8 a, u8 c) { ppc_ps_madds1(s, d, a, c, 2); }
static void new_madds1(CPUState* s, u8 d, u8 a, u8 c) { gxrt_ps_madds1_sse2(s, d, a, c, 2); }
static void ref_sum0(CPUState* s, u8 d, u8 a, u8 c) { ppc_ps_sum0(s, d, a, c, 2); }
static void new_sum0(CPUState* s, u8 d, u8 a, u8 c) { gxrt_ps_sum0_sse2(s, d, a, c, 2); }
static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

#define BENCH(name, op) \
    do { \
        for (int i = 0; i < 32; ++i) { \
            x.fpr[i] = (f64)(i * 3 - 40); \
            x.ps1[i] = (f64)(i * 5 - 70); \
        } \
        const double t = now(); \
        for (int i = 0; i < 40000000; ++i) { \
            const u8 k = (u8)(i & 7); \
            op(&x, (u8)(16 + k), k, (u8)(8 + k)); \
            __asm__ volatile("" : : : "memory"); \
        } \
        printf("  %-22s %.2f ns\n", name, (now() - t) / 40e6 * 1e9); \
    } while (0)

int main(int argc, char** argv) {
    const long n = argc > 1 ? atol(argv[1]) : 20000000;
    static CPUState x, y, z;
    const struct {
        const char* name;
        Op ref, fast;
    } ops[] = {{"ps_add", ppc_ps_add_op, gxrt_ps_add_sse2}, {"ps_sub", ppc_ps_sub_op, gxrt_ps_sub_sse2},
               {"ps_mul", ppc_ps_mul_op, gxrt_ps_mul_sse2},
               {"ps_madd", ref_madd, new_madd}, {"ps_msub", ref_msub, new_msub}, {"ps_nmadd", ref_nmadd, new_nmadd},
               {"ps_nmsub", ref_nmsub, new_nmsub}, 
               {"ps_madds0", ref_madds0, new_madds0}, {"ps_madds1", ref_madds1, new_madds1},
               {"ps_muls0", ppc_ps_muls0, gxrt_ps_muls0_sse2}, {"ps_muls1", ppc_ps_muls1, gxrt_ps_muls1_sse2},
               {"ps_sum0", ref_sum0, new_sum0}};
    const int kOps = sizeof ops / sizeof *ops;
    long bad = 0;
    for (u32 mode = 0; mode < 8; ++mode) { /* 4 redondeos, con y sin NI */
        for (int o = 0; o < kOps; ++o)
            for (long i = 0; i < n / (8 * kOps); ++i) {
                memset(&x, 0, sizeof x);
                x.fpscr = mode | (i & 1 ? 0x00060000u : 0) | (i & 2 ? 0x0001F000u : 0) | (i & 64 ? 0x80u : 0);
                if ((i & 1023) == 0)
                    ppc_fpscr_control_updated(&x);
                for (int r = 0; r < 3; ++r) {
                    x.fpr[r] = value();
                    x.ps1[r] = value();
                }
                /* a veces B casi anula el producto, o lo deja a medio camino entre dos f32 */
                if (i % 5 == 0) {
                    x.fpr[2] = -(x.fpr[0] * x.fpr[1]) * (i % 10 ? 1.0 : 1.0 + 0x1p-24);
                    x.ps1[2] = (f64)(f32)-(x.ps1[0] * x.ps1[1]);
                } else if (i % 5 == 1) {
                    x.fpr[0] = (f64)(1 + (s32)(next() & 0xFFFFFF));
                    x.fpr[1] = 1.0;
                    x.fpr[2] = (f64)(1 + (s32)(next() & 7)) * 0x1p24;
                    x.ps1[0] = x.fpr[2];
                    x.ps1[1] = (f64)(1 + (s32)(next() & 15));
                    x.ps1[2] = (next() & 1 ? 1.0 : -1.0) * (f64)(next() & 0xFF) * 0x1p-60;
                }
                y = z = x;
                const u8 d = (u8)(i % 3); /* también con destino igual a un operando */
                ops[o].ref(&x, d, 0, 1);
                ops[o].fast(&y, d, 0, 1);
                gxrt_fprf_sync(&y);
                if (memcmp(x.fpr, y.fpr, sizeof x.fpr) || memcmp(x.ps1, y.ps1, sizeof x.ps1) || x.fpscr != y.fpscr) {
                    if (++bad <= 5)
                        printf("DISTINTO %s modo %u: FPSCR %08X %08X  %a * %a + %a (%a * %a + %a) = %a %a, %a %a\n", ops[o].name,
                               mode, x.fpscr, y.fpscr, z.fpr[0], z.fpr[1], z.fpr[2], z.ps1[0], z.ps1[1], z.ps1[2], x.fpr[d],
                               x.ps1[d], y.fpr[d], y.ps1[d]);
                }
            }
    }
    printf("%ld casos, %ld distintos\n", n / (8 * kOps) * (8 * kOps), bad);
    memset(&x, 0, sizeof x);
    x.fpscr = 4;
    ppc_fpscr_control_updated(&x);
    BENCH("ps_add original", ppc_ps_add_op);
    BENCH("ps_add en linea", gxrt_ps_add);
    BENCH("ps_add SSE2", gxrt_ps_add_sse2);
    BENCH("ps_mul en linea", gxrt_ps_mul);
    BENCH("ps_mul SSE2", gxrt_ps_mul_sse2);
    BENCH("ps_madd original", ref_madd);
    BENCH("ps_madd SSE2", new_madd);
    BENCH("ps_madds0 original", ref_madds0);
    BENCH("ps_madds0 SSE2", new_madds0);
    return bad != 0;
}
