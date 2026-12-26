// Mod de medida para ModernGekko: semilla y guion del mando como en axprueba, y por cada PADRead una
// línea de CSV con el tiempo, y los ciclos, instrucciones y CPU de usuario del hilo del juego.
#define _GNU_SOURCE
#include "moderngekko/mod_abi.h"
#include <linux/perf_event.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
static FILE* o; static unsigned npad, semilla; static uint32_t padp; static int fd[2] = {-1, -1};
static int abre(uint64_t cfg) {
  struct perf_event_attr a; memset(&a, 0, sizeof a);
  a.type = PERF_TYPE_HARDWARE; a.size = sizeof a; a.config = cfg; a.exclude_kernel = 1; a.exclude_hv = 1;
  return (int)syscall(SYS_perf_event_open, &a, 0, -1, -1, 0);
}
static uint64_t lee(int f) { uint64_t v = 0; return f >= 0 && read(f, &v, 8) == 8 ? v : 0; }
static double ms(clockid_t c) { struct timespec t; clock_gettime(c, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static void entra(CPUState* s) { padp = s->gpr[3]; }
static void sale(CPUState* s) {
  if (!padp) return;
  if (!npad++) { fd[0] = abre(PERF_COUNT_HW_CPU_CYCLES); fd[1] = abre(PERF_COUNT_HW_INSTRUCTIONS); }
  uint8_t* q = s->ram + (padp & 0x01FFFFFFu); memset(q, 0, 11);
  const unsigned b = npad >= 600 && npad < 606 ? 8 : npad >= 660 && npad < 666 ? 0x100 : 0;
  q[0] = (uint8_t)(b >> 8); q[1] = (uint8_t)b;
  uint8_t* r = s->ram + 0x4360C6; r[0] = (uint8_t)(semilla >> 8); r[1] = (uint8_t)semilla;
  s->gpr[3] = 0; padp = 0;
  fprintf(o, "%u,%.4f,%llu,%llu,%.4f\n", npad, ms(CLOCK_MONOTONIC), (unsigned long long)lee(fd[0]), (unsigned long long)lee(fd[1]), ms(CLOCK_THREAD_CPUTIME_ID));
}
static ModernGekkoModHook h[2];
static void carga(const ModernGekkoModHostApi* a) { (void)a; const char *f = getenv("CICLOS"), *e = getenv("SEMILLA");
  o = fopen(f ? f : "ciclos.csv", "w"); setvbuf(o, 0, _IOLBF, 0); semilla = e ? (unsigned)strtoul(e, 0, 0) : 0x1234; }
static void descarga(void) { if (o) fclose(o); }
static ModernGekkoModDesc d = {MODERNGEKKO_MOD_ABI_VERSION, MODERNGEKKO_CPU_ABI_VERSION, sizeof(CPUState), "GG4E08", "gatcha_ciclos", "1.0.0",
                               "Gatcha Force: ciclos por fotograma", 0, 0, 0, 0, h, 2, 0, 0, 0, 0, 0, 0, 0, 0, carga, descarga};
MODERNGEKKO_MOD_EXPORT const ModernGekkoModDesc* moderngekko_get_mod(void) {
  h[0] = (ModernGekkoModHook)RECOMP_HOOK(0x8021379Cu, entra); h[1] = (ModernGekkoModHook)RECOMP_HOOK_RETURN(0x8021379Cu, sale); return &d; }
