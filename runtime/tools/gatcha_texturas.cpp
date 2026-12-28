// gatcha-texturas: genera las texturas HD a partir del disco del jugador (docs/TEXTURAS-HD.md).
//
//   gatcha-texturas genera <disco> <carpeta> [--modelo mezcla|pbrify] [--escala 2|4] [--modelos <carpeta>] [--hilos N]
//                   [--grafica N] [--maximo N] [--sin-comprimir]    las tres últimas, para pruebas
//        Sigue donde se quedó. Escribe «progreso HECHAS TOTAL» y, si no hay sitio, «faltan_mb N». Sale con 0 si está completo, 3 si se cancela
//        (Ctrl+C o SIGTERM), 4 sin gráfica con Vulkan, 5 sin espacio y 1 con otro fallo.
//   gatcha-texturas inventario <disco>            cuenta las texturas; no escribe nada
//   gatcha-texturas volcado <disco> <fichero>     para las pruebas: nombre, datos y RGBA de cada una (son datos del
//                                                 juego: nunca dentro del repositorio)
#include "disc.hpp"
#include "texturas/generate.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <filesystem>
#include <map>
#include <string>
#include <thread>

namespace {

std::atomic<bool> g_cancel{false};
void on_signal(int) { g_cancel = true; }

std::filesystem::path as_path(const char* s) { return std::filesystem::path(reinterpret_cast<const char8_t*>(s)); }

int fail(const std::string& why, int code = 1) {
  std::fprintf(stderr, "gatcha-texturas: %s\n", why.c_str());
  return code;
}

int usage() {
  std::fprintf(stderr, "uso: gatcha-texturas genera <disco> <carpeta> [--modelo mezcla|pbrify] [--escala 2|4]\n"
                       "     gatcha-texturas inventario <disco>\n     gatcha-texturas volcado <disco> <fichero>\n");
  return 2;
}

int run_generate(const gatcha::Disc& disc, const std::vector<gatcha::hd::Texture>& textures, int argc, char* argv[]) {
  gatcha::hd::Options o;
  o.out = as_path(argv[3]);
  o.models = as_path(argv[0]).parent_path() / "modelos";
  for (int i = 4; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "--sin-comprimir") {
      o.keep_raw = true;
      continue;
    }
    if (i + 1 >= argc)
      return usage();
    const std::string v = argv[++i];
    if (a == "--modelo" && (v == "mezcla" || v == "pbrify"))
      o.model = v == "mezcla" ? gatcha::hd::Model::Mix : gatcha::hd::Model::Pbrify;
    else if (a == "--escala" && (v == "2" || v == "4"))
      o.scale = unsigned(v[0] - '0');
    else if (a == "--modelos")
      o.models = as_path(argv[i]);
    else if (a == "--hilos")
      o.threads = unsigned(std::atoi(v.c_str()));
    else if (a == "--grafica")
      o.gpu = std::atoi(v.c_str());
    else if (a == "--maximo")
      o.limit = size_t(std::atoi(v.c_str()));
    else
      return usage();
  }
  std::signal(SIGINT, on_signal);
  std::signal(SIGTERM, on_signal);
#ifdef SIGBREAK
  std::signal(SIGBREAK, on_signal);
#endif
  gatcha::hd::Result r;
  std::string error;
  auto last = std::chrono::steady_clock::now();
  const auto status = gatcha::hd::generate(textures, gatcha::fnv1a64(disc.dol()), o, g_cancel, [&](size_t done, size_t total) {
    const auto now = std::chrono::steady_clock::now();
    if (done == total || now - last > std::chrono::milliseconds(250)) {
      last = now;
      std::printf("progreso %zu %zu\n", done, total);
      if (std::fflush(stdout) != 0)
        g_cancel = true;  // quien lo lanzó ya no está
    }
  }, r, error);
  std::printf("%zu nuevas, %zu que ya estaban y %zu como la original, de %zu; %.1f MB en %.1f s\n", r.made, r.reused, r.original,
              r.total, double(r.bytes) / 1e6, r.seconds);
  switch (status) {
  case gatcha::hd::Status::Ok: return 0;
  case gatcha::hd::Status::Cancelled: return fail("cancelado; se puede seguir más tarde", 3);
  case gatcha::hd::Status::NoGpu: return fail(error, 4);
  case gatcha::hd::Status::NoSpace:
    std::printf("faltan_mb %llu\n", (unsigned long long)r.missing_mb);
    std::fflush(stdout);
    return fail(error, 5);
  default: return fail(error);
  }
}

}  // namespace

int main(int argc, char* argv[]) {
  const bool dump = argc == 4 && std::strcmp(argv[1], "volcado") == 0;
  const bool make = argc >= 4 && std::strcmp(argv[1], "genera") == 0;
  if (!dump && !make && !(argc == 3 && std::strcmp(argv[1], "inventario") == 0))
    return usage();
  gatcha::Disc disc;
  std::string error;
  if (!disc.open(argv[2], error))
    return fail(error);
  const auto textures = gatcha::hd::extract(disc, std::thread::hardware_concurrency(), {}, error);
  if (textures.empty())
    return fail(error);
  if (make)
    return run_generate(disc, textures, argc, argv);
  std::map<int, std::array<double, 2>> kinds;
  size_t uses = 0;
  std::ofstream out;
  if (dump)
    out.open(argv[3], std::ios::binary);
  for (const auto& t : textures) {
    auto& k = kinds[int(t.kind)];
    k[0] += 1;
    k[1] += double(t.width) * t.height / 1e6;
    uses += t.uses;
    if (dump) {
      const auto pixels = gatcha::hd::decode(t);
      out << t.name << ' ' << t.width << ' ' << t.height << ' ' << int(t.kind) << ' ' << int(t.wrap_s) << ' ' << int(t.wrap_t) << ' '
          << t.entry << '\n';
      out.write(reinterpret_cast<const char*>(pixels.data()), std::streamsize(pixels.size()));
    }
  }
  if (dump && !out.flush())
    return fail("no se puede escribir " + std::string(argv[3]));
  static const char* const names[] = {"para ampliar", "textos", "máscaras"};
  for (const auto& [kind, k] : kinds)
    std::printf("%-13s %5.0f  %6.2f Mtexel\n", names[kind], k[0], k[1]);
  std::printf("%zu texturas, %zu referencias\n", textures.size(), uses);
  return 0;
}
