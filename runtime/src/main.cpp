// Runtime nativo de Gatcha Force (docs/RUNTIME-NATIVO.md, 17).
//
// Paso 2 del M0: carga el main.dol de la ISO del jugador con nod, prepara la memoria como el
// IPL y el apploader (sin IPL) y ejecuta el módulo traducido en su propio hilo hasta que algo lo
// para (la red de seguridad imprime dónde). La ventana de aurora sigue en el hilo principal.
// Sin módulo (configurado sin GATCHA_ISO) solo abre la ventana, como en el paso 1.
//
// Uso: gatcha-runtime [--iso <imagen>] [--console devkit|retail|0xVALOR] [--frames N]
//   --iso     imagen del disco (por defecto, la que se usó para generar el módulo)
//   --console tipo de consola que ve el juego (por defecto retail, la de venta; devkit, como Dolphin)
//   --prueba-alarmas  en DVDInit, prueba de alarmas, espera y paradas del host (paso 4)
//   --prueba-disco    en GXInit, prueba de lecturas de disco con nod (paso 5)
//   --prueba-fpu      en GXInit, dos hilos que usan la FPU (cambio de FPU nativo, 17.12)
//   --sin-espera      el bucle de espera del SDK da vueltas en vez de dormir (para comparar)
//   --frames  cierra la ventana tras N fotogramas (para las pruebas)
//   --volcado-gx DIR N  guarda en DIR la FIFO capturada y la traducida de los N primeros fotogramas
//   --congelar N,...  tras presentar el fotograma N del juego deja de pedir más (para capturarlo); con
//                     varios, en orden creciente, para medio segundo en cada uno y del todo en el último
//   --guion TEXTO     pulsaciones para las pruebas: N:BOTONES[:DURACIÓN],... (N y duración en
//                     llamadas a PADRead, una por fotograma; por ejemplo 600:A,900:START:10)
//                     Botones: A B X Y Z L R START, UP DOWN LEFT RIGHT, y las palancas a fondo,
//                     SU SD SL SR la principal y CU CD CL CR la C.
//                     Sin guion, teclado en el puerto 1: WASD palanca, flechas cruceta, TFGH palanca C,
//                     K o espacio A, J B, L X, I Y, U L, O R, P Z, Intro START
//   --semilla N       fija el azar del juego, para repetir la misma demo
//   --gx-entero       envía cada fotograma a aurora entero al cerrarse, no por trozos (para comparar)
//   --espera-activa MS  da vueltas, sin dormir, el final de cada espera de fotograma (100: siempre;
//                     auto: siempre, pero solo con fotogramas cargados; por defecto, auto en Linux
//                     y 0, dormir, en Windows)
//   --tiempos FICHERO guarda en CSV el reparto del tiempo de cada fotograma del juego
//   --tarjeta DIR     carpeta de la tarjeta de memoria de la ranura A, con un .gci por partida (por
//                     defecto, tarjeta-A en la carpeta de datos del usuario)
//   --sin-tarjeta     ranura A vacía
//   --traza-tarjeta   apunta cada cambio de estado de las ventanas de la tarjeta
//   --datos DIR       todo lo que se escribe va dentro de DIR: user/GC (tarjeta y ajustes de la consola),
//                     config, cache y logs, con una carpeta por sesión (session_log.hpp). Es lo que usa la release
//   --importar FICHERO  antes de empezar, copia a la tarjeta la partida de un .gci o una .raw de Dolphin
//   --modulo FICHERO  módulo del juego (solo en la release, que lo lleva aparte)
//   --pantalla-completa
//   --ventana ANCHOxALTO  tamaño de la ventana (por defecto, 1280x960)
//   --pantalla-completa-auto  completa, salvo que los ajustes digan que no (la pasa el lanzador en Big Picture)
//   --ajustes FICHERO  ajustes del jugador (docs/MENU-AJUSTES.md); por defecto, config/ajustes.ini en la carpeta de
//                     datos. Lo que se pida aquí manda sobre él y no se guarda. Con guion o semilla no se lee
//                     ni se escribe, salvo que se pida con esta opción
//   --resolucion N    resolución interna: auto (la de la ventana) o de 1 a 4 veces 640x480
//   --escalado-textos N  amplía al cargarlas las texturas de textos, menús y HUD: auto (por defecto, según la
//                     altura de la imagen), 1 (sin ampliar) o de 2 a 4
//   --texturas-hd DIR texturas hechas por gatcha-texturas genera (docs/TEXTURAS-HD.md)
//   --memoria-texturas MB  memoria gráfica para ellas (por defecto, 512)
//   --prueba-texturas N  las quita y las vuelve a poner cada N fotogramas del juego
//   --osd             empieza con los datos de rendimiento en pantalla (F1, o Select + R1 en el mando)
//   --registro DIR    carpeta del registro de rendimiento, una línea por segundo (por defecto, rendimiento.csv
//                     en la carpeta de la sesión; sin --datos, registros en la del usuario, y con guion o semilla, nada)
//   --perfil FICHERO  cada milisegundo, qué hilo del juego corre y dónde (CSV)
//   --video-original  deja el vídeo del opening con las líneas del entrelazado (para comparar)
//   --graficos auto|d3d12|vulkan  API gráfica; si la pedida no arranca, se prueban las demás (por defecto, auto)
//   --aviso IDIOMA    enseña al empezar el aviso de la versión de Windows en ese idioma (es, en, ja, fr, de, it, pt, zh, ko o
//                     ru), sin apuntarlo en los ajustes
//   --prueba-fallo acceso|abort|pila  falla aposta al segundo de abrir, para probar el informe
//   --sin-sonido      no abre la tarjeta de sonido
//   --volcado-audio FICHERO  guarda lo que se envía a la tarjeta (s16 estéreo, 32 kHz)
//   --prueba-parada N MS  para el hilo principal MS milisegundos en el fotograma N del juego (como
//                     al arrastrar la ventana)
//   --prueba-reloj S  el reloj del juego arranca como si llevara S segundos en marcha
//   --avance N        sin esperas ni vsync hasta el fotograma N (el reloj del juego salta al
//                     siguiente suceso); después, normal
#include "session_log.hpp"

#include <aurora/aurora.h>
#include <aurora/event.h>
#include <aurora/gfx.h>
#include <aurora/main.h>
#include <aurora/pad.hpp>
#include <aurora/pipeline_wait.hpp>
#include <aurora/texture_upscale.hpp>
#include <dolphin/gx.h>
#include <dolphin/gx/GXAurora.h>
#include <dolphin/pad.h>
#include <dolphin/vi.h>

#include <SDL3/SDL.h>

#if GATCHA_HAVE_MODULE
#include "crash.hpp"
#include "disc.hpp"
#include "gatcha_version.hpp"
#include "guest.hpp"
#include "module_loader.hpp"
#include "osd.hpp"
#include "pad_bindings.hpp"
#include "menu.hpp"
#include "settings.hpp"
#include "test_pad.hpp"
#include "text_textures.hpp"
#include "texturas/generator.hpp"
#include "texturas/pack.hpp"

#include <imgui.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#ifdef _WIN32
#include "notice.hpp"

#include <io.h>
#else
#include <unistd.h>
#endif
#endif

#include <algorithm>
#include <array>
#include <vector>
#include <chrono>
#include <optional>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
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
  std::fprintf(level >= LOG_ERROR ? stderr : stdout, "[%s %s] %s\n", name, module,
               gatcha::hide_user(std::string_view(message, len)).c_str());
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

#if GATCHA_HAVE_MODULE
// Teclado en el puerto 1, además del mando que haya. Son teclas por posición (nombres del teclado
// estadounidense), así que valen en cualquier idioma. aurora guarda los cambios en su perfil.
void set_keyboard_defaults() {
  using aurora::binding::Binding;
  using aurora::binding::PhysicalInput;
  const auto& c = aurora::pad::controls();
  const auto source = aurora::input::keyboard_source().id;
  const struct {
    SDL_Scancode key;
    aurora::binding::ControlId control;
    float scale = 1.f;
  } keys[] = {
      {SDL_SCANCODE_W, c.leftY},        {SDL_SCANCODE_S, c.leftY, -1.f},  // palanca
      {SDL_SCANCODE_D, c.leftX},        {SDL_SCANCODE_A, c.leftX, -1.f},
      {SDL_SCANCODE_T, c.rightY},       {SDL_SCANCODE_G, c.rightY, -1.f},  // palanca C
      {SDL_SCANCODE_H, c.rightX},       {SDL_SCANCODE_F, c.rightX, -1.f},
      {SDL_SCANCODE_UP, c.up},          {SDL_SCANCODE_DOWN, c.down},  // cruceta
      {SDL_SCANCODE_LEFT, c.left},      {SDL_SCANCODE_RIGHT, c.right},
      {SDL_SCANCODE_K, c.a},            {SDL_SCANCODE_SPACE, c.a},
      {SDL_SCANCODE_J, c.b},            {SDL_SCANCODE_L, c.x},
      {SDL_SCANCODE_I, c.y},            {SDL_SCANCODE_U, c.l},
      {SDL_SCANCODE_O, c.r},            {SDL_SCANCODE_P, c.z},
      {SDL_SCANCODE_RETURN, c.start},
  };
  std::vector<Binding> bindings;
  for (const auto& k : keys) {
    Binding b;
    b.input.source = source;
    b.input.control = PhysicalInput::Key{k.key};
    b.target = k.control;
    b.scale = k.scale;
    bindings.push_back(std::move(b));
  }
  aurora::pad::set_default_keyboard_bindings(0, std::move(bindings));
}

// Ampliación de las texturas 2D (patches/aurora/0002): la menor que cubre los píxeles de la imagen, que
// el juego dibuja para 480 líneas. ×2 en la Deck (800), ×3 en 1080 y ×4 desde 1441.
uint32_t texture_upscale_for(uint32_t height) {
  return std::clamp((height + 479) / 480, 1u, aurora::MaxTextureUpscale);
}

// Mandos de aurora (SDL3) → menú de ajustes y copia que lee PADRead nativa. Solo desde el hilo principal.
void update_pads(gatcha::Guest& guest, gatcha::Osd& osd, gatcha::MenuInput& input, gatcha::Menu& menu,
                 gatcha::Menu::Values& values) {
  PADStatus status[PAD_CHANMAX];
  PADRead(status);
  // Select + R1 enseña u oculta los datos de rendimiento; mientras tanto el juego no ve los botones.
  static bool held = false;
  const gatcha::MenuInput::Pad raw = gatcha::pad_bindings::raw_pad();
  const bool combo = raw.select && (raw.button & PAD_TRIGGER_Z) != 0;
  if (combo && !held)
    values.osd = osd.visible = !osd.visible;
  held = combo;
  // El menú, con el mando tal cual; el juego, con los botones que haya elegido el jugador.
  if (menu.listening())
    input.swallow();
  menu.act(input.update(raw, menu.open(), std::chrono::steady_clock::now()), values);
  auto gate = input.gate({.button = status[0].button, .x = status[0].stickX, .y = status[0].stickY}, menu.open());
  if (combo)
    gate.buttons = 0;
  status[0].button &= gate.buttons;
  if (!(gate.buttons & PAD_BUTTON_A))
    status[0].analogA = 0;
  if (!(gate.buttons & PAD_BUTTON_B))
    status[0].analogB = 0;
  if (!(gate.buttons & PAD_TRIGGER_L))
    status[0].triggerLeft = 0;
  if (!(gate.buttons & PAD_TRIGGER_R))
    status[0].triggerRight = 0;
  if (!gate.stick)
    status[0].stickX = status[0].stickY = 0;
  gatcha::Guest::Pads pads;
  for (size_t i = 0; i < pads.size(); ++i) {
    const PADStatus& s = status[i];
    pads[i] = {.button = s.button, .stick_x = s.stickX, .stick_y = s.stickY, .substick_x = s.substickX,
               .substick_y = s.substickY, .trigger_l = s.triggerLeft, .trigger_r = s.triggerRight,
               .analog_a = s.analogA, .analog_b = s.analogB, .err = s.err};
  }
  guest.set_pads(pads);
}

// Vibración que pide el juego → mando. Con el juego parado o cerrándose, motores quietos.
void update_motors(gatcha::Guest& guest, bool still) {
  static std::array<uint8_t, 4> last{};  // PAD_MOTOR_STOP
  for (uint32_t i = 0; i < last.size(); ++i) {
    const uint8_t now = still ? uint8_t(PAD_MOTOR_STOP) : guest.motors[i].load(std::memory_order_relaxed);
    if (now != last[i])
      PADControlMotor(i, now);
    last[i] = now;
  }
}

gatcha::Menu* g_menu = nullptr;  // el aviso de aurora no lleva datos propios
#ifdef _WIN32
gatcha::Notice g_notice;
#endif

// Algo impide empezar. En Windows no hay consola: si nadie recoge la salida, en una ventana.
void startup_error(const std::string& text) {
  std::fprintf(stderr, "gatcha-runtime: %s\n", gatcha::hide_user(text).c_str());
#ifdef _WIN32
  if (_fileno(stderr) < 0)
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Gatcha Force", text.c_str(), nullptr);
#endif
}

// --prueba-fallo
#if defined(__clang__) || defined(__GNUC__)
__attribute__((noinline))
#endif
int test_overflow(int n) {
  volatile char fill[4096];
  fill[0] = char(n);
  return n < 0 ? 0 : test_overflow(n + 1) + fill[0];
}
void test_crash(const std::string& kind) {
  std::this_thread::sleep_for(std::chrono::seconds(1));
  if (kind == "abort")
    std::abort();
  if (kind == "pila")
    std::printf("%d\n", test_overflow(1));
  volatile uintptr_t nowhere = 0x10;  // que el compilador no lo vea
  volatile int* const bad = reinterpret_cast<volatile int*>(nowhere);
  *bad = 1;
}
#endif

}  // namespace

int main(int argc, char* argv[]) {
  long max_frames = -1;
#if GATCHA_HAVE_MODULE
  std::string iso = GATCHA_DEFAULT_ISO;
  uint32_t console_type = gatcha::Guest::kConsoleRetail;
#ifdef __linux__
  double spin_wait_ms = gatcha::Guest::kSpinAuto;  // sin esto la Deck no sube de frecuencia (17.24)
#else
  double spin_wait_ms = 0;
#endif
  bool gx_stream = true;
  bool alarm_test = false, idle_sleep = true, dvd_test = false, fpu_test = false;
  std::string gx_dump_dir;
  int gx_dump_frames = 0;
  std::vector<long> freeze_at;
  std::string pad_script;
  uint16_t seed = 0;
  bool sound = true, fix_video = true;
  bool use_card = true, card_trace = false;
  gatcha::Osd osd;
  std::string log_dir, profile_path;
  std::string card_dir, data_dir, import_from, module_path;
  bool fullscreen_auto = false;
  unsigned window_width = 0, window_height = 0;
  AuroraBackend backend = BACKEND_AUTO;
  [[maybe_unused]] bool backend_arg = false;
  std::string settings_file, notice_language, crash_test;
  std::optional<uint32_t> text_upscale_arg, resolution_arg;
  std::optional<bool> fullscreen_arg, osd_arg;
  std::string sound_dump, times_path, ax_test;
  gatcha::TestPad test_pad;
  long pause_every = 0, pause_ms = 0;
  gatcha::hd::Pack textures;
  std::string textures_dir;
  uint64_t textures_budget = gatcha::hd::Pack::kDefaultBudget;
  long textures_toggle = 0;
  long stall_at = -1, stall_ms = 0, fast_until = 0, clock_test_s = 0;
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
      for (const char* p = argv[++i];; ++p) {
        char* end = nullptr;
        const long n = std::strtol(p, &end, 10);
        if (end == p || (*end != ',' && *end != '\0') || n <= (freeze_at.empty() ? 0 : freeze_at.back())) {
          std::fprintf(stderr, "gatcha-runtime: --congelar espera fotogramas en orden creciente: %s\n", argv[i]);
          return 2;
        }
        freeze_at.push_back(n);
        p = end;
        if (*p == '\0')
          break;
      }
    } else if (std::strcmp(argv[i], "--prueba-parada") == 0 && i + 2 < argc) {
      stall_at = std::strtol(argv[++i], nullptr, 10);
      stall_ms = std::strtol(argv[++i], nullptr, 10);
    } else if (std::strcmp(argv[i], "--prueba-pausas") == 0 && i + 2 < argc) {
      pause_every = std::strtol(argv[++i], nullptr, 10);  // abre el menú cada tantos fotogramas del juego
      pause_ms = std::strtol(argv[++i], nullptr, 10);
    } else if (std::strcmp(argv[i], "--prueba-mando") == 0 && i + 1 < argc) {
      if (!test_pad.parse(argv[++i])) {
        std::fprintf(stderr, "gatcha-runtime: --prueba-mando espera MS:BOTONES[:DURACIÓN]: %s\n", argv[i]);
        return 2;
      }
    } else if (std::strcmp(argv[i], "--prueba-ax") == 0 && i + 1 < argc) {
      ax_test = argv[++i];
    } else if (std::strcmp(argv[i], "--prueba-reloj") == 0 && i + 1 < argc) {
      clock_test_s = std::strtol(argv[++i], nullptr, 10);
    } else if (std::strcmp(argv[i], "--avance") == 0 && i + 1 < argc) {
      fast_until = std::strtol(argv[++i], nullptr, 10);
    } else if (std::strcmp(argv[i], "--guion") == 0 && i + 1 < argc) {
      pad_script = argv[++i];
    } else if (std::strcmp(argv[i], "--tarjeta") == 0 && i + 1 < argc) {
      card_dir = argv[++i];
    } else if (std::strcmp(argv[i], "--datos") == 0 && i + 1 < argc) {
      data_dir = argv[++i];
    } else if (std::strcmp(argv[i], "--importar") == 0 && i + 1 < argc) {
      import_from = argv[++i];
    } else if (std::strcmp(argv[i], "--modulo") == 0 && i + 1 < argc) {
      module_path = argv[++i];
    } else if (std::strcmp(argv[i], "--graficos") == 0 && i + 1 < argc) {
      const std::string_view name = argv[++i];
      if (name != "auto" && name != "d3d12" && name != "vulkan") {
        std::fprintf(stderr, "gatcha-runtime: --graficos espera auto, d3d12 o vulkan: %s\n", argv[i]);
        return 2;
      }
      backend = name == "d3d12" ? BACKEND_D3D12 : name == "vulkan" ? BACKEND_VULKAN : BACKEND_AUTO;
      backend_arg = true;
    } else if (std::strcmp(argv[i], "--aviso") == 0 && i + 1 < argc) {
      notice_language = argv[++i];
    } else if (std::strcmp(argv[i], "--prueba-fallo") == 0 && i + 1 < argc) {
      crash_test = argv[++i];
    } else if (std::strcmp(argv[i], "--pantalla-completa") == 0) {
      fullscreen_arg = true;
    } else if (std::strcmp(argv[i], "--pantalla-completa-auto") == 0) {
      fullscreen_auto = true;
    } else if (std::strcmp(argv[i], "--ventana") == 0 && i + 1 < argc) {
      if (std::sscanf(argv[++i], "%ux%u", &window_width, &window_height) != 2 || !window_width || !window_height) {
        std::fprintf(stderr, "gatcha-runtime: --ventana espera ANCHOxALTO: %s\n", argv[i]);
        return 2;
      }
    } else if (std::strcmp(argv[i], "--ajustes") == 0 && i + 1 < argc) {
      settings_file = argv[++i];
    } else if ((std::strcmp(argv[i], "--escalado-textos") == 0 || std::strcmp(argv[i], "--resolucion") == 0) &&
               i + 1 < argc) {
      const char* name = argv[i];
      uint32_t n = 0;
      if (!gatcha::parse_scale(argv[++i], n)) {
        std::fprintf(stderr, "gatcha-runtime: %s espera auto o un número de 1 a 4: %s\n", name, argv[i]);
        return 2;
      }
      (std::strcmp(name, "--resolucion") == 0 ? resolution_arg : text_upscale_arg) = n;
    } else if (std::strcmp(argv[i], "--texturas-hd") == 0 && i + 1 < argc) {
      textures_dir = argv[++i];
    } else if (std::strcmp(argv[i], "--memoria-texturas") == 0 && i + 1 < argc) {
      textures_budget = std::strtoull(argv[++i], nullptr, 10) << 20;
    } else if (std::strcmp(argv[i], "--prueba-texturas") == 0 && i + 1 < argc) {
      textures_toggle = std::strtol(argv[++i], nullptr, 10);
    } else if (std::strcmp(argv[i], "--perfil") == 0 && i + 1 < argc) {
      profile_path = argv[++i];
    } else if (std::strcmp(argv[i], "--osd") == 0) {
      osd_arg = true;
    } else if (std::strcmp(argv[i], "--registro") == 0 && i + 1 < argc) {
      log_dir = argv[++i];
    } else if (std::strcmp(argv[i], "--sin-tarjeta") == 0) {
      use_card = false;
    } else if (std::strcmp(argv[i], "--traza-tarjeta") == 0) {
      card_trace = true;
    } else if (std::strcmp(argv[i], "--video-original") == 0) {
      fix_video = false;
    } else if (std::strcmp(argv[i], "--sin-sonido") == 0) {
      sound = false;
    } else if (std::strcmp(argv[i], "--volcado-audio") == 0 && i + 1 < argc) {
      sound_dump = argv[++i];
    } else if (std::strcmp(argv[i], "--gx-entero") == 0) {
      gx_stream = false;
    } else if (std::strcmp(argv[i], "--espera-activa") == 0 && i + 1 < argc) {
      ++i;
      spin_wait_ms = std::strcmp(argv[i], "auto") == 0 ? gatcha::Guest::kSpinAuto : std::strtod(argv[i], nullptr);
    } else if (std::strcmp(argv[i], "--tiempos") == 0 && i + 1 < argc) {
      times_path = argv[++i];
    } else if (std::strcmp(argv[i], "--semilla") == 0 && i + 1 < argc) {
      seed = uint16_t(std::strtoul(argv[++i], nullptr, 0));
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
#if GATCHA_EXTERNAL_MODULE
  if (!gatcha::load_module(module_path, error)) {
    startup_error(error);
    return 1;
  }
#endif
  if (!disc.open(iso, error) || !guest.load(disc, console_type, error)) {
    startup_error(error);
    return 1;
  }
  if (!guest.set_pad_script(pad_script, error)) {
    std::fprintf(stderr, "gatcha-runtime: %s\n", error.c_str());
    return 2;
  }
  const auto as_path = [](const std::string& s) { return std::filesystem::path(std::u8string(s.begin(), s.end())); };
  const auto as_text = [](const std::filesystem::path& p) {
    const std::u8string s = p.u8string();
    return std::string(s.begin(), s.end());
  };
  std::filesystem::path session_dir;  // <datos>/logs/FECHA
  if (!data_dir.empty()) {
    // La salida de la sesión, a un fichero: de ahí la copia el informe si el juego falla.
    session_dir = gatcha::new_session_folder(as_path(data_dir) / "logs");
  }
  if (!data_dir.empty() && session_dir.empty())
    std::fprintf(stderr, "gatcha-runtime: no se puede crear la carpeta de registros en %s\n", gatcha::hide_user(data_dir).c_str());
  if (!session_dir.empty()) {
    const std::filesystem::path log = session_dir / "juego.log";
    std::printf("gatcha-runtime: registro de la sesión en %s\n", gatcha::hide_user(as_text(log)).c_str());
    std::fflush(stdout);
#ifdef _WIN32
    if (_fileno(stderr) < 0)  // sin consola ni quien recoja la salida no está abierta
      (void)_wfreopen(L"NUL", L"w", stderr);
    const bool redirected = _wfreopen(log.c_str(), L"w", stdout) && _dup2(_fileno(stdout), _fileno(stderr)) == 0;
    std::setvbuf(stdout, nullptr, _IONBF, 0);
#else
    const bool redirected = std::freopen(log.c_str(), "w", stdout) && dup2(fileno(stdout), fileno(stderr)) >= 0;
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
#endif
    if (redirected)
      gatcha::crash::install(session_dir / "fallo.log", log, &guest.cpu());
  }
  std::printf("Gatcha Force %s, commit %s\n", GATCHA_VERSION, GATCHA_COMMIT);
  // Las pruebas con guion o semilla no dependen de los ajustes de quien las lanza.
  std::filesystem::path settings_path = as_path(settings_file);
  if (settings_path.empty() && pad_script.empty() && seed == 0) {
    if (!data_dir.empty()) {
      settings_path = as_path(data_dir) / "config" / "ajustes.ini";
    } else if (char* pref = SDL_GetPrefPath(nullptr, "Gatcha Force")) {
      settings_path = as_path(pref) / "ajustes.ini";
      SDL_free(pref);
    }
  }
  gatcha::Settings settings;
  if (!settings_path.empty()) {
    std::vector<std::string> notices;
    settings = gatcha::load_settings(settings_path, notices);
    for (const std::string& line : notices)
      std::fprintf(stderr, "[ajustes] %s\n", gatcha::hide_user(line).c_str());
  }
  using Fullscreen = gatcha::Settings::Fullscreen;
  const bool fullscreen =
      fullscreen_arg.value_or(settings.fullscreen == Fullscreen::kAuto ? fullscreen_auto
                                                                       : settings.fullscreen == Fullscreen::kYes);
  gatcha::Menu::Values values{.text_upscale = text_upscale_arg.value_or(settings.text_upscale),
                              .resolution = resolution_arg.value_or(settings.resolution),
                              .fullscreen = fullscreen,
                              .osd = osd_arg.value_or(settings.osd),
                              .fps = settings.fps,
                              .vsync = settings.vsync,
                              .wait_effects = settings.wait_effects,
                              .hd = settings.hd_textures || !textures_dir.empty(),
                              .hd_pbrify = settings.hd_pbrify,
                              .graphics = settings.graphics};
#ifdef _WIN32
  using Graphics = gatcha::Settings::Graphics;
  if (!backend_arg)
    backend = settings.graphics == Graphics::kD3d12 ? BACKEND_D3D12 : settings.graphics == Graphics::kVulkan ? BACKEND_VULKAN : BACKEND_AUTO;
  const bool show_notice = !notice_language.empty() || (!settings_path.empty() && settings.notice_seen != GATCHA_VERSION);
  // La carpeta donde de verdad se está escribiendo esta sesión.
  g_notice.prepare(notice_language, session_dir.empty() ? "" : as_text(std::filesystem::absolute(session_dir).parent_path()));
#endif
  osd.visible = values.osd;
  bool osd_saved = osd.visible;
  std::printf("[ajustes] %s: textos x%u, resolución x%u (0: automático), pantalla completa %s, rendimiento %s\n",
              settings_path.empty() ? "sin fichero" : gatcha::hide_user(as_text(settings_path)).c_str(), values.text_upscale, values.resolution,
              fullscreen ? "sí" : "no", osd.visible ? "sí" : "no");
  guest.fast_until = fast_until > 0 ? uint64_t(fast_until) : 0;
  guest.alarm_test = alarm_test;
  guest.clock_test_s = clock_test_s;
  guest.ax_test = ax_test;
  guest.test_seed = seed;
  if (!times_path.empty() && !guest.time_frames_to(times_path))
    std::fprintf(stderr, "gatcha-runtime: no se puede escribir %s\n", gatcha::hide_user(times_path).c_str());
  guest.idle_sleep = idle_sleep;
  guest.fix_video = fix_video;
  guest.card_trace = card_trace;
  guest.spin_wait_ms = spin_wait_ms;
  guest.dvd_test = dvd_test;
  guest.fpu_test = fpu_test;
  guest.gx().stream = gx_stream;
  if (log_dir.empty() && !session_dir.empty()) {
    if (!osd.log_file(session_dir / "rendimiento.csv"))
      std::fprintf(stderr, "gatcha-runtime: no se puede escribir el registro de rendimiento\n");
  } else if (log_dir.empty() && data_dir.empty() && pad_script.empty() && seed == 0) {
    char* pref = SDL_GetPrefPath(nullptr, "Gatcha Force");
    log_dir = pref ? std::string(pref) + "registros" : "";
    SDL_free(pref);
  }
  if (!log_dir.empty()) {
    if (osd.log_to(std::filesystem::path(std::u8string(log_dir.begin(), log_dir.end()))))
      std::printf("[registro] rendimiento en %s\n", gatcha::hide_user(log_dir).c_str());
    else
      std::fprintf(stderr, "gatcha-runtime: no se puede escribir el registro en %s\n", gatcha::hide_user(log_dir).c_str());
  }
  if (use_card) {
    const bool own_dir = !card_dir.empty();
    // La misma carpeta que usaban las versiones con ModernGekko (y Dolphin): sus partidas siguen valiendo.
    const std::filesystem::path gc = as_path(data_dir) / "user" / "GC";
    const bool in_data = !own_dir && !data_dir.empty();
    if (in_data) {
      card_dir = as_text(gc / "USA" / "Card A");
    } else if (!own_dir) {
      char* pref = SDL_GetPrefPath(nullptr, "Gatcha Force");  // la misma carpeta que usa aurora
      card_dir = pref ? std::string(pref) + "tarjeta-A" : "tarjeta-A";
      SDL_free(pref);
    }
    const std::filesystem::path folder(std::u8string(card_dir.begin(), card_dir.end()));
    // Los ajustes de la consola, junto a la carpeta de la tarjeta (dentro de ella con --tarjeta).
    guest.sram_path = (in_data ? gc : own_dir ? folder : folder.parent_path()) / "sram.bin";
    std::vector<std::string> imported;
    if (!import_from.empty()) {
      if (gatcha::MemoryCard::import(folder, as_path(import_from), imported, error) == 0)
        imported.push_back("no se importa: " + error);
    } else if (in_data) {
      gatcha::MemoryCard::import_found(folder, gc, imported);
    }
    for (const std::string& line : imported)
      std::printf("[tarjeta] %s\n", gatcha::hide_user(line).c_str());
    if (guest.card().open(folder, error))
      std::printf("[tarjeta] ranura A: %s, %zu partidas\n", gatcha::hide_user(card_dir).c_str(), guest.card().files());
    else
      std::fprintf(stderr, "gatcha-runtime: sin tarjeta de memoria: %s\n", gatcha::hide_user(error).c_str());
    for (const std::string& line : guest.card().log())
      std::printf("[tarjeta] %s\n", gatcha::hide_user(line).c_str());
    guest.card().clear_log();
  }
  guest.gx().dump_dir = gx_dump_dir;
  guest.gx().dump_frames = gx_dump_frames;
#endif

  AuroraConfig config{};
  config.appName = "Gatcha Force";
  config.logCallback = &log_callback;
  config.vsync = true;
#if GATCHA_HAVE_MODULE
  config.vsync = fast_until <= 0 && values.vsync;
  config.startFullscreen = fullscreen;
  config.windowWidth = window_width;
  config.windowHeight = window_height;
  config.desiredBackend = backend;
  std::string user_path, cache_path;  // aurora se queda con una copia
  if (!data_dir.empty()) {
    std::error_code ec;
    const std::filesystem::path user = as_path(data_dir) / "config", cache = as_path(data_dir) / "cache" / "aurora";
    std::filesystem::create_directories(user, ec);
    std::filesystem::create_directories(cache, ec);
    user_path = as_text(user) + "/";
    cache_path = as_text(cache) + "/";
    config.userPath = user_path.c_str();
    config.cachePath = cache_path.c_str();
  }
#endif
#if GATCHA_HAVE_MODULE
  gatcha::Menu menu;
  gatcha::MenuInput menu_input;
  g_menu = &menu;
  config.imGuiInitCallback = [](const AuroraWindowSize*) {
    ImGui::GetIO().Fonts->AddFontDefault();  // la de los datos de rendimiento y el aviso de los gráficos
    guest.card_ui.load_font();
    g_menu->load_font(guest.card_ui.font());
#ifdef _WIN32
    g_notice.load_font(guest.card_ui.font());
#endif
  };
#endif
  config.emulateXfb = true;  // el juego presenta con su copia a la XFB (GXCopyDisp)
  const AuroraInfo info = aurora_initialize(argc, argv, &config);
  if (const char* base = SDL_GetBasePath())
    if (SDL_Surface* icon = SDL_LoadPNG((std::string(base) + "gatcha-force.png").c_str())) {
      if (!SDL_SetWindowIcon(info.window, icon))
        std::fprintf(stderr, "[ventana] sin icono: %s\n", gatcha::hide_user(SDL_GetError()).c_str());
      SDL_DestroySurface(icon);
    }
  // Imagen 4:3 con bandas en pantallas de otra proporción. Hay que pedirlo: aurora declara FIT por
  // defecto, pero el ajuste que lo aplica arranca apagado y la imagen se estira.
  AuroraSetViewportPolicy(AURORA_VIEWPORT_FIT);
#if GATCHA_HAVE_MODULE
  aurora::set_pipeline_notice(&gatcha::draw_pipeline_notice);
  aurora::set_texture_upscale_c8(gatcha::kTextTexturesC8);
  VISetFrameBufferScale(float(values.resolution));  // 0: la de la ventana
  // Las texturas HD, en la carpeta de datos. En las pruebas con guion o semilla, solo si se piden.
  if (textures_dir.empty() && !settings_path.empty()) {
    if (!data_dir.empty()) {
      textures_dir = as_text(as_path(data_dir) / "texturas-hd");
    } else if (char* pref = SDL_GetPrefPath(nullptr, "Gatcha Force")) {
      textures_dir = std::string(pref) + "texturas-hd";
      SDL_free(pref);
    }
  }
  gatcha::hd::Generator generator;
  bool make_textures = false;  // pedido en el menú; empieza con el juego ya parado
  if (!textures_dir.empty()) {
    generator.find_program();
    aurora::texture::set_replacement_cache_budget(textures_budget);
    textures.open(as_path(textures_dir), gatcha::fnv1a64(disc.dol()));
    textures.enable(values.hd);
    if (values.hd && !textures.enabled())
      std::printf("[texturas] puestas en los ajustes, pero sin generar en %s\n", gatcha::hide_user(textures_dir).c_str());
  }
  bool quit = false;  // pedido en el menú; se sale con el juego ya parado
  menu.quit = [&] { quit = true; };
  menu.defaults.fullscreen = fullscreen_auto;
#ifdef _WIN32
  menu.graphics_in_use = info.backend == BACKEND_D3D12 ? "Direct3D 12" : backend_name(info.backend);
  menu.show_notice = [] { g_notice.open(); };
  if (info.backend != BACKEND_D3D12 && info.backend != BACKEND_VULKAN)
    std::fprintf(stderr, "[gráficos] ni Direct3D 12 ni Vulkan arrancan en este equipo: se usa %s, sin probar\n", backend_name(info.backend));
#endif
#ifdef __linux__
  menu.always_fullscreen = std::getenv("GAMESCOPE_WAYLAND_DISPLAY") != nullptr;
#endif
  guest.option_ui.choose(settings.game);
  menu.credits = [] { guest.option_ui.credits(); };
  menu.left = [] { guest.option_ui.leave(); };
  menu.sound = [](gatcha::OptionUi::Sound s) { guest.option_ui.play(s); };
  menu.make_textures = [&] { make_textures = true; };
  menu.cancel_textures = [&] {
    make_textures = false;
    generator.cancel();
  };
#endif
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
  if (!sound_dump.empty() && !guest.audio_out().dump_to(sound_dump))
    std::fprintf(stderr, "gatcha-runtime: no se puede escribir %s\n", gatcha::hide_user(sound_dump).c_str());
  if (std::string error; sound && !guest.audio_out().open(error))
    std::fprintf(stderr, "gatcha-runtime: sin salida de sonido (%s); el juego sigue mudo\n", error.c_str());
  PADInit();
  set_keyboard_defaults();
  if (test_pad.active() && !test_pad.attach())
    std::fprintf(stderr, "gatcha-runtime: sin mando de prueba: %s\n", SDL_GetError());
  const auto save = [&](const char* section, const char* key, const std::string& value) {
    if (std::string why; !settings_path.empty() && !gatcha::save_setting(settings_path, section, key, value, why))
      std::fprintf(stderr, "[ajustes] no se guardan: %s\n", gatcha::hide_user(why).c_str());
  };
  const auto save_game = [&](const gatcha::GameChoices& c) {  // solo lo elegido
    if (c.mono)
      save("Sonido", "salida", *c.mono ? "mono" : "estereo");
    constexpr const char* kVolumes[] = {"musica", "efectos", "voces"};
    for (size_t i = 0; i < c.volume.size(); ++i)
      if (c.volume[i])
        save("Sonido", kVolumes[i], std::to_string(*c.volume[i]));
    for (size_t p = 0; p < c.rumble.size(); ++p)
      if (c.rumble[p])
        save("Controles", ("vibracion" + std::to_string(p + 1)).c_str(), *c.rumble[p] ? "si" : "no");
  };
  menu.game_changed = [&, save_game](const gatcha::GameOptions& o) {
    gatcha::GameChoices changes;
    changes.choose(menu.game, o);
    guest.option_ui.change(o);
    save_game(changes);
  };
  if (gatcha::kButtonMapping) {
    menu.clear_button = [](int d, int a, int s) { return gatcha::pad_bindings::clear(d, a, s); };
    menu.reset_buttons = [](int d) { gatcha::pad_bindings::reset(d); };
  }
  menu.game_reset = [save_game] {
    guest.option_ui.reset();
    save_game(gatcha::GameChoices::all({}));
  };
  menu.changed = [&](const gatcha::Menu::Values& v, const char* section, const char* key, const std::string& value) {
    std::printf("[menú] %s/%s = %s\n", section, key, value.c_str());
    std::fflush(stdout);
    osd.visible = v.osd;  // se guarda abajo, como con F1
    if (key == std::string_view("rendimiento"))
      return;
    VISetFrameBufferScale(float(v.resolution));
    if (key == std::string_view("completa"))
      VISetWindowFullscreen(v.fullscreen);
    if (key == std::string_view("sincronia"))
      aurora_enable_vsync(v.vsync);
    textures.enable(v.hd);
    save(section, key, value);
  };
  if (!profile_path.empty())
    guest.profile_to(profile_path);
#ifdef _WIN32
  // El aviso, con el juego aún sin arrancar: ni su hilo ni su reloj han empezado.
  if (show_notice) {
    g_notice.open();
    while (g_notice.visible()) {
      test_pad.update();
      for (const AuroraEvent* e = aurora_update(); e != nullptr && e->type != AURORA_NONE; ++e) {
        if (e->type == AURORA_EXIT) {
          std::fflush(nullptr);
          std::_Exit(0);
        }
        if (e->type == AURORA_SDL_EVENT)
          g_notice.event(e->sdl);
      }
      if (aurora_begin_frame()) {
        g_notice.draw();
        aurora_end_frame();
      } else {
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
      }
    }
    std::printf("[aviso] cerrado\n");
    if (notice_language.empty())
      save("Avisos", "windows", GATCHA_VERSION);
    // El botón que lo ha cerrado no llega al juego ni al menú hasta que se suelta.
    menu_input.swallow();
    menu_input.gate({}, true);
  }
#endif
  if (!crash_test.empty())
    std::thread([crash_test] {
      gatcha::crash::guard_thread();
      test_crash(crash_test);
    }).detach();
  std::thread cpu([] {
    gatcha::crash::guard_thread();
    guest.run();
  });
  cpu.detach();  // Guest::run no vuelve: la parada imprime el informe y termina el proceso
#endif

  long frames = 0;
  bool exiting = false;
#if GATCHA_HAVE_MODULE
  gatcha::GxBridge::Piece piece;
  long game_frames = 0;
  size_t next_freeze = 0;  // índice en freeze_at
  bool frozen = false;
  std::chrono::steady_clock::time_point frozen_until{};
  bool have_frame = false;
  uint32_t pipelines_seen = 0;
  double waited_seen = 0;
  bool menu_was_open = false, menu_paused = false;
  std::optional<std::chrono::steady_clock::time_point> pause_until;  // --prueba-pausas
#endif
  while (!exiting) {
    const AuroraEvent* event = aurora_update();
    while (event != nullptr && event->type != AURORA_NONE) {
      if (event->type == AURORA_EXIT) exiting = true;
#if GATCHA_HAVE_MODULE
#ifdef _WIN32
      if (event->type == AURORA_SDL_EVENT && g_notice.event(event->sdl)) {
        ++event;
        continue;
      }
#endif
      if (event->type == AURORA_SDL_EVENT) {
        const auto slot = menu.listening();
        const auto heard = gatcha::pad_bindings::heard(slot ? slot->device : 0, event->sdl);
        if (slot && heard) {
          menu_input.swallow();
          menu.heard(heard->cancel     ? "Nothing changed."
                     : heard->reserved ? "That one is for moving or for the menus. Choose another."
                                       : gatcha::pad_bindings::assign(slot->device, slot->action, slot->slot, heard->code));
          ++event;
          continue;
        }
      }
      // Lo que cambie el sistema. No se pregunta en cada vuelta: en el modo juego de la Deck, la ventana nunca dice que está completa.
      if (event->type == AURORA_SDL_EVENT && !menu.always_fullscreen &&
          (event->sdl.type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN || event->sdl.type == SDL_EVENT_WINDOW_LEAVE_FULLSCREEN))
        values.fullscreen = event->sdl.type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN;
      if (event->type == AURORA_SDL_EVENT && event->sdl.type == SDL_EVENT_KEY_DOWN &&
          !event->sdl.key.repeat) {
        const SDL_Scancode key = event->sdl.key.scancode;
        if (key == SDL_SCANCODE_F1)
          osd.visible = !osd.visible;
        else if (key == SDL_SCANCODE_ESCAPE || key == SDL_SCANCODE_F2)
          menu.act({.toggle = true}, values);
        else if (key == SDL_SCANCODE_Q || key == SDL_SCANCODE_E)
          menu.act({.channel = key == SDL_SCANCODE_Q ? -1 : 1}, values);
      }
#endif
      ++event;
    }
#if GATCHA_HAVE_MODULE
    test_pad.update();
    values.osd = osd.visible;
    if (guest.option_ui.active() && !menu.open())
      menu.show(true);
    menu.game = guest.option_ui.options();
    if (menu.open()) {
      menu.buttons.controller = gatcha::pad_bindings::connected(gatcha::pad_bindings::kController);
      if (menu.wants_buttons())
        for (int d : {0, 1}) {
          const gatcha::ButtonMap map = gatcha::pad_bindings::read(d);
          for (size_t a = 0; a < map.slot.size(); ++a)
            for (size_t i = 0; i < map.slot[a].size(); ++i)
              menu.buttons.names[size_t(d)][a][i] = gatcha::pad_bindings::name(map.slot[a][i]);
        }
    }
#ifdef _WIN32
    if (g_notice.visible())
      menu_input.swallow();
#endif
    update_pads(guest, osd, menu_input, menu, values);
    if (quit && guest.paused())
      exiting = true;
    update_motors(guest, exiting || guest.paused());
    if (menu.open() && pause_until && std::chrono::steady_clock::now() >= *pause_until) {
      menu.hide();
      pause_until.reset();
    }
    if (menu.needs_pause() != menu_paused) {
      menu_paused = !menu_paused;
      guest.request_pause(menu_paused);
    }
    if (menu.open() != menu_was_open) {
      menu_was_open = menu.open();
      if (!pause_until && pause_every == 0) {
        std::printf("[menú] %s\n", !menu.open() ? "cerrado" : menu.in_tv() ? "abierto en la tele" : "abierto");
        std::fflush(stdout);
      }
    }
    if (osd.visible != osd_saved) {
      osd_saved = osd.visible;
      save("Pantalla", "rendimiento", osd_saved ? "si" : "no");
    }
    {
      using Problem = gatcha::Menu::Textures::Problem;
      using End = gatcha::hd::Generator::End;
      // Automática: x4 en pantallas de más de 1080 líneas y x2 en las demás. La que ya esté hecha vale.
      const auto& pack = textures.info();
      const auto window = aurora_get_window_size();
      const unsigned scale = settings.hd_scale ? settings.hd_scale : pack.found && pack.current ? pack.scale : window.fb_height > 1080 ? 4 : 2;
      if (make_textures && guest.paused()) {
        make_textures = false;
        textures.enable(false);  // va a sustituir los ficheros
        generator.start(iso, textures_dir, values.hd_pbrify, scale);
      }
      if (generator.update()) {
        textures.refresh();
        if (generator.end() == End::Done && !values.hd) {
          values.hd = true;
          save("Texturas", "hd", "si");
        }
        textures.enable(values.hd);
      }
      auto& t = menu.textures;
      t.can_make = generator.available() && !textures_dir.empty();
      t.shown = t.can_make || pack.complete;
      t.running = make_textures || generator.running();
      t.ready = pack.complete;
      t.same = pack.current && pack.pbrify == values.hd_pbrify && pack.scale == scale;
      t.started = !pack.complete && t.same && pack.done > 0;
      t.done = generator.done();
      t.total = generator.total();
      t.scale = scale;
      t.missing_mb = generator.missing_mb();
      t.problem = generator.end() == End::NoGpu     ? Problem::NoGpu
                  : generator.end() == End::NoSpace ? Problem::NoSpace
                  : generator.end() == End::Failed  ? Problem::Failed
                                                    : Problem::None;
      t.battery = menu.open() && SDL_GetPowerInfo(nullptr, nullptr) == SDL_POWERSTATE_ON_BATTERY;
    }
    const uint32_t auto_text = texture_upscale_for(aurora_get_window_size().fb_height);
    aurora::set_texture_upscale(values.text_upscale != 0 ? values.text_upscale : auto_text);
#endif
#if GATCHA_HAVE_MODULE
    if (exiting) continue;
    // Puente GX (17.13): el siguiente fotograma del juego, ya traducido. Si no hay ninguno nuevo (o
    // con --congelar) la ventana conserva el último presentado, como la XFB en la consola. No se
    // reenvía: aurora volvería a leer de la RAM vértices y texturas que el juego ya ha cambiado.
    constexpr auto kFrameWait = std::chrono::milliseconds(16);
    if (!have_frame) {
      if (frozen && next_freeze < freeze_at.size() && std::chrono::steady_clock::now() >= frozen_until) {
        frozen = false;
        std::printf("[gx] fotograma %ld del juego: sigue\n", game_frames);
        std::fflush(stdout);
      }
      if (frozen)
        std::this_thread::sleep_for(kFrameWait);
      else
        have_frame = guest.gx().take_piece(piece, kFrameWait);
      // Con el juego parado y todos sus fotogramas presentados, uno vacío: aurora vuelve a enseñar la XFB, que
      // conserva, con el menú encima. No lee la RAM del juego.
      if (!have_frame && guest.paused() && aurora_begin_frame()) {
        osd.resume();
        osd.draw();
        if (values.fps)
          osd.draw_fps(guest.card_ui.font());
        guest.card_ui.draw();
        menu.draw(values, auto_text);
#ifdef _WIN32
        g_notice.draw();
#endif
        aurora_end_frame();
      }
      if (!have_frame) {
        if (max_frames >= 0 && ++frames >= max_frames) exiting = true;
        continue;
      }
      if (game_frames + 1 == stall_at) {
        std::printf("[prueba] hilo principal parado %ld ms en el fotograma %ld\n", stall_ms, stall_at);
        std::fflush(stdout);
        std::this_thread::sleep_for(std::chrono::milliseconds(stall_ms));
      }
    }
    if (!aurora_begin_frame()) continue;
    have_frame = false;
    if (game_frames + 1 == fast_until)
      aurora_enable_vsync(values.vsync);
    ++game_frames;
    {
      using Clock = std::chrono::steady_clock;
      auto t0 = Clock::now();
      double ms = 0;
      // Sin esperar, aurora omite los dibujos cuyo shader aún se está compilando y los objetos
      // aparecen de golpe más tarde. Es lo que elige «New effects».
      AuroraSetDrawsBlocking(values.wait_effects);
      for (;;) {
        const uint8_t* p = piece.data.data();
        size_t n = piece.data.size();
        for (; n >= 4; p += 4, n -= 4)
          GXCmd1u32(uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]);
        for (; n > 0; ++p, --n)
          GXCmd1u8(*p);
        if (piece.last)
          break;
        GXSetDrawDone();  // sin esperar: el hilo de aurora procesa este trozo mientras llega el siguiente
        ms += std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
        while (!guest.gx().take_piece(piece, kFrameWait)) {
        }
        t0 = Clock::now();
      }
      GXDrawDone();  // aurora lo procesa todo ya: a partir de aquí no lee la RAM del juego
      ms += std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
      guest.gx().pipelines = aurora_get_stats()->createdPipelines;
      guest.gx().frame_consumed(ms, piece.closed);
      osd.frame(ms, aurora_get_stats()->createdPipelines,
                {guest.live.work_ms, guest.live.sound_ms, guest.live.cuts, guest.live.dropped});
      osd.draw();
      if (values.fps)
        osd.draw_fps(guest.card_ui.font());
      guest.card_ui.draw();
      menu.draw(values, auto_text);  // aún sin parar: la tarjeta está ocupada o quedan fotogramas en la cola
#ifdef _WIN32
      g_notice.draw();
#endif
      // La espera a los shaders nuevos no está en `ms`: la hace el hilo de dibujo de aurora.
      const double waited = aurora::pipeline_wait_stats().waited_ms;
      if (ms > 25.0 || waited - waited_seen > 25.0) {
        const uint32_t created = aurora_get_stats()->createdPipelines;
        std::printf("[gx] fotograma %ld: aurora tarda %.1f ms y espera %.1f ms a los shaders (%u nuevos desde el aviso anterior)\n",
                    game_frames, ms, waited - waited_seen, created - pipelines_seen);
        std::fflush(stdout);
        pipelines_seen = created;
      }
      waited_seen = waited;
    }
#else
    if (exiting || !aurora_begin_frame()) continue;
    // Fondo liso: sin módulo no hay juego que dibuje.
    GXSetCopyClear(GXColor{24, 24, 40, 255}, GX_MAX_Z24);
#endif
    aurora_end_frame();
#if GATCHA_HAVE_MODULE
    if (textures_toggle > 0 && game_frames % textures_toggle == 0)
      textures.enable(!textures.enabled());
    if (game_frames % 300 == 0)
      textures.report();
    if (pause_every > 0 && !menu.open() && game_frames % pause_every == 0) {
      menu.show(false);
      pause_until = std::chrono::steady_clock::now() + std::chrono::milliseconds(pause_ms);
    }
    if (next_freeze < freeze_at.size() && game_frames == freeze_at[next_freeze]) {
      ++next_freeze;
      frozen = true;
      frozen_until = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
      std::printf("[gx] fotograma %ld del juego presentado: congelado\n", game_frames);
      std::fflush(stdout);
    }
#endif
    if (max_frames >= 0 && ++frames >= max_frames) exiting = true;
  }

#if GATCHA_HAVE_MODULE
  update_motors(guest, true);
  generator.cancel();  // lo hecho vale: se sigue la próxima vez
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
