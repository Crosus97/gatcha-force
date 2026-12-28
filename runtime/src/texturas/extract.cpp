#include "texturas/extract.hpp"

#include "disc.hpp"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <optional>
#include <thread>
#include <tuple>
#include <unordered_set>

#include <xxhash.h>

namespace gatcha::hd {
namespace {

using Bytes = std::span<const uint8_t>;
constexpr size_t kSector = 0x800;
constexpr uint32_t kTplMagic = 0x0020AF30;

uint32_t be16(Bytes b, size_t o) { return uint32_t(b[o]) << 8 | b[o + 1]; }
uint32_t be32(Bytes b, size_t o) { return be16(b, o) << 16 | be16(b, o + 2); }

float bef(Bytes b, size_t o) {
  const uint32_t v = be32(b, o);
  float f;
  std::memcpy(&f, &v, 4);
  return f;
}

struct Block {
  uint8_t w, h, bytes;
};

const Block* block(uint32_t format) {
  static constexpr Block k[] = {{8, 8, 32}, {8, 4, 32}, {8, 4, 32}, {4, 4, 32}, {4, 4, 32}, {4, 4, 32}, {4, 4, 64}, {},
                                {8, 8, 32}, {8, 4, 32}, {4, 4, 32}, {},         {},         {},         {8, 8, 32}};
  return format < std::size(k) && k[format].w ? &k[format] : nullptr;
}

bool indexed(uint32_t format) { return format >= 8 && format <= 10; }

// Tamaño del nivel 0, o 0 si el formato o las medidas no valen.
size_t level_size(uint32_t format, uint32_t w, uint32_t h) {
  const Block* b = block(format);
  if (!b || !w || !h || w > 1024 || h > 1024)
    return 0;
  return size_t((w + b->w - 1) / b->w) * ((h + b->h - 1) / b->h) * b->bytes;
}

struct Palette {
  uint32_t format, count, offset;
};

using Key = std::tuple<uint64_t, uint64_t, bool, uint16_t, uint16_t, uint8_t>;
struct Found {
  Key key;
  Texture texture;
};

void add(std::vector<Found>& out, Bytes b, uint32_t format, uint32_t w, uint32_t h, size_t offset,
         const std::optional<Palette>& palette, uint32_t wrap_s, uint32_t wrap_t, uint32_t mips, bool tpl, uint16_t entry) {
  const size_t size = level_size(format, w, h);
  if (!size || offset > b.size() || size > b.size() - offset)
    return;
  const Bytes image = b.subspan(offset, size);
  Texture t;
  t.width = uint16_t(w);
  t.height = uint16_t(h);
  t.format = uint8_t(format);
  t.mips = uint8_t(mips);
  t.wrap_s = uint8_t(wrap_s);
  t.wrap_t = uint8_t(wrap_t);
  t.entry = entry;
  const uint64_t hash = XXH64(image.data(), size, 0);
  uint64_t palette_hash = 0;
  bool has_palette = false;
  if (indexed(format) && palette && size_t(palette->offset) + 2 * size_t(palette->count) <= b.size()) {
    // Como Dolphin: solo cuentan los colores entre el menor y el mayor índice que usa la imagen.
    uint32_t lo = ~0u, hi = 0;
    auto use = [&](uint32_t v) { lo = std::min(lo, v), hi = std::max(hi, v); };
    if (format == 8)
      for (uint8_t v : image)
        use(v & 15), use(v >> 4);
    else if (format == 9)
      for (uint8_t v : image)
        use(v);
    else
      for (size_t i = 0; i + 1 < size; i += 2)
        use(be16(image, i) & 0x3FFF);
    if (hi < palette->count)
      palette_hash = XXH64(b.data() + palette->offset + 2 * size_t(lo), 2 * size_t(hi - lo + 1), 0);
    has_palette = true;
    t.palette_format = uint8_t(palette->format);
    const Bytes colors = b.subspan(palette->offset, 2 * size_t(palette->count));
    t.palette.assign(colors.begin(), colors.end());
  }
  char name[96];
  int n = std::snprintf(name, sizeof name, "tex1_%ux%u%s_%016llx", w, h, mips > 1 ? "_m" : "", (unsigned long long)hash);
  if (indexed(format))
    n += std::snprintf(name + n, sizeof name - n, "_%016llx", (unsigned long long)palette_hash);
  std::snprintf(name + n, sizeof name - n, "_%u", format);
  t.name = name;
  if (format <= 1)
    t.kind = Kind::Mask;
  else if ((format == 2 || format == 8) && (tpl || !((entry >= 443 && entry <= 481) || entry == 2497)))
    t.kind = Kind::Text;
  t.data.assign(image.begin(), image.end());
  out.push_back({{hash, palette_hash, has_palette, t.width, t.height, t.format}, std::move(t)});
}

void read_tpl(std::vector<Found>& out, Bytes d, uint16_t entry) {
  if (d.size() < 12)
    return;
  const uint32_t count = be32(d, 4), table = be32(d, 8);
  for (uint32_t i = 0; i < count && size_t(table) + 8 * size_t(i) + 8 <= d.size(); ++i) {
    const uint32_t image = be32(d, table + 8 * i), pal = be32(d, table + 8 * i + 4);
    if (size_t(image) + 36 > d.size() || (pal && size_t(pal) + 12 > d.size()))
      continue;
    std::optional<Palette> palette;
    if (pal)
      palette = Palette{be32(d, pal + 4), be16(d, pal), be32(d, pal + 8)};
    const uint32_t min_filter = be32(d, image + 20);
    add(out, d, be32(d, image + 4), be16(d, image + 2), be16(d, image), be32(d, image + 8), palette, be32(d, image + 12),
        be32(d, image + 16), min_filter >= 2 ? d[image + 34] + 1u : 1u, true, entry);
  }
}

// Archivo HSD: las texturas se localizan por la tabla de recolocación. false si no lo es.
bool read_hsd(std::vector<Found>& out, Bytes d, uint16_t entry, bool model) {
  if (d.size() < 0x20)
    return false;
  const uint64_t size = be32(d, 0), body = be32(d, 4), relocs = be32(d, 8), roots = be32(d, 12), externs = be32(d, 16);
  if (size <= 0x20 || size > d.size() || !relocs || body + relocs * 4 + 0x20 > size || roots + externs == 0 ||
      roots >= 200 || externs >= 200)
    return false;
  std::vector<uint32_t> pointers(relocs);
  for (size_t i = 0; i < relocs; ++i) {
    pointers[i] = be32(d, 0x20 + body + 4 * i);
    if (uint64_t(pointers[i]) + 4 > body)
      return false;
  }
  const Bytes b = d.subspan(0x20, body);
  const std::unordered_set<uint32_t> known(pointers.begin(), pointers.end());
  struct Image {
    uint32_t offset, w, h, format, mips;
  };
  std::vector<uint32_t> order;
  std::map<uint32_t, Image> images;  // HSD_ImageDesc: datos, ancho, alto, formato, mipmap, LOD mínimo y máximo
  for (uint32_t p : pointers) {
    if (uint64_t(p) + 0x18 > body || images.count(p))
      continue;
    bool clean = true;
    for (uint32_t k = 4; k <= 20; k += 4)
      clean &= !known.count(p + k);
    const Image im{be32(b, p), be16(b, p + 4), be16(b, p + 6), be32(b, p + 8), be32(b, p + 12)};
    const float lo = bef(b, p + 16), hi = bef(b, p + 20);
    const size_t bytes = level_size(im.format, im.w, im.h);
    if (!clean || im.offset % 32 || im.mips > 1 || !(lo >= 0 && lo <= 10 && hi >= 0 && hi <= 10) || !bytes ||
        im.offset + uint64_t(bytes) > body)
      continue;
    images[p] = {im.offset, im.w, im.h, im.format, im.mips ? uint32_t(hi) + 1 : 1};
    order.push_back(p);
  }
  auto palette = [&](uint32_t p) -> std::optional<Palette> {  // HSD_TlutDesc: datos, formato, nombre, entradas
    if (!known.count(p) || uint64_t(p) + 14 > body)
      return std::nullopt;
    const Palette pal{be32(b, p + 4), be16(b, p + 12), be32(b, p)};
    if (pal.format >= 3 || !pal.count || pal.count > 16384 || pal.offset + 2ull * pal.count > body)
      return std::nullopt;
    return pal;
  };
  std::unordered_set<uint32_t> used;
  auto put = [&](uint32_t p, const std::optional<Palette>& pal, uint32_t s, uint32_t t) {
    const Image& im = images.at(p);
    const size_t before = out.size();
    add(out, b, im.format, im.w, im.h, im.offset, pal, s, t, im.mips, false, entry);
    if (out.size() > before) {
      used.insert(p);
      if (model && out.back().texture.kind == Kind::Text)
        out.back().texture.kind = Kind::Art;
    }
  };
  for (uint32_t p : pointers) {
    const uint32_t first = be32(b, p);
    if (images.count(first) && p >= 0x4C && uint64_t(p) + 16 <= body && be32(b, p - 0x18) < 3 && be32(b, p - 0x14) < 3)
      put(first, known.count(p + 4) ? palette(be32(b, p + 4)) : std::nullopt, be32(b, p - 0x18), be32(b, p - 0x14));  // HSD_TObj + 0x4C
    if (known.count(p + 4) && uint64_t(p) + 12 <= body) {  // HSD_TexAnim: tablas de imágenes y de paletas
      const uint32_t n = be16(b, p + 8), npal = be16(b, p + 10), table = be32(b, p + 4);
      if (!n || n > 512 || first + 4ull * n > body)
        continue;
      bool all = true;
      for (uint32_t k = 0; all && k < n; ++k)
        all = known.count(first + 4 * k) && images.count(be32(b, first + 4 * k));
      if (!all)
        continue;
      std::vector<std::optional<Palette>> pals;
      for (uint32_t k = 0; k < npal; ++k)
        if (known.count(table + 4 * k) && uint64_t(table) + 4ull * k + 4 <= body)
          pals.push_back(palette(be32(b, table + 4 * k)));
      for (uint32_t k = 0; k < n; ++k)
        put(be32(b, first + 4 * k), k < pals.size() ? pals[k] : pals.empty() ? std::nullopt : pals[0], 0, 0);
    }
  }
  for (uint32_t p : order)
    if (!used.count(p))
      put(p, std::nullopt, 0, 0);
  return true;
}

void read_piece(std::vector<Found>& out, Bytes d, uint16_t entry) {
  if (d.size() >= 4 && be32(d, 0) == kTplMagic)
    return read_tpl(out, d, entry);
  // El HSD puede ir detrás de una cabecera; en los modelos, a partir de 0x100.
  for (size_t at = 0; at < 0x400 && at + 0x20 < d.size(); at += 0x20)
    if (read_hsd(out, d.subspan(at), entry, at == 0x100))
      return;
}

bool read_entry(std::vector<Found>& out, Bytes e, uint16_t entry) {
  const uint32_t count = e.size() >= kSector ? be32(e, 0) : 0;
  if (count >= 1 && count <= 64) {
    uint64_t sectors = 1;
    bool valid = true;
    for (uint32_t k = 0; k < count; ++k) {
      const uint32_t s = be32(e, 4 + 4 * k);
      valid &= !(s & ~0x40000FFFu);
      sectors += s & 0xFFF;
    }
    if (valid && sectors * kSector == e.size()) {
      size_t pos = kSector;
      std::vector<uint8_t> piece;
      for (uint32_t k = 0; k < count; ++k) {
        const uint32_t s = be32(e, 4 + 4 * k);
        const Bytes raw = e.subspan(pos, (s & 0xFFF) * kSector);
        pos += raw.size();
        if (raw.empty())
          continue;
        if (s >> 30) {
          if (!unpack(raw, piece))
            return false;
          read_piece(out, piece, entry);
        } else {
          read_piece(out, raw, entry);
        }
      }
      return true;
    }
  }
  read_piece(out, e, entry);
  return true;
}

struct Rgba {
  uint8_t r, g, b, a;
};

Rgba rgb565(uint32_t v) {
  const uint32_t r = v >> 11, g = v >> 5 & 63, b = v & 31;
  return {uint8_t(r << 3 | r >> 2), uint8_t(g << 2 | g >> 4), uint8_t(b << 3 | b >> 2), 255};
}

Rgba rgb5a3(uint32_t v) {
  if (v & 0x8000) {
    const uint32_t r = v >> 10 & 31, g = v >> 5 & 31, b = v & 31;
    return {uint8_t(r << 3 | r >> 2), uint8_t(g << 3 | g >> 2), uint8_t(b << 3 | b >> 2), 255};
  }
  const uint32_t a = v >> 12 & 7;
  return {uint8_t((v >> 8 & 15) * 17), uint8_t((v >> 4 & 15) * 17), uint8_t((v & 15) * 17), uint8_t(a << 5 | a << 2 | a >> 1)};
}

Rgba color16(uint32_t format, uint32_t v) {  // IA8, RGB565 y RGB5A3, también en las paletas
  if (format == 0)
    return {uint8_t(v), uint8_t(v), uint8_t(v), uint8_t(v >> 8)};
  return format == 1 ? rgb565(v) : rgb5a3(v);
}

// Busca un fichero de la FST por su nombre, sin carpeta. No va en Disc a propósito: gatcha-dol lleva disc.cpp, y si su
// ejecutable cambia, --prepare compila el juego otra vez (tools_identity en launcher/main.cpp).
bool find_file(std::span<const uint8_t> fst, const std::string& name, uint64_t& start, uint64_t& size) {
  const auto word = [&](size_t o) {
    return uint32_t(fst[o]) << 24 | uint32_t(fst[o + 1]) << 16 | uint32_t(fst[o + 2]) << 8 | fst[o + 3];
  };
  if (fst.size() < 12)
    return false;
  const size_t names = size_t(word(8)) * 12;
  for (size_t e = 12; e < names && names <= fst.size(); e += 12) {
    const size_t at = names + (word(e) & 0xFFFFFFu);
    if (fst[e] != 0 || at + name.size() >= fst.size() || fst[at + name.size()] != 0 ||
        std::memcmp(&fst[at], name.data(), name.size()) != 0)
      continue;
    start = word(e + 4);
    size = word(e + 8);
    return true;
  }
  return false;
}

}  // namespace

size_t unpack(Bytes in, std::vector<uint8_t>& out) {
  out.clear();
  if (in.size() < 2)
    return 0;
  size_t pos = 0;
  const size_t end = in.size() - 1;
  while (pos < end) {
    const uint32_t control = be16(in, pos);
    pos += 2;
    for (int bit = 15; bit >= 0; --bit) {
      if (pos >= end)
        return 0;
      if (!(control >> bit & 1)) {
        out.push_back(in[pos]);
        out.push_back(in[pos + 1]);
        pos += 2;
        continue;
      }
      const uint32_t token = be16(in, pos);
      pos += 2;
      size_t length = token >> 11;
      const size_t back = (token & 0x7FF) * 2;
      if (!length) {
        if (pos >= end)
          return 0;
        length = be16(in, pos);
        pos += 2;
      }
      if (!back)
        return pos;
      if (back > out.size())
        return 0;
      for (size_t from = out.size() - back, n = length * 2; n; --n, ++from)
        out.push_back(uint8_t(out[from]));
    }
  }
  return 0;
}

std::vector<Texture> extract(const Disc& disc, unsigned threads, const std::function<bool(size_t, size_t)>& progress,
                             std::string& error) {
  uint64_t base = 0, afs_size = 0;
  if (!find_file(disc.fst(), "afs_data.afs", base, afs_size)) {
    error = "el disco no contiene afs_data.afs";
    return {};
  }
  std::vector<uint8_t> head(8);
  if (!disc.read(base, head, error))
    return {};
  auto little = [](Bytes b, size_t o) {
    return uint32_t(b[o]) | uint32_t(b[o + 1]) << 8 | uint32_t(b[o + 2]) << 16 | uint32_t(b[o + 3]) << 24;
  };
  const uint32_t count = little(head, 4);
  if (std::memcmp(head.data(), "AFS", 4) != 0 || !count || count > 0xFFFF || 8 + 8ull * count > afs_size) {
    error = "afs_data.afs no tiene el formato esperado";
    return {};
  }
  std::vector<uint8_t> table(8 * size_t(count));
  if (!disc.read(base + 8, table, error))
    return {};

  // El disco se lee desde este hilo; los demás descomprimen y buscan.
  std::vector<std::vector<Found>> found(count);
  threads = std::clamp(threads, 1u, 16u);
  bool stop = false;
  std::atomic<bool> bad{false};
  for (uint32_t first = 0; first < count && !stop && !bad;) {
    std::vector<std::vector<uint8_t>> batch;
    size_t bytes = 0;
    while (first + batch.size() < count && bytes < (48u << 20)) {
      const size_t i = first + batch.size();
      const uint32_t offset = little(table, 8 * i), size = little(table, 8 * i + 4);
      std::vector<uint8_t> e(size);
      if (uint64_t(offset) + size > afs_size) {
        error = "afs_data.afs está incompleto";
        return {};
      }
      if (size && !disc.read(base + offset, e, error))
        return {};
      bytes += size;
      batch.push_back(std::move(e));
    }
    std::atomic<size_t> next{0};
    std::vector<std::thread> pool;
    for (unsigned t = 0; t < threads; ++t)
      pool.emplace_back([&] {
        for (size_t k; (k = next++) < batch.size();)
          if (!batch[k].empty() && !read_entry(found[first + k], batch[k], uint16_t(first + k)))
            bad = true;
      });
    for (auto& t : pool)
      t.join();
    first += uint32_t(batch.size());
    if (progress && !progress(first, count))
      stop = true;
  }
  if (bad || stop) {
    error = stop ? "cancelado" : "una entrada de afs_data.afs no se puede descomprimir";
    return {};
  }

  std::vector<Texture> out;
  std::map<Key, size_t> seen;
  for (auto& list : found)
    for (Found& f : list) {
      const auto [it, fresh] = seen.emplace(f.key, out.size());
      if (fresh) {
        out.push_back(std::move(f.texture));
        continue;
      }
      Texture& t = out[it->second];
      ++t.uses;
      if (f.texture.wrap_s || f.texture.wrap_t) {
        t.wrap_s = f.texture.wrap_s;
        t.wrap_t = f.texture.wrap_t;
      }
    }
  if (out.empty())
    error = "afs_data.afs no tiene texturas";
  return out;
}

std::vector<uint8_t> decode(const Texture& t) {
  const uint32_t w = t.width, h = t.height;
  std::vector<uint8_t> out(size_t(w) * h * 4);
  const Block* bl = block(t.format);
  if (!bl || t.data.size() < level_size(t.format, w, h))
    return out;
  auto put = [&](uint32_t x, uint32_t y, Rgba c) {
    if (x < w && y < h)
      std::memcpy(&out[(size_t(y) * w + x) * 4], &c, 4);
  };
  auto gray = [](uint32_t v) { return Rgba{uint8_t(v), uint8_t(v), uint8_t(v), uint8_t(v)}; };
  auto index = [&](uint32_t v) {
    if (t.palette.empty()) {
      const uint8_t g = uint8_t(t.format == 8 ? v * 17 : v);
      return Rgba{g, g, g, 255};
    }
    return 2 * size_t(v) + 1 < t.palette.size() ? color16(t.palette_format, be16(t.palette, 2 * size_t(v))) : Rgba{};
  };
  const Bytes d = t.data;
  size_t o = 0;
  for (uint32_t by = 0; by < h; by += bl->h)
    for (uint32_t bx = 0; bx < w; bx += bl->w, o += bl->bytes) {
      if (t.format == 14) {  // CMPR: cuatro bloques DXT1 de 4x4
        for (uint32_t s = 0; s < 4; ++s) {
          const size_t q = o + 8 * s;
          const uint32_t a = be16(d, q), b = be16(d, q + 2), bits = be32(d, q + 4);
          const Rgba ca = rgb565(a), cb = rgb565(b);
          Rgba c[4] = {ca, cb, {}, {}};
          auto mix = [&](uint32_t m, uint32_t n, uint32_t shift, uint8_t alpha) {
            return Rgba{uint8_t((ca.r * m + cb.r * n) >> shift), uint8_t((ca.g * m + cb.g * n) >> shift),
                        uint8_t((ca.b * m + cb.b * n) >> shift), alpha};
          };
          c[2] = a > b ? mix(5, 3, 3, 255) : mix(1, 1, 1, 255);
          c[3] = a > b ? mix(3, 5, 3, 255) : mix(1, 1, 1, 0);
          for (uint32_t i = 0; i < 16; ++i)
            put(bx + (s & 1) * 4 + (i & 3), by + (s >> 1) * 4 + (i >> 2), c[bits >> (30 - 2 * i) & 3]);
        }
        continue;
      }
      for (uint32_t i = 0; i < uint32_t(bl->w) * bl->h; ++i) {
        const uint32_t x = bx + i % bl->w, y = by + i / bl->w;
        const uint32_t nibble = i & 1 ? d[o + i / 2] & 15 : d[o + i / 2] >> 4;
        switch (t.format) {
        case 0: put(x, y, gray(nibble * 17)); break;
        case 1: put(x, y, gray(d[o + i])); break;
        case 2: {
          const uint8_t v = uint8_t((d[o + i] & 15) * 17);
          put(x, y, {v, v, v, uint8_t((d[o + i] >> 4) * 17)});
          break;
        }
        case 3:
        case 4:
        case 5: put(x, y, color16(t.format - 3, be16(d, o + 2 * i))); break;
        case 6: put(x, y, {d[o + 2 * i + 1], d[o + 32 + 2 * i], d[o + 33 + 2 * i], d[o + 2 * i]}); break;
        case 8: put(x, y, index(nibble)); break;
        case 9: put(x, y, index(d[o + i])); break;
        case 10: put(x, y, index(be16(d, o + 2 * i) & 0x3FFF)); break;
        default: break;
        }
      }
    }
  return out;
}

}  // namespace gatcha::hd
