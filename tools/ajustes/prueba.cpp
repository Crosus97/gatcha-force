// Prueba de runtime/src/settings.cpp (en una carpeta vacía) y menu_input.cpp. No usa la ISO ni aurora.
//   cmake --build <build> --target gatcha-prueba-ajustes && <build>/gatcha-prueba-ajustes <carpeta vacía>
#include "menu.hpp"
#include "session_log.hpp"
#include "settings.hpp"
#include "texturas/manifest.hpp"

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
  const auto once = [&](Pad p, bool open, int ms) { return in.update(p, open, t += std::chrono::milliseconds(ms)); };
  // Pasa `ms` con el botón puesto, a vueltas de 16 ms como mucho. Devuelve la última.
  const auto step = [&](Pad p, bool open, int ms = 16) {
    for (; ms > 16; ms -= 16)
      in.update(p, open, t += std::chrono::milliseconds(16));
    return once(p, open, ms);
  };
  // La ventana se queda parada con el botón pulsado: no se repite.
  CHECK(step({.button = kDown}, true).dy == 1 && once({.button = kDown}, true, 700).dy == 0);
  step({}, true);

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

  // Canales: L1 (L), anterior; R1 (Z) o R2 (R), siguiente. Un paso por pulsación, y con Select no cuentan.
  constexpr uint16_t kR = 0x0020, kL = 0x0040;
  CHECK(step({.button = kL}, true).channel == -1 && step({.button = kL}, true, 1000).channel == 0);
  step({}, true);
  CHECK(step({.button = kZ}, true).channel == 1);
  step({}, true);
  CHECK(step({.button = kR}, true).channel == 1);
  step({}, true);
  step({.select = true}, true);
  CHECK(step({.button = kZ, .select = true}, true).channel == 0);
  step({}, true);
  CHECK(step({.button = kZ}, false).channel == 0);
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

// Asignar botones: ninguno hace dos cosas y ninguna acción se queda sin botón.
static void test_button_map() {
  using R = ButtonMap::Result;
  ButtonMap start;
  for (int a = 0; a < kPadActions; ++a)
    start.slot[size_t(a)][0] = ButtonCode(100 + a);
  start.slot[kActionA][1] = 200;
  int other = -1;
  ButtonMap m = start;
  CHECK(m.assign(kActionB, 1, 300, other) == R::Done && m.slot[kActionB] == (std::array<ButtonCode, 2>{101, 300}));
  CHECK(m.assign(kActionX, 0, 101, other) == R::Swapped && other == kActionB);
  CHECK(m.slot[kActionX][0] == 101 && m.slot[kActionB] == (std::array<ButtonCode, 2>{102, 300}));
  m = start;
  CHECK(m.assign(kActionX, 1, 101, other) == R::Taken && other == kActionB && m == start);
  CHECK(m.assign(kActionX, 1, 100, other) == R::Done && m.slot[kActionA] == (std::array<ButtonCode, 2>{200, 0}) && m.slot[kActionX][1] == 100);
  m = start;
  CHECK(m.assign(kActionA, 0, 100, other) == R::Done && m == start);
  CHECK(m.assign(kActionA, 0, 200, other) == R::Done && m.slot[kActionA] == (std::array<ButtonCode, 2>{200, 100}));
  CHECK(m.assign(kActionB, 1, 101, other) == R::Done && m.slot[kActionB] == (std::array<ButtonCode, 2>{101, 0}));
  CHECK(!m.clear(kActionB, 0) && m.clear(kActionB, 1) && m.clear(kActionA, 0) && m.slot[kActionA] == (std::array<ButtonCode, 2>{100, 0}));
  // Al azar: siempre se cumplen las dos cosas.
  uint32_t seed = 1;
  const auto next = [&](uint32_t n) { return (seed = seed * 1664525u + 1013904223u) / 65536u % n; };
  m = start;
  bool good = true;
  for (int i = 0; i < 20000; ++i) {
    if (next(4) == 0)
      m.clear(int(next(kPadActions)), int(next(2)));
    else
      m.assign(int(next(kPadActions)), int(next(2)), 100 + next(14), other);
    for (int a = 0; a < kPadActions; ++a) {
      good = good && m.slot[size_t(a)][0] != 0;
      for (int b = 0; b < kPadActions * 2; ++b)
        for (int c = 0; c < b; ++c)
          good = good && (m.slot[size_t(b / 2)][size_t(b % 2)] == 0 || m.slot[size_t(b / 2)][size_t(b % 2)] != m.slot[size_t(c / 2)][size_t(c % 2)]);
    }
  }
  CHECK(good);
  // Lo pulsado al asignar no cuenta para el menú hasta soltarlo.
  MenuInput in;
  MenuInput::Clock::time_point t{std::chrono::seconds(1)};
  const auto step = [&](MenuInput::Pad p) { return in.update(p, true, t += std::chrono::milliseconds(16)); };
  in.swallow();
  CHECK(!step({.button = 0x0100}).accept && !step({.button = 0x0100}).accept && !step({}).accept && step({.button = 0x0100}).accept);
  in.swallow();
  CHECK(!step({.select = true}).toggle && !step({}).toggle && step({.button = 0x0800}).clear);
}

// Carpetas de registros por sesión y nombre de usuario fuera de lo que se escribe.
void test_session_log(const fs::path& dir) {
  const auto hide = [](const char* text) { return gatcha::hide_user(text, "Pepe"); };
  CHECK(hide("en C:\\Users\\Pepe\\Juegos\\a.iso") == "en C:\\Users\\<user>\\Juegos\\a.iso");
  CHECK(hide("C:\\\\Users\\\\José Luis\\\\x") == "C:\\\\Users\\\\<user>\\\\x");
  CHECK(hide("c:/users/otro/x y D:/Users/Ana") == "c:/users/<user>/x y D:/Users/<user>");
  CHECK(hide("/home/deck/.local/x: no") == "/home/<user>/.local/x: no");
  CHECK(hide("no hay /home/deck, ni '/home/deck'") == "no hay /home/<user>, ni '/home/<user>'");
  CHECK(hide("D:\\pepe\\x /run/media/pepe/SD") == "D:\\<user>\\x /run/media/<user>/SD");
  CHECK(hide("D:/pepeta/x Pepe /home") == "D:/pepeta/x Pepe /home");
  CHECK(hide("/home/a/x\n/home/b/y") == "/home/<user>/x\n/home/<user>/y");
  CHECK(hide("") == "" && hide("/") == "/" && hide("/home/") == "/home/");

  const fs::path logs = dir / "sesiones" / "logs";
  for (const char* name : {"2026-01-01_00-00-00", "2026-01-02_00-00-00", "2026-01-02_00-00-00-2", "2026-01-03_00-00-00"}) {
    fs::create_directories(logs / name);
    write(logs / name / "juego.log", "x");
  }
  write(logs / "2026-01-02_00-00-00" / "mio.txt", "x");
  fs::create_directories(logs / "otra");
  write(logs / "otra" / "juego.log", "x");
  const fs::path a = gatcha::new_session_folder(logs, 2), b = gatcha::new_session_folder(logs, 20);
  CHECK(!a.empty() && !b.empty() && a != b && fs::is_directory(a) && a.parent_path() == logs);
  CHECK(!fs::exists(logs / "2026-01-01_00-00-00") && !fs::exists(logs / "2026-01-02_00-00-00-2"));
  CHECK(fs::exists(logs / "2026-01-02_00-00-00" / "mio.txt") && !fs::exists(logs / "2026-01-02_00-00-00" / "juego.log"));
  CHECK(fs::exists(logs / "2026-01-03_00-00-00" / "juego.log") && fs::exists(logs / "otra" / "juego.log"));
  write(dir / "fichero", "x");
  CHECK(gatcha::new_session_folder(dir / "fichero").empty());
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

  // Imagen.
  s = load();
  CHECK(s.vsync && s.wait_effects && !s.fps);
  using Graphics = Settings::Graphics;
  write(f, "[Pantalla]\ngraficos=vulkan\n[Avisos]\nwindows=0.4.0 (beta)\n");
  CHECK(load().graphics == Graphics::kVulkan && load().notice_seen == "0.4.0 (beta)");
  write(f, "[Pantalla]\ngraficos=d3d11\n");
  CHECK(load().graphics == Graphics::kAuto && load().notice_seen.empty());
  write(f, "[Pantalla]\nsincronia=no\nfps=si\nesperar_efectos=no\n");
  s = load();
  CHECK(!s.vsync && s.fps && !s.wait_effects && notices.empty());
  write(f, "[Pantalla]\nsincronia=0\nfps=1\nesperar_efectos=x\n");
  s = load();
  CHECK(s.vsync && !s.fps && s.wait_effects && notices.size() == 3);

  // Sonido y vibración: lo que falta es de la partida; lo elegido manda.
  write(f, "[Sonido]\nsalida=mono\nmusica=0\nvoces=100\n[Controles]\nvibracion1=si\nvibracion4=no\n");
  s = load();
  CHECK(notices.empty() && s.game.mono == true && s.game.volume[0] == 0 && !s.game.volume[1] && s.game.volume[2] == 100);
  CHECK(s.game.rumble[0] == true && !s.game.rumble[1] && s.game.rumble[3] == false);
  {
    const GameOptions saved{.mono = false, .volume = {60, 70, 80}, .rumble = 0b1010};
    const GameOptions used = s.game.over(saved);
    CHECK(used.mono && used.volume == (std::array<uint8_t, 3>{0, 70, 100}) && used.rumble == 0b0011);
    GameChoices c;
    c.choose(saved, saved);
    CHECK(c.over({}) == GameOptions{} && GameChoices::all(used).over(saved) == used);
    c.choose(saved, used);
    CHECK(c.over(saved) == used && !c.volume[1] && !c.rumble[1]);
  }
  write(f, "[Sonido]\nsalida=si\nmusica=101\nefectos=-1\nvoces=5x\n[Controles]\nvibracion1=1\nvibracion5=si\n");
  s = load();
  CHECK(notices.size() == 5 && s.game.over({}) == GameOptions{});

  // Texturas HD.
  write(f, "[Texturas]\nhd=si\nmodelo=pbrify\nescala=4\n");
  s = load();
  CHECK(s.hd_textures && s.hd_pbrify && s.hd_scale == 4 && notices.empty());
  write(f, "[Texturas]\nhd=1\nmodelo=otro\nescala=3\n");
  s = load();
  CHECK(!s.hd_textures && !s.hd_pbrify && s.hd_scale == 0 && notices.size() == 3);
  {
    const fs::path pack = dir / "texturas-hd", m = pack / "manifiesto.txt";
    const std::string head = "gatcha-texturas-hd receta=" + std::to_string(hd::kRecipe) + " disco=00000000000000ab modelo=pbrify escala=2 pesos=1\n";
    fs::create_directories(pack);
    CHECK(!hd::read_pack(pack, 0xab).found);
    write(m, head + "tex1_a 1\ntex1_b original\n");
    auto i = hd::read_pack(pack, 0xab);
    CHECK(i.found && i.current && !i.complete && i.pbrify && i.scale == 2 && i.done == 2);
    CHECK(!hd::read_pack(pack, 0xac).found);  // de otro disco
    write(m, head + "tex1_a 1\nfin 1\n");
    CHECK(hd::read_pack(pack, 0xab).complete);
    write(m, "gatcha-texturas-hd receta=0 disco=00000000000000ab modelo=mezcla escala=4 pesos=1\nfin 0\n");
    i = hd::read_pack(pack, 0xab);
    CHECK(i.complete && !i.current && !i.pbrify && i.scale == 4);
    write(m, "basura\nfin 3\n");
    CHECK(!hd::read_pack(pack, 0xab).found);
    fs::remove_all(pack);
  }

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
  test_button_map();
  test_session_log(dir);

  std::printf(failures ? "%d fallos\n" : "ajustes: todo bien\n", failures);
  return failures != 0;
}
