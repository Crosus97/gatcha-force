// Prueba de runtime/src/settings.cpp (en una carpeta vacía) y menu_input.cpp. No usa la ISO ni aurora.
//   cmake --build <build> --target gatcha-prueba-ajustes && <build>/gatcha-prueba-ajustes <carpeta vacía>
#include "menu.hpp"
#include "settings.hpp"

#include <cstdio>
#include <fstream>
#include <iterator>

namespace fs = std::filesystem;
using namespace gatcha;
using Full = Settings::Fullscreen;

static int failures = 0;
#define CHECK(x) \
  do { \
    if (!(x)) { \
      ++failures; \
      std::printf("FALLO línea %d: %s\n", __LINE__, #x); \
    } \
  } while (0)

static void write(const fs::path& p, const std::string& s) { std::ofstream(p, std::ios::binary) << s; }
static std::string slurp(const fs::path& p) {
  std::ifstream f(p, std::ios::binary);
  return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

// Manejo del menú: Select solo, repetición y botones que el juego no debe ver.
static void test_menu_input() {
  using Pad = MenuInput::Pad;
  constexpr uint16_t kZ = 0x0010, kA = 0x0100, kB = 0x0200, kDown = 0x0004;
  MenuInput in;
  MenuInput::Clock::time_point t{std::chrono::seconds(1)};
  const auto step = [&](Pad p, bool open, int ms = 16) { return in.update(p, open, t += std::chrono::milliseconds(ms)); };

  // Select solo: al soltar, no al pulsar.
  CHECK(!step({.select = true}, false).toggle && !step({.select = true}, false).toggle);
  CHECK(step({}, false).toggle && !step({}, false).toggle);
  // Select + Z, en cualquier orden y soltando antes cualquiera de los dos: no abre.
  step({.select = true}, false);
  step({.button = kZ, .select = true}, false);
  step({.select = true}, false);
  CHECK(!step({}, false).toggle);
  step({.button = kZ}, false);
  step({.button = kZ, .select = true}, false);
  CHECK(!step({.button = kZ}, false).toggle && !step({}, false).toggle);
  // Y el siguiente Select solo vuelve a valer.
  step({.select = true}, false);
  CHECK(step({}, false).toggle);

  // Cerrado no da acciones. Lo que ya estaba pulsado al abrir tampoco cuenta.
  CHECK(!step({.button = kA}, false).accept && !step({.button = kA}, true).accept);
  step({}, true);
  CHECK(step({.button = kA}, true).accept && !step({.button = kA}, true).accept);
  step({}, true);
  // Mantener: un paso, 400 ms y luego cada 120.
  CHECK(step({.button = kDown}, true).dy == 1 && step({.button = kDown}, true, 300).dy == 0);
  CHECK(step({.button = kDown}, true, 101).dy == 1 && step({.button = kDown}, true, 100).dy == 0);
  CHECK(step({.button = kDown}, true, 21).dy == 1);
  step({}, true);
  // Palanca: arriba es positivo; en diagonal, un solo eje; con temblor en el límite, un solo paso.
  CHECK(step({.y = 100}, true).dy == -1 && step({.y = 50}, true).dy == 0 && step({.y = 66}, true).dy == 0);
  step({}, true);
  CHECK(step({.x = -100, .y = 80}, true).dx == -1);
  step({}, true);
  CHECK(step({.x = 60}, true).dx == 0);
  step({}, true);

  // El juego no ve nada con el menú abierto; al cerrarlo con B, no ve esa B hasta que se suelta, y sí los demás.
  CHECK(in.gate({.button = kB}, true).buttons == 0 && !in.gate({}, true).stick);
  auto gate = in.gate({.button = kB, .y = 100}, false);
  CHECK(!(gate.buttons & kB) && (gate.buttons & kA) && !gate.stick);
  gate = in.gate({.button = kB | kA, .y = 100}, false);
  CHECK(!(gate.buttons & kB) && (gate.buttons & kA) && !gate.stick);
  gate = in.gate({}, false);
  CHECK(gate.buttons == 0xFFFF && gate.stick);
  gate = in.gate({.button = kB, .y = 100}, false);
  CHECK(gate.buttons == 0xFFFF && gate.stick);
}

int main(int argc, char** argv) {
  if (argc < 2)
    return 2;
  const fs::path dir = argv[1], f = dir / "config" / "ajustes.ini";
  std::vector<std::string> notices;
  std::string error;
  const auto load = [&] {
    notices.clear();
    return load_settings(f, notices);
  };

  // Falta: valores por defecto, sin avisos y sin crear nada.
  Settings s = load();
  CHECK(s.text_upscale == 0 && s.resolution == 0 && s.fullscreen == Full::kAuto && !s.osd && notices.empty());
  CHECK(!fs::exists(f));

  // Guardar crea la carpeta y el fichero.
  CHECK(save_setting(f, "Pantalla", "rendimiento", "si", error));
  CHECK(slurp(f) == "[Pantalla]\nrendimiento=si\n" && load().osd);

  // Comentarios, claves desconocidas y orden se conservan.
  write(f, "; mío\n[Otro]\nresolucion=9\n\n[Pantalla]\nresolucion = 2\nnueva=x\n\n[Textos]\nampliacion=3\n");
  s = load();
  CHECK(s.resolution == 2 && s.text_upscale == 3 && notices.empty());
  CHECK(save_setting(f, "Pantalla", "resolucion", "4", error) && save_setting(f, "Pantalla", "completa", "no", error));
  CHECK(slurp(f) == "; mío\n[Otro]\nresolucion=9\n\n[Pantalla]\nresolucion=4\nnueva=x\ncompleta=no\n\n[Textos]\nampliacion=3\n");
  s = load();
  CHECK(s.resolution == 4 && s.fullscreen == Full::kNo);

  // CRLF, BOM y sin salto final.
  write(f, "\xEF\xBB\xBF[Textos]\r\nampliacion=1\r\n[Pantalla]\r\ncompleta=si");
  s = load();
  CHECK(s.text_upscale == 1 && s.fullscreen == Full::kYes && notices.empty());
  CHECK(save_setting(f, "Pantalla", "rendimiento", "si", error));
  CHECK(slurp(f) == "\xEF\xBB\xBF[Textos]\r\nampliacion=1\r\n[Pantalla]\r\ncompleta=si\r\nrendimiento=si\r\n");

  // Valores que no valen: por defecto y un aviso cada uno. Vacío: por defecto, sin aviso.
  write(f, "[Textos]\nampliacion=5\n[Pantalla]\nresolucion=-1\ncompleta=yes\nrendimiento=1\n");
  s = load();
  CHECK(s.text_upscale == 0 && s.resolution == 0 && s.fullscreen == Full::kAuto && !s.osd && notices.size() == 4);
  write(f, "[Pantalla]\nresolucion=\n");
  CHECK(load().resolution == 0 && notices.empty());

  // Clave repetida: manda la última, y guardar las cambia todas.
  write(f, "[Pantalla]\nresolucion=1\nresolucion=2\n");
  CHECK(load().resolution == 2);
  CHECK(save_setting(f, "Pantalla", "resolucion", "3", error) && load().resolution == 3);

  // Basura: no falla, y guardar sigue funcionando.
  write(f, std::string("\0\xFF[Pantalla\n=\n[]\n]=[\nresolucion=2", 32));
  s = load();
  CHECK(s.resolution == 0);
  CHECK(save_setting(f, "Pantalla", "resolucion", "2", error) && load().resolution == 2);

  // Demasiado grande o ilegible: aviso, y no se pisa.
  write(f, std::string(70000, 'x'));
  load();
  CHECK(notices.size() == 1 && !save_setting(f, "Pantalla", "resolucion", "2", error) && fs::file_size(f) == 70000);
  fs::remove(f);
  fs::create_directory(f);
  load();
  CHECK(notices.size() == 1 && !save_setting(f, "Pantalla", "resolucion", "2", error));
  fs::remove(f);
  CHECK(!fs::exists(dir / "config" / "ajustes.ini.tmp"));

  test_menu_input();

  std::printf(failures ? "%d fallos\n" : "ajustes: todo bien\n", failures);
  return failures != 0;
}
