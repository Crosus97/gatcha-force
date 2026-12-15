// SPDX-License-Identifier: GPL-3.0-or-later
// Gatcha Force: vigilante de escrituras sobre el código del DOL (solo en builds de depuración).
//
// Las llamadas directas entre chunks (hito 0, docs/RUNTIME-NATIVO.md, sección 16) se saltan
// la verificación por hash que hace el despachador de ModernGekko antes de ejecutar un chunk.
// Eso es válido solo si el juego nunca escribe sobre su propio código. Este fichero lo vigila:
// se compila en el módulo con `GATCHA_SMC_WATCH=1 gatcha-force --prepare ...`, que también
// activa el diario de escrituras (cada store del código traducido avisa con su offset en la
// RAM). Si un store toca una sección de código del DOL, lo escribe en stderr.
//
// Lo que no ve: las escrituras que no hace la CPU del juego (DMA del DVD, de ARAM o de la
// GPU), que van directas a la RAM desde Dolphin. Para esas sigue estando la verificación por
// hash del despachador (contador smc_failed).
//
// Las secciones de código salen de la cabecera de main.dol de la ISO del jugador:
// gatcha-force --prepare genera smc_ranges.inc en {data}/build.

#include <stdint.h>
#include <stdio.h>

typedef void (*JournalFn)(uint32_t offset, uint32_t size, void* user);
void ppc_set_mem_write_journal(JournalFn fn, void* user);

typedef struct
{
  uint32_t start, end;  // offsets en la RAM (dirección - 0x80000000), [start, end)
} Range;

static const Range kText[] = {
#include "smc_ranges.inc"
};
enum
{
  kNumText = sizeof(kText) / sizeof(kText[0]),
  kMaxLines = 64
};

static uint32_t g_lo, g_hi;  // envolvente de todas las secciones, para descartar rápido
static unsigned long long g_hits;
static uint32_t g_lines[kMaxLines];  // líneas de 32 bytes ya avisadas
static unsigned g_num_lines;

static void OnWrite(uint32_t offset, uint32_t size, void* user)
{
  (void)user;
  if (offset >= g_hi || offset + size <= g_lo)  // fuera de la envolvente
    return;
  for (unsigned i = 0; i < kNumText; ++i)
  {
    if (offset < kText[i].end && offset + size > kText[i].start)
    {
      ++g_hits;
      const uint32_t line = offset & ~31u;
      for (unsigned j = 0; j < g_num_lines; ++j)
        if (g_lines[j] == line)
          goto counted;
      if (g_num_lines < kMaxLines)
      {
        g_lines[g_num_lines++] = line;
        fprintf(stderr, "[smc-watch] ESCRITURA SOBRE CODIGO: %u bytes en 0x%08X (seccion %u)\n",
                size, 0x80000000u + offset, i);
      }
    counted:
      if ((g_hits & (g_hits - 1)) == 0)  // 1, 2, 4, 8...
        fprintf(stderr, "[smc-watch] total: %llu escrituras sobre codigo\n", g_hits);
      fflush(stderr);
      return;
    }
  }
}

__attribute__((constructor)) static void SmcWatchInit(void)
{
  uint32_t lo = UINT32_MAX, hi = 0;
  for (unsigned i = 0; i < kNumText; ++i)
  {
    if (kText[i].start < lo)
      lo = kText[i].start;
    if (kText[i].end > hi)
      hi = kText[i].end;
  }
  g_lo = lo;
  g_hi = hi;
  ppc_set_mem_write_journal(OnWrite, 0);
  fprintf(stderr, "[smc-watch] activo: %u secciones de codigo, 0x%08X-0x%08X\n", (unsigned)kNumText,
          0x80000000u + lo, 0x80000000u + hi);
  fflush(stderr);
}

__attribute__((destructor)) static void SmcWatchFini(void)
{
  fprintf(stderr, "[smc-watch] fin: %llu escrituras sobre codigo\n", g_hits);
  fflush(stderr);
}
