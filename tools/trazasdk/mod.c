// Traza de llamadas al SDK de Gotcha Force en ModernGekko (solo como referencia, sección 17.3 de
// docs/RUNTIME-NATIVO.md). Es un mod de ModernGekko: se compila aparte (tools/trazasdk), se carga
// con --mods y no cambia nada del juego ni del submódulo. No entra en ninguna release.
//
// Por cada dirección de direcciones.txt registra:
//   E seq ms dir lr sp r3..r10      entrada, con los ocho argumentos
//   M seq reg dir hex               64 bytes de memoria a los que apuntan r3 y r4 (si son RAM)
//   R seq ms dir r3 r4              retorno (mismo seq que su entrada)
//   M seq Rr3 dir hex               64 bytes a los que apunta r3 al volver
//   M seq Re3|Re4 dir hex           al volver, los 64 bytes de los punteros r3 y r4 de la entrada
//   B seq ms dir len fnv            búfer (r4, r5) de la entrada: FNV-1a de 64 bits de sus
//                                   primeros 64 KiB cada vez que cambia (hasta 4000 eventos)
//   N dir total                     llamadas a esa dirección (potencias de 2 y al final)
// Una entrada repetida con la misma pila y la misma vuelta que otra pendiente es la misma
// llamada y no se anota. A partir de 400 llamadas a una dirección ya solo cuenta. La traza va a $GATCHA_TRAZA.
#include "moderngekko/mod_abi.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "trazasdk_direcciones.h"  // kDirecciones[], generado de direcciones.txt

#define NUM_DIR (sizeof(kDirecciones) / sizeof(kDirecciones[0]))
#define MAX_LOG_POR_DIR 400u
#define MAX_PILA 256u
#define MAX_BUFERES 256u
#define VIDA_BUFER 4000u
#define BYTES_HASH 0x10000u

static FILE* g_out;
static unsigned long long g_seq;
static unsigned long long g_eventos;
static unsigned g_llamadas[NUM_DIR];
static struct timespec g_t0;

typedef struct {
  uint32_t ret, sp, dir;
  unsigned long long seq;
  uint32_t r3, r4, r5;
  int log;
} Marco;
static Marco g_pila[MAX_PILA];
static unsigned g_npila;

typedef struct {
  uint32_t dir, addr, len;
  unsigned long long seq, hasta;
  unsigned long long hash;
  int vivo;
} Bufer;
static Bufer g_bufer[MAX_BUFERES];

static double ms(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (double)(t.tv_sec - g_t0.tv_sec) * 1e3 + (double)(t.tv_nsec - g_t0.tv_nsec) / 1e6;
}

static int indice(uint32_t dir) {
  for (unsigned i = 0; i < NUM_DIR; ++i)
    if (kDirecciones[i] == dir)
      return (int)i;
  return -1;
}

static int es_ram(const CPUState* s, uint32_t a, uint32_t len) {
  if ((a >> 28) != 0x8u && (a >> 28) != 0xCu)
    return 0;
  const uint32_t p = a & 0x0FFFFFFFu;
  return s->ram && p < s->ram_size && len <= s->ram_size - p;
}

static const uint8_t* ram(const CPUState* s, uint32_t a) { return s->ram + (a & 0x0FFFFFFFu); }

static void volcar(const CPUState* s, unsigned long long seq, const char* reg, uint32_t a) {
  if (!es_ram(s, a, 64))
    return;
  const uint8_t* p = ram(s, a);
  fprintf(g_out, "M %llu %s %08X ", seq, reg, a);
  for (int i = 0; i < 64; ++i)
    fprintf(g_out, "%02X", p[i]);
  fputc('\n', g_out);
}

static unsigned long long fnv(const CPUState* s, uint32_t a, uint32_t len) {
  const uint8_t* p = ram(s, a);
  const uint32_t n = len < BYTES_HASH ? len : BYTES_HASH;
  unsigned long long h = 0xcbf29ce484222325ull;
  for (uint32_t i = 0; i < n; ++i) {
    h ^= p[i];
    h *= 0x100000001b3ull;
  }
  return h;
}

// Vuelve a calcular el hash de los búferes vivos y anota los que han cambiado.
static void revisar_buferes(const CPUState* s) {
  ++g_eventos;
  for (unsigned i = 0; i < MAX_BUFERES; ++i) {
    Bufer* b = &g_bufer[i];
    if (!b->vivo)
      continue;
    if (g_eventos > b->hasta) {
      b->vivo = 0;
      continue;
    }
    const unsigned long long h = fnv(s, b->addr, b->len);
    if (h != b->hash) {
      b->hash = h;
      fprintf(g_out, "B %llu %.3f %08X %u %016llX\n", b->seq, ms(), b->addr, b->len, h);
    }
  }
}

static void seguir_bufer(const CPUState* s, const Marco* m) {
  if (m->r5 == 0 || m->r5 > 0x01000000u || !es_ram(s, m->r4, m->r5))
    return;
  // Un búfer reutilizado pasa a la llamada nueva; si no, la primera ranura libre.
  unsigned libre = MAX_BUFERES;
  for (unsigned i = 0; i < MAX_BUFERES && libre == MAX_BUFERES; ++i)
    if (g_bufer[i].vivo && g_bufer[i].addr == m->r4)
      libre = i;
  for (unsigned i = 0; i < MAX_BUFERES && libre == MAX_BUFERES; ++i)
    if (!g_bufer[i].vivo)
      libre = i;
  if (libre == MAX_BUFERES)
    return;
  Bufer* b = &g_bufer[libre];
  b->dir = m->dir;
  b->addr = m->r4;
  b->len = m->r5;
  b->seq = m->seq;
  b->hasta = g_eventos + VIDA_BUFER;
  b->hash = fnv(s, b->addr, b->len);
  b->vivo = 1;
  fprintf(g_out, "B %llu %.3f %08X %u %016llX\n", b->seq, ms(), b->addr, b->len, b->hash);
}

static void al_entrar(CPUState* s) {
  if (!g_out)
    return;
  const uint32_t dir = s->pc;
  const int i = indice(dir);
  revisar_buferes(s);
  if (i < 0) {
    fprintf(g_out, "? %08X\n", dir);
    return;
  }
  // El despachador de ModernGekko puede volver a pasar por la dirección del gancho dentro de la
  // misma llamada (mismos registros, misma pila, misma vuelta): solo cuenta la primera.
  for (unsigned k = 0; k < g_npila; ++k)
    if (g_pila[k].dir == dir && g_pila[k].sp == s->gpr[1] && g_pila[k].ret == s->lr)
      return;
  const unsigned n = ++g_llamadas[i];
  if ((n & (n - 1)) == 0)
    fprintf(g_out, "N %08X %u\n", dir, n);
  Marco m = {s->lr, s->gpr[1], dir, ++g_seq, s->gpr[3], s->gpr[4], s->gpr[5], n <= MAX_LOG_POR_DIR};
  if (m.log) {
    fprintf(g_out, "E %llu %.3f %08X %08X %08X", m.seq, ms(), dir, s->lr, s->gpr[1]);
    for (int r = 3; r <= 10; ++r)
      fprintf(g_out, " %08X", s->gpr[r]);
    fputc('\n', g_out);
    volcar(s, m.seq, "r3", s->gpr[3]);
    volcar(s, m.seq, "r4", s->gpr[4]);
  }
  if (g_npila < MAX_PILA)
    g_pila[g_npila++] = m;
  fflush(g_out);
}

static void al_volver(CPUState* s) {
  if (!g_out)
    return;
  revisar_buferes(s);
  // El retorno llega con pc en la dirección de vuelta y la misma pila que en la entrada.
  for (unsigned k = g_npila; k-- > 0;) {
    const Marco m = g_pila[k];
    if (m.ret != s->pc || m.sp != s->gpr[1])
      continue;
    g_npila = k;
    if (m.log) {
      fprintf(g_out, "R %llu %.3f %08X %08X %08X\n", m.seq, ms(), m.dir, s->gpr[3], s->gpr[4]);
      volcar(s, m.seq, "Rr3", s->gpr[3]);
      volcar(s, m.seq, "Re3", m.r3);
      volcar(s, m.seq, "Re4", m.r4);
      seguir_bufer(s, &m);
    }
    fflush(g_out);
    return;
  }
}

static ModernGekkoModHook g_hooks[NUM_DIR * 2];

static void al_cargar(const ModernGekkoModHostApi* api) {
  (void)api;
  clock_gettime(CLOCK_MONOTONIC, &g_t0);
  const char* ruta = getenv("GATCHA_TRAZA");
  g_out = fopen(ruta && *ruta ? ruta : "traza-sdk.txt", "w");
  if (g_out)
    fprintf(g_out, "# trazasdk: %u direcciones\n", (unsigned)NUM_DIR);
}

static void al_descargar(void) {
  if (!g_out)
    return;
  for (unsigned i = 0; i < NUM_DIR; ++i)
    fprintf(g_out, "N %08X %u\n", kDirecciones[i], g_llamadas[i]);
  fprintf(g_out, "# fin\n");
  fclose(g_out);
  g_out = NULL;
}

static ModernGekkoModDesc g_desc = {
    MODERNGEKKO_MOD_ABI_VERSION, MODERNGEKKO_CPU_ABI_VERSION, sizeof(CPUState), "GG4E08",
    "gatcha_trazasdk", "1.0.0", "Gatcha Force: traza del SDK", 0, 0u, 0, 0u, g_hooks,
    (uint32_t)(NUM_DIR * 2), 0, 0u, 0, 0u, 0, 0u, 0, 0u, al_cargar, al_descargar,
};

MODERNGEKKO_MOD_EXPORT const ModernGekkoModDesc* moderngekko_get_mod(void) {
  for (unsigned i = 0; i < NUM_DIR; ++i) {
    g_hooks[2 * i] = (ModernGekkoModHook)RECOMP_HOOK(kDirecciones[i], al_entrar);
    g_hooks[2 * i + 1] = (ModernGekkoModHook)RECOMP_HOOK_RETURN(kDirecciones[i], al_volver);
  }
  return &g_desc;
}
