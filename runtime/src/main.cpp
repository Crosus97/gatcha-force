// Runtime nativo de Gatcha Force (docs/RUNTIME-NATIVO.md, 17).
//
// Paso 2 del M0: carga el main.dol de la ISO del jugador con nod, prepara la memoria como el
// IPL y el apploader (sin IPL) y ejecuta el módulo traducido en su propio hilo hasta que algo lo
// para (la red de seguridad imprime dónde). La ventana de aurora sigue en el hilo principal.
// Sin módulo (configurado sin GATCHA_ISO) solo abre la ventana, como en el paso 1.
//
// Uso: gatcha-runtime [--iso <imagen>] [--console devkit|retail|0xVALOR] [--frames N]
//   --iso     imagen del disco (por defecto, la que se usó para generar el módulo)
//   --console tipo de consola que ve el juego (por defecto devkit, como Dolphin; retail = venta)
//   --prueba-alarmas  en DVDInit, prueba de alarmas, espera y paradas del host (paso 4)
//   --prueba-disco    en GXInit, prueba de lecturas de disco con nod (paso 5)
//   --prueba-fpu      en GXInit, dos hilos que usan la FPU (cambio de FPU nativo, 17.12)
//   --sin-espera      el bucle de espera del SDK da vueltas en vez de dormir (para comparar)
//   --frames  cierra la ventana tras N fotogramas (para las pruebas)
//   --volcado-gx DIR N  guarda en DIR la FIFO capturada y la traducida de los N primeros fotogramas
//   --congelar N      tras presentar el fotograma N del juego deja de pedir más (para capturarlo)
#include <aurora/aurora.h>
#include <aurora/event.h>
#include <aurora/main.h>
#include <dolphin/gx.h>

#if GATCHA_HAVE_MODULE
#include "disc.hpp"
#include "guest.hpp"

#include <SDL3/SDL_filesystem.h>

#include <fstream>
#include <iterator>
#endif

#include <vector>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>

namespace {

void log_callback(AuroraLogLevel level, const char* module, const char* message, unsigned int len) {
  const char* name = "?";
  switch (level) {
  case LOG_DEBUG: name = "DEBUG"; break;
  case LOG_INFO: name = "INFO"; break;
  case LOG_WARNING: name = "WARNING"; break;
  case LOG_ERROR: name = "ERROR"; break;
  case LOG_FATAL: name = "FATAL"; break;
  }
  if (level == LOG_DEBUG)
    return;
  std::fprintf(level >= LOG_ERROR ? stderr : stdout, "[%s %s] %.*s\n", name, module, static_cast<int>(len),
               message);
  if (level == LOG_FATAL) {
    std::fflush(nullptr);
    std::abort();
  }
}

const char* backend_name(AuroraBackend backend) {
  switch (backend) {
  case BACKEND_D3D11: return "D3D11";
  case BACKEND_D3D12: return "D3D12";
  case BACKEND_METAL: return "Metal";
  case BACKEND_VULKAN: return "Vulkan";
  case BACKEND_OPENGL: return "OpenGL";
  case BACKEND_OPENGLES: return "OpenGL ES";
  case BACKEND_WEBGPU: return "WebGPU";
  case BACKEND_NULL: return "nulo";
  default: return "automático";
  }
}

}  // namespace

int main(int argc, char* argv[]) {
  long max_frames = -1;
#if GATCHA_HAVE_MODULE
  std::string iso = GATCHA_DEFAULT_ISO;
  uint32_t console_type = gatcha::Guest::kConsoleDevkit;
  bool alarm_test = false, idle_sleep = true, dvd_test = false, fpu_test = false;
  std::string gx_dump_dir;
  int gx_dump_frames = 0;
  long freeze_at = -1;
#endif
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
      max_frames = std::strtol(argv[++i], nullptr, 10);
#if GATCHA_HAVE_MODULE
    } else if (std::strcmp(argv[i], "--iso") == 0 && i + 1 < argc) {
      iso = argv[++i];
    } else if (std::strcmp(argv[i], "--prueba-alarmas") == 0) {
      alarm_test = true;
    } else if (std::strcmp(argv[i], "--prueba-disco") == 0) {
      dvd_test = true;
    } else if (std::strcmp(argv[i], "--prueba-fpu") == 0) {
      fpu_test = true;
    } else if (std::strcmp(argv[i], "--volcado-gx") == 0 && i + 2 < argc) {
      gx_dump_dir = argv[++i];
      gx_dump_frames = std::atoi(argv[++i]);
    } else if (std::strcmp(argv[i], "--congelar") == 0 && i + 1 < argc) {
      freeze_at = std::strtol(argv[++i], nullptr, 10);
    } else if (std::strcmp(argv[i], "--sin-espera") == 0) {
      idle_sleep = false;
    } else if (std::strcmp(argv[i], "--console") == 0 && i + 1 < argc) {
      const char* v = argv[++i];
      if (std::strcmp(v, "devkit") == 0) {
        console_type = gatcha::Guest::kConsoleDevkit;
      } else if (std::strcmp(v, "retail") == 0) {
        console_type = gatcha::Guest::kConsoleRetail;
      } else {
        char* end = nullptr;
        const unsigned long n = std::strtoul(v, &end, 0);
        if (end == v || *end != '\0' || n > 0xFFFFFFFFul) {
          std::fprintf(stderr, "gatcha-runtime: --console espera devkit, retail o un número: %s\n", v);
          return 2;
        }
        console_type = uint32_t(n);
      }
#endif
    }
  }

#if GATCHA_HAVE_MODULE
  // Primero el disco y la memoria: si fallan, no hace falta abrir la ventana.
  static gatcha::Disc disc;
  static gatcha::Guest guest;
  std::string error;
  if (!disc.open(iso, error) || !guest.load(disc, console_type, error)) {
    std::fprintf(stderr, "gatcha-runtime: %s\n", error.c_str());
    return 1;
  }
  guest.alarm_test = alarm_test;
  guest.idle_sleep = idle_sleep;
  guest.dvd_test = dvd_test;
  guest.fpu_test = fpu_test;
  guest.gx().dump_dir = gx_dump_dir;
  guest.gx().dump_frames = gx_dump_frames;
#endif

  AuroraConfig config{};
  config.appName = "Gatcha Force";
  config.logCallback = &log_callback;
  config.vsync = true;
  config.emulateXfb = true;  // el juego presenta con su copia a la XFB (GXCopyDisp)
  const AuroraInfo info = aurora_initialize(argc, argv, &config);
  std::printf("gatcha-runtime: backend %s, ventana %ux%u\n", backend_name(info.backend), info.windowSize.width,
              info.windowSize.height);
  std::fflush(stdout);

#if GATCHA_HAVE_MODULE
  // Fuente del sistema que el juego lee de la ROM del IPL (__OSReadROM): la genera la compilación
  // (gatcha-fontgen, Droid Sans) junto al ejecutable. docs/RUNTIME-NATIVO.md, 17.16.
  {
    const char* base = SDL_GetBasePath();
    const std::string path = std::string(base ? base : "") + "font_ansi.bin";
    std::ifstream f(path, std::ios::binary);
    std::vector<uint8_t> font((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (font.size() != gatcha::Guest::kRomFontAnsiSize) {
      std::fprintf(stderr, "gatcha-runtime: falta la fuente del sistema %s (la genera la compilación)\n",
                   path.c_str());
      return 1;
    }
    guest.set_rom_font_ansi(std::move(font));
  }
  std::thread cpu([] { guest.run(); });
  cpu.detach();  // Guest::run no vuelve: la parada imprime el informe y termina el proceso
#endif

  long frames = 0;
  bool exiting = false;
#if GATCHA_HAVE_MODULE
  std::vector<uint8_t> game_frame;
  long game_frames = 0;
#endif
  while (!exiting) {
    const AuroraEvent* event = aurora_update();
    while (event != nullptr && event->type != AURORA_NONE) {
      if (event->type == AURORA_EXIT) exiting = true;
      ++event;
    }
    if (exiting || !aurora_begin_frame()) continue;
#if GATCHA_HAVE_MODULE
    // Puente GX (17.13): el siguiente fotograma del juego, ya traducido, va a la FIFO de aurora
    // con su API pública; aurora_end_frame lo procesa y presenta su copia a la XFB. aurora empieza
    // cada fotograma de la ventana desde cero: si el juego no ha cerrado uno nuevo (o con
    // --congelar), se vuelve a enviar el último, como la XFB que sigue en pantalla en la consola.
    if ((freeze_at < 0 || game_frames < freeze_at) && guest.gx().take_frame(game_frame)) {
      if (++game_frames == freeze_at) {
        std::printf("[gx] fotograma %ld del juego presentado: congelado\n", game_frames);
        std::fflush(stdout);
      }
    }
    {
      const uint8_t* p = game_frame.data();
      size_t n = game_frame.size();
      for (; n >= 4; p += 4, n -= 4)
        GXCmd1u32(uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]);
      for (; n > 0; ++p, --n)
        GXCmd1u8(*p);
    }
#else
    // Fondo liso: sin módulo no hay juego que dibuje.
    GXSetCopyClear(GXColor{24, 24, 40, 255}, GX_MAX_Z24);
#endif
    aurora_end_frame();
    if (max_frames >= 0 && ++frames >= max_frames) exiting = true;
  }

#if GATCHA_HAVE_MODULE
  // El hilo del juego ve la petición, imprime el informe y termina el proceso.
  guest.stop_requested = true;
  for (;;)
    std::this_thread::sleep_for(std::chrono::seconds(1));
#else
  aurora_shutdown();
  std::printf("gatcha-runtime: %ld fotogramas, salida normal\n", frames);
  return 0;
#endif
}
