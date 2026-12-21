// Runtime nativo de Gatcha Force, paso 1 del M0 (docs/RUNTIME-NATIVO.md, 17.4): ventana vacía
// con aurora. Todavía no carga el módulo ni la ISO.
//
// Uso: gatcha-runtime [--frames N]
//   --frames N  sale sola tras N fotogramas (para las pruebas automáticas)
#include <aurora/aurora.h>
#include <aurora/event.h>
#include <aurora/main.h>
#include <dolphin/gx.h>

#include "core/cpu.h"  // GXRuntime: CPUState, la ABI que comparte con el módulo

#include <cstdio>
#include <cstdlib>
#include <cstring>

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
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
      max_frames = std::strtol(argv[++i], nullptr, 10);
    }
  }

  std::printf("gatcha-runtime: sizeof(CPUState) = %zu\n", sizeof(CPUState));

  AuroraConfig config{};
  config.appName = "Gatcha Force";
  config.logCallback = &log_callback;
  config.vsync = true;
  const AuroraInfo info = aurora_initialize(argc, argv, &config);
  std::printf("gatcha-runtime: backend %s, ventana %ux%u\n", backend_name(info.backend), info.windowSize.width,
              info.windowSize.height);

  long frames = 0;
  bool exiting = false;
  while (!exiting) {
    const AuroraEvent* event = aurora_update();
    while (event != nullptr && event->type != AURORA_NONE) {
      if (event->type == AURORA_EXIT) exiting = true;
      ++event;
    }
    if (exiting || !aurora_begin_frame()) continue;
    // Fondo liso: todavía no hay juego que dibujar.
    GXSetCopyClear(GXColor{24, 24, 40, 255}, GX_MAX_Z24);
    aurora_end_frame();
    if (max_frames >= 0 && ++frames >= max_frames) exiting = true;
  }

  aurora_shutdown();
  std::printf("gatcha-runtime: %ld fotogramas, salida normal\n", frames);
  return 0;
}
