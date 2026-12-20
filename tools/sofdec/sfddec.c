// SPDX-License-Identifier: GPL-3.0-or-later
// Decodifica el vídeo elemental de un SFD (el .m1v de sfd_info.py --es) con pl_mpeg
// parcheado (patches/pl_mpeg/0001-intra-dc-precision.patch) y mide cuánto tarda.
//
// Uso: sfddec <fichero.m1v> [--idcprec N] [--sig <fichero>] [--out <carpeta> fotograma ...]
//
// Sin --idcprec, la precisión del DC intra se lee de los datos de usuario de la secuencia
// (etiqueta IDCPREC del MPV de CRI; 0 si no está). Con --out escribe los fotogramas pedidos
// (número de orden de salida, desde 0) en <carpeta>/fNNNNN.ppm. Compilar con
// `make sofdec-tools`. Con --sig escribe, por fotograma, una línea con la luminancia media de
// 32x24 celdas (firma para emparejar con capturas del juego: tools/sofdec/match.py).
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#define PL_MPEG_IMPLEMENTATION
#include "pl_mpeg.h"

static double now(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec + t.tv_nsec * 1e-9;
}

// IDCPREC\0 + longitud (8 dígitos) + valor (8 dígitos), en los primeros datos de usuario.
static int find_idcprec(const char *path) {
  FILE *f = fopen(path, "rb");
  if (!f) return -1;
  unsigned char buf[4096];
  size_t n = fread(buf, 1, sizeof buf, f);
  fclose(f);
  for (size_t i = 0; i + 24 <= n; i++)
    if (memcmp(buf + i, "IDCPREC", 8) == 0) {
      char v[9];
      memcpy(v, buf + i + 16, 8);
      v[8] = 0;
      return atoi(v);
    }
  return 0;
}

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "uso: sfddec <fichero.m1v> [--idcprec N] [--sig <fichero>] [--out <carpeta> fotograma ...]\n");
    return 2;
  }
  int prec = -1, first_frame_arg = argc;
  const char *out = NULL, *sigpath = NULL;
  for (int i = 2; i < argc; i++) {
    if (!strcmp(argv[i], "--idcprec") && i + 1 < argc) prec = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--sig") && i + 1 < argc) sigpath = argv[++i];
    else if (!strcmp(argv[i], "--out") && i + 1 < argc) { out = argv[++i]; first_frame_arg = i + 1; break; }
  }
  if (prec < 0) prec = find_idcprec(argv[1]);
  if (prec < 0 || prec > 3) { fprintf(stderr, "IDCPREC fuera de rango: %d\n", prec); return 1; }
  plm_video_intra_dc_precision = prec;

  plm_buffer_t *b = plm_buffer_create_with_filename(argv[1]);
  if (!b) { perror(argv[1]); return 1; }
  plm_video_t *v = plm_video_create_with_buffer(b, 1);
  uint8_t *rgb = NULL;
  int n = 0, w = 0, h = 0;
  double t0 = now(), trgb = 0;
  plm_frame_t *fr;
  FILE *sig = sigpath ? fopen(sigpath, "w") : NULL;
  if (sigpath && !sig) { perror(sigpath); return 1; }
  while ((fr = plm_video_decode(v))) {
    if (sig) {
      double t1 = now();
      for (int cy = 0; cy < 24; cy++)
        for (int cx = 0; cx < 32; cx++) {
          int x0 = cx * fr->width / 32, x1 = (cx + 1) * fr->width / 32;
          int y0 = cy * fr->height / 24, y1 = (cy + 1) * fr->height / 24;
          long acc = 0;
          for (int y = y0; y < y1; y++)
            for (int x = x0; x < x1; x++) acc += fr->y.data[y * fr->y.width + x];
          fprintf(sig, "%ld%c", acc / ((x1 - x0) * (y1 - y0)), cx == 31 && cy == 23 ? '\n' : ' ');
        }
      trgb += now() - t1;
    }
    if (!rgb) { w = fr->width; h = fr->height; rgb = malloc((size_t)w * h * 3); }
    for (int i = first_frame_arg; out && i < argc; i++)
      if (atoi(argv[i]) == n) {
        double a = now();
        plm_frame_to_rgb(fr, rgb, w * 3);
        trgb += now() - a;
        char fn[1024];
        snprintf(fn, sizeof fn, "%s/f%05d.ppm", out, n);
        FILE *o = fopen(fn, "wb");
        if (!o) { perror(fn); return 1; }
        fprintf(o, "P6 %d %d 255\n", w, h);
        fwrite(rgb, 1, (size_t)w * h * 3, o);
        fclose(o);
      }
    n++;
  }
  double t = now() - t0 - trgb;
  printf("IDCPREC=%d %dx%d %.3f fps: %d fotogramas, %.3f s, %.2f ms/fotograma (sin YUV->RGB)\n",
         prec, w, h, plm_video_get_framerate(v), n, t, n ? 1000 * t / n : 0.0);
  if (sig) fclose(sig);
  plm_video_destroy(v);
  free(rgb);
  return 0;
}
