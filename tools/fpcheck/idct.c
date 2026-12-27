/* Banco de la función de CRI que más gasta en los vídeos (8027C0DC): ejecuta la traducción de siempre
 * (ref_chunk) y la nueva (new_chunk) con los mismos datos, compara RAM y registros y mide las dos.
 * Lo monta tools/fpcheck/idct.sh; la imagen de RAM sale del DOL del jugador y se queda en build/. */
#include "core/cpu.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

void ref_chunk(CPUState*);
void new_chunk(CPUState*);

enum { kLr = 0x81234560 };
static const u32 kArgs = 0x80C00000u, kCoef = 0x80C10000u, kOuts = 0x80C20000u, kOut = 0x80C30000u, kTmp = 0x80C40000u;
static u8* ram[2];
static CPUState cpu[2];

static void put32(u8* m, u32 a, u32 v) { write_be32(m + (a - 0x80000000u), v); }
static u32 seed = 1;
static u32 rnd(void) { return seed = seed * 1664525u + 1013904223u; }

static void setup(int k, int wild) {
    u8* m = ram[k];
    CPUState* c = &cpu[k];
    c->ram = m;
    c->ram_size = 24u << 20;
    c->msr = PPC_MSR_FP;
    c->hid2 = PPC_HID2_LSQE | PPC_HID2_PSE;
    c->gqr[0] = 0;
    c->gqr[7] = 0x00070007u;
    c->fpscr = 4;
    c->gpr[1] = 0x80D00000u;
    c->gpr[3] = kArgs;
    c->gpr[4] = 0xFC000000u; /* los seis bloques */
    c->lr = kLr;
    c->pc = 0x8027C0DCu;
    c->cycle_budget = 1 << 30;
    c->exception = 0;
    for (u32 i = 0; i < 6; ++i) {
        m[kArgs - 0x80000000u + i] = (u8)(wild && rnd() % 8 == 0 ? 0 : 1); /* 0: bloque plano */
        put32(m, kOuts + 4 * i, kOut + 256 * i);
    }
    put32(m, kArgs + 44, kCoef);
    put32(m, kArgs + 48, kOuts);
    put32(m, kArgs + 72, kTmp);
    for (u32 i = 0; i < 6 * 64; ++i) {
        f32 f = rnd() % 4 ? 0.0f : (f32)((s32)(rnd() >> 16) % 2048 - 1024) * 0.125f;
        u32 b;
        memcpy(&b, &f, 4);
        if (wild && rnd() % 40 == 0)
            b = rnd(); /* cualquier patrón: denormales, infinitos y NaN incluidos */
        put32(m, kCoef + 4 * i, b);
    }
}

static void run(void (*f)(CPUState*), CPUState* c) {
    while (c->pc != kLr && !c->exception)
        f(c);
}

static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

int main(int argc, char** argv) {
    if (argc != 2)
        return 2;
    for (int k = 0; k < 2; ++k) {
        ram[k] = malloc(24u << 20);
        FILE* f = fopen(argv[1], "rb");
        if (!f || fread(ram[k], 1, 24u << 20, f) != 24u << 20)
            return 2;
        fclose(f);
    }
    ppc_fpscr_control_updated(&(CPUState){.fpscr = 4});
    int bad = 0;
    const int kRuns = 20000;
    for (int i = 0; i < kRuns && bad < 5; ++i) {
        const u32 s = seed;
        setup(0, i & 1);
        seed = s;
        setup(1, i & 1);
        run(ref_chunk, &cpu[0]);
        run(new_chunk, &cpu[1]);
        cpu[1].ram = cpu[0].ram;
        gxrt_fprf_sync(&cpu[1]);
        const int regs = memcmp(&cpu[0], &cpu[1], sizeof cpu[0]) != 0;
        const int mem = memcmp(ram[0] + 0xC00000, ram[1] + 0xC00000, 0x110000) != 0;
        if (regs || mem) {
            ++bad;
            printf("DISTINTO en la vuelta %d: registros %d, memoria %d, FPSCR %08X %08X\n", i, regs, mem, cpu[0].fpscr,
                   cpu[1].fpscr);
        }
    }
    printf("8027C0DC: %d vueltas comparadas, %d distintas\n", kRuns, bad);
    void (*const f[2])(CPUState*) = {ref_chunk, new_chunk};
    double t[2];
    for (int k = 0; k < 2; ++k) {
        setup(k, 0);
        CPUState start = cpu[k];
        const double t0 = now();
        for (int i = 0; i < 20000; ++i) {
            cpu[k] = start;
            run(f[k], &cpu[k]);
        }
        t[k] = (now() - t0) / 20000 * 1e6;
    }
    printf("antes %.2f us, ahora %.2f us por llamada: %.2f veces\n", t[0], t[1], t[0] / t[1]);
    return bad != 0;
}
