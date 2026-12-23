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
#include <aurora/aurora.h>
#include <aurora/event.h>
#include <aurora/main.h>
#include <dolphin/gx.h>

#if GATCHA_HAVE_MODULE
#include "disc.hpp"
#include "guest.hpp"
#endif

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
#endif

  AuroraConfig config{};
  config.appName = "Gatcha Force";
  config.logCallback = &log_callback;
  config.vsync = true;
  const AuroraInfo info = aurora_initialize(argc, argv, &config);
  std::printf("gatcha-runtime: backend %s, ventana %ux%u\n", backend_name(info.backend), info.windowSize.width,
              info.windowSize.height);
  std::fflush(stdout);

#if GATCHA_HAVE_MODULE
  std::thread cpu([] { guest.run(); });
  cpu.detach();  // Guest::run no vuelve: la parada imprime el informe y termina el proceso
#endif

  long frames = 0;
  bool exiting = false;
  while (!exiting) {
    const AuroraEvent* event = aurora_update();
    while (event != nullptr && event->type != AURORA_NONE) {
      if (event->type == AURORA_EXIT) exiting = true;
      ++event;
    }
    if (exiting || !aurora_begin_frame()) continue;
    // Fondo liso: el juego todavía no dibuja (puente GX, paso 7).
    GXSetCopyClear(GXColor{24, 24, 40, 255}, GX_MAX_Z24);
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
