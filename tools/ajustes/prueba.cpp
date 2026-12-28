// Prueba de runtime/src/settings.cpp en una carpeta vacía. No usa la ISO ni aurora.
//   cmake --build <build> --target gatcha-prueba-ajustes && <build>/gatcha-prueba-ajustes <carpeta vacía>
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

  std::printf(failures ? "%d fallos\n" : "ajustes: todo bien\n", failures);
  return failures != 0;
}
