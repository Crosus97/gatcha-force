// Generador de la fuente ANSI del sistema en formato GameCube, a partir de una tipografía libre
// (docs/RUNTIME-NATIVO.md, 17.16). Herramienta propia del proyecto: no sale de ningún dato de
// Nintendo. El formato es el que lee el SDK del propio juego:
// - OSInitFont (8020352C) lee con ReadFont (80202B44) 0x3000 bytes de la ROM del IPL desde 0x1FCF00
//   (80202B98-80202BA8), exige la marca "Yay0" (80202BAC-80202BCC) y descomprime con 802028EC:
//   máscara de 32 bits (1 = byte de la tabla de trozos, 0 = enlace de 16 bits), enlace = cuenta en
//   los 4 bits altos (0: byte de trozos + 18; si no, + 2) y distancia - 1 en los 12 bajos;
// - la cabecera es OSFontHeader (os/OSFont.h de aurora). La hoja (sheetImage, +36) va en 2 bits por
//   píxel y 8020317C la expande a I4: cada byte da dos bytes de I4, con los píxeles en los bits 7-6,
//   5-4, 3-2 y 1-0 y el nivel de gris de c0..c3 (+44); sheetFullSize (+40) es el tamaño en I4;
// - el índice de un carácter ANSI es código - 0x20 (802028B8-802028D0); la hoja n empieza en
//   n * sheetSize (+20) y la celda en (índice % columnas, índice / columnas) (80202C8C-80202CD4).
// La textura I4 de la GameCube va en bloques de 8x8 píxeles, 4 bits por píxel, el izquierdo en el
// nibble alto.
//
// Uso: gatcha-fontgen <tipografía.ttf> <salida.bin>
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {

constexpr int kFirst = 0x20, kLast = 0xFF, kCount = kLast - kFirst + 1;
constexpr int kCell = 24;          // celda de 24x24
constexpr int kPixelHeight = 20;   // tamaño de la letra dentro de la celda
constexpr int kColumns = 21;
constexpr int kRows = (kCount + kColumns - 1) / kColumns;  // 11
constexpr int kSheetW = 512;       // >= 21 * 24 y múltiplo de 8
constexpr int kSheetH = kRows * kCell;                     // 264, múltiplo de 8
constexpr uint32_t kSheetI4 = kSheetW * kSheetH / 2;       // bytes de la hoja en I4
constexpr uint32_t kHeaderSize = 0x30;
constexpr uint32_t kWidthTable = kHeaderSize;              // un byte por carácter
constexpr uint32_t kSheetImage = 0x120;                    // alineado a 32
constexpr uint32_t kRomBytes = 0x3000;                     // lo que lee ReadFont
constexpr uint8_t kGrey[4] = {0x00, 0x55, 0xAA, 0xFF};

// Windows-1252: 0x80-0x9F según la tabla de la norma (0 = sin carácter); el resto es Latin-1.
constexpr uint16_t kCp1252High[32] = {
    0x20AC, 0,      0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160,
    0x2039, 0x0152, 0,      0x017D, 0,      0,      0x2018, 0x2019, 0x201C, 0x201D, 0x2022,
    0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0,      0x017E, 0x0178};

uint32_t codepoint(int c) { return (c >= 0x80 && c < 0xA0) ? kCp1252High[c - 0x80] : uint32_t(c); }

void put16(std::vector<uint8_t>& b, size_t at, uint32_t v) {
  b[at] = uint8_t(v >> 8);
  b[at + 1] = uint8_t(v);
}
void put32(std::vector<uint8_t>& b, size_t at, uint32_t v) {
  put16(b, at, v >> 16);
  put16(b, at + 2, v & 0xFFFF);
}

// Compresión Yay0 (la inversa de 802028EC): voraz, ventana de 4096 bytes, longitudes de 3 a 273.
std::vector<uint8_t> yay0(const std::vector<uint8_t>& in) {
  std::vector<uint32_t> masks;
  std::vector<uint8_t> links, chunks;
  uint32_t mask = 0;
  int bits = 0;
  auto bit = [&](bool literal) {
    mask = (mask << 1) | (literal ? 1u : 0u);
    if (++bits == 32) {
      masks.push_back(mask);
      mask = 0;
      bits = 0;
    }
  };
  const size_t n = in.size();
  std::vector<int> head(1 << 16, -1), prev(n, -1);
  auto hash = [&](size_t i) { return (uint32_t(in[i]) << 8 ^ uint32_t(in[i + 1]) << 4 ^ in[i + 2]) & 0xFFFF; };
  auto insert = [&](size_t i) {
    if (i + 2 < n) {
      const uint32_t h = hash(i);
      prev[i] = head[h];
      head[h] = int(i);
    }
  };
  size_t i = 0;
  while (i < n) {
    size_t best_len = 0, best_dist = 0;
    if (i + 2 < n) {
      int tries = 4096;
      for (int j = head[hash(i)]; j >= 0 && i - size_t(j) <= 4096 && tries-- > 0; j = prev[j]) {
        size_t l = 0;
        while (l < 273 && i + l < n && in[size_t(j) + l] == in[i + l])
          ++l;
        if (l > best_len) {
          best_len = l;
          best_dist = i - size_t(j);
        }
      }
    }
    if (best_len >= 3) {
      bit(false);
      const uint32_t d = uint32_t(best_dist - 1);
      if (best_len <= 17) {
        links.push_back(uint8_t(((best_len - 2) << 4) | (d >> 8)));
        links.push_back(uint8_t(d));
      } else {
        links.push_back(uint8_t(d >> 8));
        links.push_back(uint8_t(d));
        chunks.push_back(uint8_t(best_len - 18));
      }
      for (size_t k = 0; k < best_len; ++k)
        insert(i + k);
      i += best_len;
    } else {
      bit(true);
      chunks.push_back(in[i]);
      insert(i);
      ++i;
    }
  }
  if (bits) {
    masks.push_back(mask << (32 - bits));
  }
  std::vector<uint8_t> out(16 + masks.size() * 4);
  out[0] = 'Y', out[1] = 'a', out[2] = 'y', out[3] = '0';
  put32(out, 4, uint32_t(n));
  const uint32_t link_off = uint32_t(out.size());
  const uint32_t chunk_off = link_off + uint32_t(links.size());
  put32(out, 8, link_off);
  put32(out, 12, chunk_off);
  for (size_t k = 0; k < masks.size(); ++k)
    put32(out, 16 + k * 4, masks[k]);
  out.insert(out.end(), links.begin(), links.end());
  out.insert(out.end(), chunks.begin(), chunks.end());
  return out;
}

// Descompresión con el mismo algoritmo que 802028EC, para comprobar la salida.
std::vector<uint8_t> unyay0(const std::vector<uint8_t>& in) {
  auto get32 = [&](size_t at) {
    return uint32_t(in[at]) << 24 | uint32_t(in[at + 1]) << 16 | uint32_t(in[at + 2]) << 8 | in[at + 3];
  };
  const uint32_t size = get32(4);
  uint32_t link = get32(8), chunk = get32(12), mpos = 16, mask = 0;
  int left = 0;
  std::vector<uint8_t> out;
  while (out.size() < size) {
    if (left == 0) {
      mask = get32(mpos);
      mpos += 4;
      left = 32;
    }
    if (mask & 0x80000000u) {
      out.push_back(in[chunk++]);
    } else {
      const uint32_t l = uint32_t(in[link]) << 8 | in[link + 1];
      link += 2;
      const uint32_t count = (l >> 12) == 0 ? in[chunk++] + 18u : (l >> 12) + 2u;
      size_t from = out.size() - (l & 0xFFF) - 1;
      for (uint32_t k = 0; k < count; ++k)
        out.push_back(out[from + k]);
    }
    mask <<= 1;
    --left;
  }
  return out;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) {
    std::fprintf(stderr, "uso: gatcha-fontgen <tipografía.ttf> <salida.bin>\n");
    return 2;
  }
  std::ifstream f(argv[1], std::ios::binary);
  const std::vector<uint8_t> ttf((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  stbtt_fontinfo font;
  if (ttf.empty() || !stbtt_InitFont(&font, ttf.data(), stbtt_GetFontOffsetForIndex(ttf.data(), 0))) {
    std::fprintf(stderr, "gatcha-fontgen: no se puede leer %s\n", argv[1]);
    return 1;
  }
  const float scale = stbtt_ScaleForPixelHeight(&font, kPixelHeight);
  int asc, desc, gap;
  stbtt_GetFontVMetrics(&font, &asc, &desc, &gap);
  const int ascent = int(std::lround(asc * scale));
  const int descent = int(std::lround(-desc * scale));

  // Hoja en 8 bits por píxel (0-255) y anchos.
  std::vector<uint8_t> sheet(size_t(kSheetW) * kSheetH, 0);
  std::vector<uint8_t> widths(kCount, 0);
  int widest = 0;
  for (int idx = 0; idx < kCount; ++idx) {
    const uint32_t cp = codepoint(kFirst + idx);
    const int glyph = cp ? stbtt_FindGlyphIndex(&font, int(cp)) : 0;
    if (cp == 0 || (glyph == 0 && cp != 0x20))
      continue;  // sin carácter: celda vacía y ancho 0
    int adv, lsb;
    stbtt_GetGlyphHMetrics(&font, glyph, &adv, &lsb);
    const int w = std::clamp(int(std::lround(adv * scale)), 1, kCell);
    widths[size_t(idx)] = uint8_t(w);
    widest = std::max(widest, w);
    int x0, y0, x1, y1;
    stbtt_GetGlyphBitmapBox(&font, glyph, scale, scale, &x0, &y0, &x1, &y1);
    const int gw = x1 - x0, gh = y1 - y0;
    if (gw <= 0 || gh <= 0)
      continue;
    std::vector<uint8_t> bmp(size_t(gw) * gh);
    stbtt_MakeGlyphBitmap(&font, bmp.data(), gw, gh, gw, scale, scale, glyph);
    const int cx = (idx % kColumns) * kCell, cy = (idx / kColumns) * kCell;
    for (int y = 0; y < gh; ++y)
      for (int x = 0; x < gw; ++x) {
        const int px = std::max(0, x0) + x, py = ascent + y0 + y;
        if (px < 0 || px >= kCell || py < 0 || py >= kCell)
          continue;
        uint8_t& d = sheet[size_t(cy + py) * kSheetW + size_t(cx + px)];
        d = std::max(d, bmp[size_t(y) * gw + x]);
      }
  }

  // Fuente descomprimida: cabecera, anchos y hoja en 2 bits por píxel, en el orden de los bloques
  // de 8x8 de I4 (cada byte de 2 bits = dos bytes de I4 = cuatro píxeles seguidos del bloque).
  std::vector<uint8_t> raw(kSheetImage + kSheetI4 / 2, 0);
  put16(raw, 0x00, 0);              // fontType: ANSI
  put16(raw, 0x02, kFirst);
  put16(raw, 0x04, kLast);
  put16(raw, 0x06, 0x20);           // invalChar
  put16(raw, 0x08, uint32_t(ascent));
  put16(raw, 0x0A, uint32_t(descent));
  put16(raw, 0x0C, uint32_t(widest));
  put16(raw, 0x0E, 0);              // leading
  put16(raw, 0x10, kCell);
  put16(raw, 0x12, kCell);
  put32(raw, 0x14, kSheetI4);       // sheetSize (I4)
  put16(raw, 0x18, 0);              // sheetFormat: GX_TF_I4
  put16(raw, 0x1A, kColumns);
  put16(raw, 0x1C, kRows);
  put16(raw, 0x1E, kSheetW);
  put16(raw, 0x20, kSheetH);
  put16(raw, 0x22, kWidthTable);
  put32(raw, 0x24, kSheetImage);
  put32(raw, 0x28, kSheetI4);       // sheetFullSize (I4)
  for (int k = 0; k < 4; ++k)
    raw[0x2C + size_t(k)] = kGrey[k];
  std::copy(widths.begin(), widths.end(), raw.begin() + kWidthTable);
  size_t out = kSheetImage;
  int nib = 0;
  uint8_t acc = 0;
  for (int by = 0; by < kSheetH; by += 8)
    for (int bx = 0; bx < kSheetW; bx += 8)
      for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 8; ++x) {
          const uint8_t v = sheet[size_t(by + y) * kSheetW + size_t(bx + x)];
          acc = uint8_t(acc << 2 | ((v * 3 + 127) / 255));
          if (++nib == 4) {
            raw[out++] = acc;
            acc = 0;
            nib = 0;
          }
        }

  std::vector<uint8_t> packed = yay0(raw);
  if (unyay0(packed) != raw) {
    std::fprintf(stderr, "gatcha-fontgen: la compresión no se descomprime igual\n");
    return 1;
  }
  if (packed.size() > kRomBytes) {
    std::fprintf(stderr, "gatcha-fontgen: %zu bytes comprimidos, más de los 0x3000 que lee ReadFont\n",
                 packed.size());
    return 1;
  }
  packed.resize(kRomBytes, 0);
  std::ofstream o(argv[2], std::ios::binary);
  o.write(reinterpret_cast<const char*>(packed.data()), std::streamsize(packed.size()));
  if (!o) {
    std::fprintf(stderr, "gatcha-fontgen: no se puede escribir %s\n", argv[2]);
    return 1;
  }
  std::printf("gatcha-fontgen: %s (%d caracteres, %zu bytes descomprimidos)\n", argv[2], kCount, raw.size());
  return 0;
}
