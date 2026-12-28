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
//   --datos DIR       todo lo que se escribe va dentro de DIR: user/GC (tarjeta y ajustes de la consola),
//                     config, cache, registros, logs (salida de la sesión) y fallos (informes). Es lo que
//                     usa la release
//   --importar FICHERO  antes de empezar, copia a la tarjeta la partida de un .gci o una .raw de Dolphin
//   --modulo FICHERO  módulo del juego (solo en la release, que lo lleva aparte)
//   --pantalla-completa
//   --pantalla-completa-auto  completa, salvo que los ajustes digan que no (la pasa el lanzador en Big Picture)
//   --ajustes FICHERO  ajustes del jugador (docs/MENU-AJUSTES.md); por defecto, config/ajustes.ini en la carpeta de
//                     datos. Lo que se pida aquí manda sobre él y no se guarda. Con guion o semilla no se lee
//                     ni se escribe, salvo que se pida con esta opción
//   --resolucion N    resolución interna: auto (la de la ventana) o de 1 a 4 veces 640x480
//   --escalado-textos N  amplía al cargarlas las texturas de textos, menús y HUD: auto (por defecto, según la
//                     altura de la imagen), 1 (sin ampliar) o de 2 a 4
//   --osd             empieza con los datos de rendimiento en pantalla (F1, o Select + R1 en el mando)
//   --registro DIR    carpeta del registro de rendimiento, una línea por segundo (por defecto, registros
//                     en la carpeta de datos del usuario; con guion o semilla no se escribe)
//   --perfil FICHERO  cada milisegundo, qué hilo del juego corre y dónde (CSV)
//   --sin-sonido      no abre la tarjeta de sonido
//   --volcado-audio FICHERO  guarda lo que se envía a la tarjeta (s16 estéreo, 32 kHz)
//   --prueba-parada N MS  para el hilo principal MS milisegundos en el fotograma N del juego (como
//                     al arrastrar la ventana)
//   --prueba-reloj S  el reloj del juego arranca como si llevara S segundos en marcha
//   --avance N        sin esperas ni vsync hasta el fotograma N (el reloj del juego salta al
//                     siguiente suceso); después, normal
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

#if GATCHA_HAVE_MODULE
#include "crash.hpp"
#include "disc.hpp"
#include "guest.hpp"
#include "module_loader.hpp"
#include "osd.hpp"
#include "settings.hpp"
#include "text_textures.hpp"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_stdinc.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif
#endif

#include <algorithm>
#include <vector>
#include <chrono>
#include <optional>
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

// Mandos de aurora (SDL3) → copia que lee PADRead nativa. Solo desde el hilo principal.
void update_pads(gatcha::Guest& guest, gatcha::Osd& osd) {
  PADStatus status[PAD_CHANMAX];
  PADRead(status);
  // Select + R1 (Z) enseña u oculta los datos de rendimiento; el juego no ve esa Z.
  static bool held = false;
  const bool combo = (status[0].extButton & PAD_BUTTON_BACK) != 0 && (status[0].button & PAD_TRIGGER_Z) != 0;
  if (combo && !held)
    osd.visible = !osd.visible;
  held = combo;
  if (combo)
    status[0].button &= uint16_t(~PAD_TRIGGER_Z);
  gatcha::Guest::Pads pads;
  for (size_t i = 0; i < pads.size(); ++i) {
    const PADStatus& s = status[i];
    pads[i] = {.button = s.button, .stick_x = s.stickX, .stick_y = s.stickY, .substick_x = s.substickX,
               .substick_y = s.substickY, .trigger_l = s.triggerLeft, .trigger_r = s.triggerRight,
               .analog_a = s.analogA, .analog_b = s.analogB, .err = s.err};
  }
  guest.set_pads(pads);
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
  bool sound = true;
  bool use_card = true;
  gatcha::Osd osd;
  std::string log_dir, profile_path;
  std::string card_dir, data_dir, import_from, module_path;
  bool fullscreen_auto = false;
  std::string settings_file;
  std::optional<uint32_t> text_upscale_arg, resolution_arg;
  std::optional<bool> fullscreen_arg, osd_arg;
  std::string sound_dump, times_path;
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
    } else if (std::strcmp(argv[i], "--pantalla-completa") == 0) {
      fullscreen_arg = true;
    } else if (std::strcmp(argv[i], "--pantalla-completa-auto") == 0) {
      fullscreen_auto = true;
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
    } else if (std::strcmp(argv[i], "--perfil") == 0 && i + 1 < argc) {
      profile_path = argv[++i];
    } else if (std::strcmp(argv[i], "--osd") == 0) {
      osd_arg = true;
    } else if (std::strcmp(argv[i], "--registro") == 0 && i + 1 < argc) {
      log_dir = argv[++i];
    } else if (std::strcmp(argv[i], "--sin-tarjeta") == 0) {
      use_card = false;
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
    std::fprintf(stderr, "gatcha-runtime: %s\n", error.c_str());
    return 1;
  }
#endif
  if (!disc.open(iso, error) || !guest.load(disc, console_type, error)) {
    std::fprintf(stderr, "gatcha-runtime: %s\n", error.c_str());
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
  if (!data_dir.empty()) {
    // La salida de la sesión, a un fichero: de ahí la copia el informe si el juego falla.
    std::error_code ec;
    const std::filesystem::path logs = as_path(data_dir) / "logs", log = logs / "juego.log";
    std::filesystem::create_directories(logs, ec);
    std::filesystem::rename(log, logs / "juego-anterior.log", ec);
    std::printf("gatcha-runtime: registro de la sesión en %s\n", as_text(log).c_str());
    std::fflush(stdout);
#ifdef _WIN32
    const bool redirected = _wfreopen(log.c_str(), L"w", stdout) && _dup2(_fileno(stdout), _fileno(stderr)) == 0;
    std::setvbuf(stdout, nullptr, _IONBF, 0);
#else
    const bool redirected = std::freopen(log.c_str(), "w", stdout) && dup2(fileno(stdout), fileno(stderr)) >= 0;
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
#endif
    if (redirected)
      gatcha::crash::install(as_path(data_dir) / "fallos", log, &guest.cpu());
    if (log_dir.empty())
      log_dir = as_text(as_path(data_dir) / "registros");
  }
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
      std::fprintf(stderr, "[ajustes] %s\n", line.c_str());
  }
  using Fullscreen = gatcha::Settings::Fullscreen;
  const bool fullscreen =
      fullscreen_arg.value_or(settings.fullscreen == Fullscreen::kAuto ? fullscreen_auto
                                                                       : settings.fullscreen == Fullscreen::kYes);
  const uint32_t text_upscale = text_upscale_arg.value_or(settings.text_upscale);
  const uint32_t resolution = resolution_arg.value_or(settings.resolution);
  osd.visible = osd_arg.value_or(settings.osd);
  bool osd_saved = osd.visible;
  std::printf("[ajustes] %s: textos x%u, resolución x%u (0: automático), pantalla completa %s, rendimiento %s\n",
              settings_path.empty() ? "sin fichero" : as_text(settings_path).c_str(), text_upscale, resolution,
              fullscreen ? "sí" : "no", osd.visible ? "sí" : "no");
  guest.fast_until = fast_until > 0 ? uint64_t(fast_until) : 0;
  guest.alarm_test = alarm_test;
  guest.clock_test_s = clock_test_s;
  guest.test_seed = seed;
  if (!times_path.empty() && !guest.time_frames_to(times_path))
    std::fprintf(stderr, "gatcha-runtime: no se puede escribir %s\n", times_path.c_str());
  guest.idle_sleep = idle_sleep;
  guest.spin_wait_ms = spin_wait_ms;
  guest.dvd_test = dvd_test;
  guest.fpu_test = fpu_test;
  guest.gx().stream = gx_stream;
  if (log_dir.empty() && pad_script.empty() && seed == 0) {
    char* pref = SDL_GetPrefPath(nullptr, "Gatcha Force");
    log_dir = pref ? std::string(pref) + "registros" : "";
    SDL_free(pref);
  }
  if (!log_dir.empty()) {
    if (osd.log_to(std::filesystem::path(std::u8string(log_dir.begin(), log_dir.end()))))
      std::printf("[registro] rendimiento en %s\n", log_dir.c_str());
    else
      std::fprintf(stderr, "gatcha-runtime: no se puede escribir el registro en %s\n", log_dir.c_str());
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
      std::printf("[tarjeta] %s\n", line.c_str());
    if (guest.card().open(folder, error))
      std::printf("[tarjeta] ranura A: %s, %zu partidas\n", card_dir.c_str(), guest.card().files());
    else
      std::fprintf(stderr, "gatcha-runtime: sin tarjeta de memoria: %s\n", error.c_str());
    for (const std::string& line : guest.card().log())
      std::printf("[tarjeta] %s\n", line.c_str());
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
  config.vsync = fast_until <= 0;
  config.startFullscreen = fullscreen;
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
  config.emulateXfb = true;  // el juego presenta con su copia a la XFB (GXCopyDisp)
  const AuroraInfo info = aurora_initialize(argc, argv, &config);
  // Imagen 4:3 con bandas en pantallas de otra proporción. Hay que pedirlo: aurora declara FIT por
  // defecto, pero el ajuste que lo aplica arranca apagado y la imagen se estira.
  AuroraSetViewportPolicy(AURORA_VIEWPORT_FIT);
#if GATCHA_HAVE_MODULE
  aurora::set_pipeline_notice(&gatcha::draw_pipeline_notice);
  aurora::set_texture_upscale_c8(gatcha::kTextTexturesC8);
  VISetFrameBufferScale(float(resolution));  // 0: la de la ventana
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
    std::fprintf(stderr, "gatcha-runtime: no se puede escribir %s\n", sound_dump.c_str());
  if (std::string error; sound && !guest.audio_out().open(error))
    std::fprintf(stderr, "gatcha-runtime: sin salida de sonido (%s); el juego sigue mudo\n", error.c_str());
  PADInit();
  set_keyboard_defaults();
  if (!profile_path.empty())
    guest.profile_to(profile_path);
  std::thread cpu([] { guest.run(); });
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
#endif
  while (!exiting) {
    const AuroraEvent* event = aurora_update();
    while (event != nullptr && event->type != AURORA_NONE) {
      if (event->type == AURORA_EXIT) exiting = true;
#if GATCHA_HAVE_MODULE
      if (event->type == AURORA_SDL_EVENT && event->sdl.type == SDL_EVENT_KEY_DOWN &&
          event->sdl.key.scancode == SDL_SCANCODE_F1 && !event->sdl.key.repeat)
        osd.visible = !osd.visible;
#endif
      ++event;
    }
#if GATCHA_HAVE_MODULE
    update_pads(guest, osd);
    if (osd.visible != osd_saved) {
      osd_saved = osd.visible;
      if (std::string why; !settings_path.empty() &&
                           !gatcha::save_setting(settings_path, "Pantalla", "rendimiento", osd_saved ? "si" : "no", why))
        std::fprintf(stderr, "[ajustes] no se guardan: %s\n", why.c_str());
    }
    aurora::set_texture_upscale(text_upscale != 0 ? text_upscale : texture_upscale_for(aurora_get_window_size().fb_height));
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
      aurora_enable_vsync(true);
    ++game_frames;
    {
      using Clock = std::chrono::steady_clock;
      auto t0 = Clock::now();
      double ms = 0;
      // Sin esto, aurora omite los dibujos cuyo shader aún se está compilando y los objetos
      // aparecen de golpe más tarde.
      AuroraSetDrawsBlocking(true);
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
