// Grabadora de la prueba muestra a muestra del mezclador de AX (tools/axprueba/README.md). Mod de
// ModernGekko, solo como referencia: no entra en ninguna release y lo que graba sale de la ISO del
// jugador, así que se queda en build/, fuera del repo.
//
// ModernGekko mezcla dentro del segundo correo de __AXOutNewFrame (AXUCode::HandleMail llama a
// HandleCommandList): a la entrada de esa llamada se graba lo que va a leer y a la vuelta lo que ha
// escrito. Formato (enteros en el orden del PC):
//   A dir len bytes    escritura en ARAM (ARStartDMA)
//   M dir len bytes    memoria del juego antes de mezclar
//   F 7 x u32          ciclo: studio, voces, envolvente, salida, umbral<<16|ciclos, rampas, lectura del mando
//   C dir len bytes    memoria del juego después de mezclar
//   X orden            orden de la lista que la prueba no reproduce
// Variables: AXP_SALIDA (orden de shell que recibe la grabación), SEMILLA (rand del juego),
// AXP_GUION (pulsaciones, abajo), AXP_FORZAR=1 (activa en las voces lo que el juego no usa: filtro, rampas, envolvente y cambios).
#include "moderngekko/mod_abi.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PB_BASE 0x803DFBE0u
#define PB_SIZE 0xF4u
#define PB_NUM 64u
#define UPD_LIBRE 0x81200000u  // zona del apploader, sin uso con el juego en marcha

static FILE* o;
static CPUState* S;
static unsigned npad, semilla, padp, forzar, estado, ciclo, rampas_ya;
static uint32_t f_env, f_out;

static uint8_t* P(uint32_t a) { return S->ram + (a & 0x01FFFFFFu); }
static unsigned r16(uint32_t a) { return (unsigned)P(a)[0] << 8 | P(a)[1]; }
static uint32_t r32(uint32_t a) { return (uint32_t)r16(a) << 16 | r16(a + 2); }
static void w16(uint32_t a, unsigned v) { P(a)[0] = (uint8_t)(v >> 8); P(a)[1] = (uint8_t)v; }

static void bloque(char t, uint32_t a, uint32_t n, uint32_t desde) {
  fputc(t, o); fwrite(&a, 4, 1, o); fwrite(&n, 4, 1, o); fwrite(P(desde), 1, n, o);
}

// Mando con guion, "lectura:botones" (botones de PADStatus en hexadecimal, seis lecturas cada uno), y
// la semilla fijada. Por defecto, arriba y A, como en las pruebas del runtime.
static const char* guion = "600:8,660:100";
static unsigned botones(unsigned n) {
  unsigned b = 0;
  for (const char* p = guion; p && *p;) {
    char* q;
    const unsigned long l = strtoul(p, &q, 10);
    if (*q != ':') break;
    const unsigned long v = strtoul(q + 1, &q, 16);
    if (n >= l && n < l + 6) b |= (unsigned)v;
    p = *q == ',' ? q + 1 : 0;
  }
  return b;
}
static void pad_entra(CPUState* s) { padp = s->gpr[3]; }
static void pad_sale(CPUState* s) {
  if (!padp) return;
  S = s; ++npad;
  uint8_t* q = P(padp);
  memset(q, 0, 11);
  const unsigned b = botones(npad);
  q[0] = (uint8_t)(b >> 8); q[1] = (uint8_t)b;
  if (semilla) w16(0x804360C6u, semilla);
  s->gpr[3] = 0; padp = 0;
  if (npad % 60 == 0) { fprintf(stderr, "AXP %u %u\n", npad, ciclo); fflush(stderr); }
}

static void aram(CPUState* s) {  // ARStartDMA(tipo, dirección RAM, dirección ARAM, bytes); 0 = a ARAM
  S = s;
  if (s->gpr[3] == 0) bloque('A', s->gpr[5], s->gpr[6], s->gpr[4]);
}

// Lecturas de disco, a stderr: DVDReadAsyncPrio(DVDFileInfo, dirección, bytes, desplazamiento). El
// fichero sale de la FST en RAM con DVDFileInfo.startAddr (0x30). Se anota a la vuelta: el gancho de
// entrada puede saltar más de una vez por llamada.
static uint32_t dvd[4];
static void dvd_entra(CPUState* s) { memcpy(dvd, &s->gpr[3], sizeof dvd); }
static void dvd_sale(CPUState* s) {
  if (!dvd[0]) return;
  S = s;
  const uint32_t ini = r32(dvd[0] + 0x30), fst = r32(0x80000038u), n = r32(fst + 8);
  const char* nombre = "?";
  for (uint32_t i = 1; i < n; ++i) {
    const uint32_t e = fst + i * 12;
    if (P(e)[0] == 0 && r32(e + 4) == ini) nombre = (const char*)P(fst + n * 12 + (r32(e) & 0xFFFFFFu));
  }
  fprintf(stderr, "[dvd] %s +0x%X, %u bytes a %08X (lectura %u del mando)\n", nombre, dvd[3], dvd[2], dvd[1], npad);
  fflush(stderr);
  dvd[0] = 0;
}

static void fuerza(uint32_t v, unsigned n) {
  if (r16(v + 0xE) != 1) return;
  const unsigned k = (n + ciclo / 200) % 8;  // cada voz cambia de caso una vez por segundo
  if (k == 1 || k == 7) { w16(v + 0xBA, 1); w16(v + 0xBE, 0x2000); w16(v + 0xC0, 0x6000); }
  if (k == 2 || k == 7) {  // todos los canales, con rampa
    w16(v + 0xC, 0x3FFF);
    for (unsigned i = 0; i < 9; ++i) { w16(v + 0x12 + i * 4, 0x1000 * (i + 1) - 0x800); w16(v + 0x14 + i * 4, i & 1 ? 0xFFF0 : 0x0013); }
  }
  if (k == 3) { w16(v + 0xC, 0x0077); w16(v + 0x2E, 0x5000); w16(v + 0x1A, 0x3000); }
  if (k == 4) { w16(v + 0x64, 0x7000); w16(v + 0x66, 0xFFB0); }
  if (k == 5) w16(v + 0x8, 2);  // sin remuestreo
  if (k == 6) {  // cambios programados: volumen en el ms 1, tono en el 2 y parar en el 4
    const uint32_t u = UPD_LIBRE + n * 0x80;
    static const unsigned d[4][2] = {{0x12 / 2, 0x2345}, {0x16 / 2, 0x1234}, {0xA8 / 2, 0x4321}, {0xE / 2, 0}};
    const unsigned c[5] = {0, 2, 1, 0, ciclo % 200 == 199};
    for (unsigned i = 0; i < 4; ++i) { w16(u + i * 4, d[i][0]); w16(u + i * 4 + 2, d[i][1]); }
    for (unsigned i = 0; i < 5; ++i) w16(v + 0x44 + i * 2, c[i]);
    w16(v + 0x4E, u >> 16); w16(v + 0x50, u & 0xFFFF);
  }
}

static void lista(uint32_t a) {
  static const int na[] = {2, 5, 2, 0, 4, 4, 2, 2, 10, 2, 0, 0, 0, 3, 4, 0, 4, 2, 4, 12};
  uint32_t f[7] = {0};
  f[6] = npad;
  for (uint32_t i = a; i < a + 0x300;) {
    const unsigned c = r16(i);
    i += 2;
    if (c == 0) f[0] = r32(i);
    else if (c == 2) f[1] = r32(i);
    else if (c == 7) f[2] = r32(i);
    else if (c == 0x12) { f[4] = r32(i); f[5] = r32(i + 4); }
    else if (c == 0xE) { if (r32(i) != f[2]) fputc('X', o), fputc(0xE, o); f[3] = r32(i + 4); }
    else if (c == 0xF) break;
    else if (c != 3) { fputc('X', o); fputc((int)c, o); }
    if (c > 0x13) break;
    i += 2u * (uint32_t)na[c];
  }
  f_env = f[2]; f_out = f[3];
  if (!f[0] || !f[1] || !f_env || !f_out) { estado = 0; return; }
  if (forzar)
    for (unsigned n = 0; n < PB_NUM; ++n) fuerza(PB_BASE + n * PB_SIZE, n);
  bloque('M', f[0], 0x36, f[0]);
  bloque('M', PB_BASE, PB_SIZE * PB_NUM, PB_BASE);
  bloque('M', f_env, 640, f_env);
  if (!rampas_ya && f[5]) { bloque('M', f[5], 21 * 320, f[5]); rampas_ya = 1; }
  if (forzar) bloque('M', UPD_LIBRE, 0x80 * PB_NUM, UPD_LIBRE);
  else
    for (unsigned n = 0; n < PB_NUM; ++n) {
      const uint32_t v = PB_BASE + n * PB_SIZE, u = r32(v + 0x4E);
      unsigned c = 0;
      for (unsigned i = 0; i < 5; ++i) c += r16(v + 0x44 + i * 2);
      if (c && c <= 32) bloque('M', u, c * 4, u);
    }
  fputc('F', o); fwrite(f, 4, 7, o);
}

static void correo(CPUState* s) {
  S = s;
  const uint32_t m = s->gpr[3];
  if (m >> 16 == 0xBABEu) estado = 1;
  else if (estado == 1) { estado = 2; lista(m); }
}
static void correo_sale(CPUState* s) {
  S = s;
  if (estado != 2) return;
  estado = 0; ++ciclo;
  bloque('C', f_out, 640, f_out);
  bloque('C', f_env, 640, f_env);
  bloque('C', PB_BASE, PB_SIZE * PB_NUM, PB_BASE);
}

static ModernGekkoModHook h[7];
static void carga(const ModernGekkoModHostApi* a) {
  (void)a;
  const char *c = getenv("AXP_SALIDA"), *e = getenv("SEMILLA");
  o = popen(c ? c : "cat > axprueba.bin", "w");
  semilla = e ? (unsigned)strtoul(e, 0, 0) : 0;
  forzar = getenv("AXP_FORZAR") != 0;
  if (getenv("AXP_GUION")) guion = getenv("AXP_GUION");
}
static void descarga(void) { if (o) pclose(o); }
static ModernGekkoModDesc d = {MODERNGEKKO_MOD_ABI_VERSION, MODERNGEKKO_CPU_ABI_VERSION, sizeof(CPUState),
                               "GG4E08", "gatcha_axprueba", "1.0.0", "Gatcha Force: prueba del mezclador",
                               0, 0, 0, 0, h, 7, 0, 0, 0, 0, 0, 0, 0, 0, carga, descarga};
MODERNGEKKO_MOD_EXPORT const ModernGekkoModDesc* moderngekko_get_mod(void) {
  h[0] = (ModernGekkoModHook)RECOMP_HOOK(0x8021379Cu, pad_entra);
  h[1] = (ModernGekkoModHook)RECOMP_HOOK_RETURN(0x8021379Cu, pad_sale);
  h[2] = (ModernGekkoModHook)RECOMP_HOOK(0x8021C664u, correo);
  h[3] = (ModernGekkoModHook)RECOMP_HOOK_RETURN(0x8021C664u, correo_sale);
  h[4] = (ModernGekkoModHook)RECOMP_HOOK(0x80214F00u, aram);
  h[5] = (ModernGekkoModHook)RECOMP_HOOK(0x8020D4FCu, dvd_entra);
  h[6] = (ModernGekkoModHook)RECOMP_HOOK_RETURN(0x8020D4FCu, dvd_sale);
  return &d;
}
