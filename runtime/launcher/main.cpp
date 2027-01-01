// SPDX-License-Identifier: GPL-3.0-or-later
// gatcha-force: programa de la release con el runtime nativo (docs/RUNTIME-NATIVO.md, 17.30).
//
//   gatcha-force --prepare --game=<iso> --data <dir>    genera el módulo del juego en <dir>/build
//   gatcha-force [--iso <iso>] --data <dir> [args...]   juega; args van a gatcha-runtime
//   gatcha-force --texturas-hd --iso <iso> --data <dir>  genera las texturas HD en <dir>/texturas-hd (docs/TEXTURAS-HD.md);
//                       con --prepare, después de preparar el juego
//   (la imagen del disco puede ser .iso, .rvz o .gcz)
//   gatcha-force --importar <.gci o .raw> --data <dir>  juega con esa partida de Dolphin (la copia)
//
// La release trae compilado el runtime (bin/gatcha-runtime), sin nada del juego. prepare saca main.dol
// de la ISO del jugador, lo traduce a C con DolRecomp y lo compila con el clang recortado de la
// release. El resto del disco se lee de la ISO al jugar. "progress <0-1> <texto>" y "wrong-input" son
// las líneas que entiende RecompLauncher. Los textos salen en español si el sistema está en español y, si no, en inglés.
#include "gatcha_version.hpp"
#include "platform.hpp"
#include "settings.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr char kDiscId[] = "GG4E08";
const char* const kModule = platform::kWindows ? "gg4e08_module.dll" : "gg4e08_module.so";
const char* const kClang = platform::kWindows ? "toolchain/bin/clang-23" : "toolchain/bin/clang";
// Súbelo cuando cambie lo que produce prepare y no lo recoja tools_identity (opciones del compilador).
constexpr char kBuildVersion[] = "nativo-1";

fs::path g_home;  // carpeta de la release

// RecompLauncher enseña estos textos tal cual.
bool spanish() {
  static const bool es = platform::spanish();
  return es;
}
std::string tr(const char* es, const char* en) { return spanish() ? es : en; }

void progress(double value, const std::string& text) {
  std::printf("progress %.3f %s\n", value, text.c_str());
  std::fflush(stdout);
}

[[noreturn]] void fail(const std::string& reason) {
  std::fflush(stdout);
  std::fprintf(stderr, "%s\n", reason.c_str());
  if (platform::silent())
    platform::show_message(reason);
  std::exit(1);
}

// Texto y fuentes: docs/WINDOWS.md, apartado 11.
std::string blocked_reason() {
  if (!platform::smart_app_control_on())
    return tr("Windows ha bloqueado Gatcha Force: una directiva de control de aplicaciones de este PC no deja abrir programas sin "
              "firma. Si el PC es de una empresa o un centro, pregunta a quien lo administra.",
              "Windows has blocked Gatcha Force: an application control policy on this PC doesn't allow unsigned programs. If the "
              "PC belongs to a company or school, ask its administrator.");
  return tr("Windows ha bloqueado Gatcha Force con Smart App Control, una función de Windows 11 que impide abrir programas sin "
            "firma que no conoce. Gatcha Force compila parte del juego en tu PC, y esa parte no puede llevar firma. Para "
            "comprobarlo, abre Seguridad de Windows > Control de aplicaciones y navegador > Smart App Control. No admite "
            "excepciones para un solo programa: para jugar habría que apagarlo. Es decisión tuya, porque protege todo el PC. "
            "Según Microsoft, con las actualizaciones recientes se puede volver a activar sin reinstalar Windows.",
            "Windows has blocked Gatcha Force with Smart App Control, a Windows 11 feature that stops unsigned programs it "
            "doesn't know. Gatcha Force compiles part of the game on your PC, and that part can't be signed. To check it, open "
            "Windows Security > App & browser control > Smart App Control. It has no exceptions for a single program: to play "
            "you would have to turn it off. That is your decision, because it protects the whole PC. According to Microsoft, "
            "with recent updates it can be turned back on without reinstalling Windows.");
}

[[noreturn]] void wrong_game(const std::string& reason) {
  std::printf("wrong-input game %s\n", reason.c_str());
  std::fflush(stdout);
  std::exit(1);
}

// Últimas líneas de un programa, para enseñarlas si falla.
struct Tail {
  std::vector<std::string> lines;
  void operator()(const std::string& l) {
    lines.push_back(l);
    if (lines.size() > 15)
      lines.erase(lines.begin());
  }
  [[noreturn]] void fail(const std::string& what, int code) const {
    if (code == platform::kBlocked)
      ::fail(blocked_reason());
    for (const auto& l : lines)
      std::fprintf(stderr, "  %s\n", l.c_str());
    if (platform::smart_app_control_on())  // puede haber cortado un programa a medias sin decir que ha sido él
      std::fprintf(stderr, "%s\n", tr("Smart App Control está activado en este PC y puede ser la causa: se mira en Seguridad de "
                                      "Windows > Control de aplicaciones y navegador.",
                                      "Smart App Control is on in this PC and may be the cause: see Windows Security > App & "
                                      "browser control.").c_str());
    ::fail(what + tr(" ha fallado (código ", " failed (code ") + std::to_string(code) + ").");
  }
};

void run_or_fail(const std::vector<std::string>& argv, const std::string& what) {
  Tail tail;
  if (const int code = platform::run(argv, std::ref(tail)); code != 0)
    tail.fail(what, code);
}

std::string part(const char* relative) {
  const fs::path p = g_home / relative;
  if (!fs::exists(p))
    fail(tr("Falta ", "Missing from the installation: ") + p.string() + tr(" en la instalación. Reinstala el juego.", ". Reinstall the game."));
  return p.string();
}

std::string program(const std::string& relative) { return part((relative + (platform::kWindows ? ".exe" : "")).c_str()); }

std::string read_file(const fs::path& p) {
  std::ifstream f(p, std::ios::binary);
  return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

uint64_t fnv1a(const std::string& data, uint64_t h = 0xCBF29CE484222325ull) {
  for (const unsigned char b : data)
    h = (h ^ b) * 0x100000001B3ull;
  return h;
}

std::string hex(uint64_t v) {
  char text[17];
  std::snprintf(text, sizeof text, "%016llx", static_cast<unsigned long long>(v));
  return text;
}

// Identidad de la copia del jugador: tamaño y cabecera del disco.
std::string copy_identity(const fs::path& iso) {
  std::ifstream f(iso, std::ios::binary);
  std::string head(0x440, '\0');
  f.read(head.data(), std::streamsize(head.size()));
  return std::to_string(fs::file_size(iso)) + "-" + hex(fnv1a(head));
}

// Identidad de lo que genera el módulo: si cambia algo, hay que compilarlo otra vez.
std::string tools_identity() {
  std::vector<fs::path> files = {program("bin/dolrecomp"), program("bin/gatcha-dol"), program(kClang)};
  for (const auto& e : fs::recursive_directory_iterator(part("module")))
    if (e.is_regular_file())
      files.push_back(e.path());
  std::sort(files.begin() + 3, files.end());
  uint64_t h = fnv1a(kBuildVersion);
  for (const auto& f : files)
    h = fnv1a(read_file(f), fnv1a(f.filename().string(), h));
  return hex(h);
}

// Tres maneras de escribir un texto en build.ninja: argumento de una orden (platform::quote), valor de una
// variable ($ como $$) y ruta de una línea build ($, espacio y : con $ delante).
std::string escape(const std::string& s, const char* special) {
  std::string out;
  for (const char c : s) {
    if (c == '\n')
      fail(tr("Ruta con salto de línea: no se puede usar.", "The path has a line break: it can't be used."));
    if (std::strchr(special, c))
      out.push_back('$');
    out.push_back(c);
  }
  return out;
}

std::string arg(const std::string& a) { return " " + escape(platform::quote(a), "$"); }
std::string ninja_path(const std::string& s) { return escape(s, "$ :"); }

struct Options {
  bool prepare = false, textures = false;
  fs::path game, data;
  std::vector<std::string> rest;
};

Options parse(int argc, char** argv) {
  Options o;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    const auto value = [&](const std::string& flag) -> std::optional<std::string> {
      if (a == flag && i + 1 < argc)
        return std::string(argv[++i]);
      if (a.rfind(flag + "=", 0) == 0)
        return a.substr(flag.size() + 1);
      return std::nullopt;
    };
    if (a == "--prepare")
      o.prepare = true;
    else if (a == "--texturas-hd")
      o.textures = true;
    else if (auto v = value("--game"))
      o.game = *v;
    else if (auto w = value("--iso"))
      o.game = *w;
    else if (auto d = value("--data"))
      o.data = *d;
    else
      o.rest.push_back(a);
  }
  if (o.data.empty())
    if (const char* d = std::getenv("RECOMPLAUNCHER_DATA"); d && *d)
      o.data = d;
  if (o.data.empty())
    fail(tr("Falta --data <carpeta>.", "Missing --data <folder>."));
  o.data = fs::absolute(o.data);
  return o;
}

// Genera las texturas HD con lo que digan los ajustes y las deja puestas. Escribe el progreso entre `from` y 1.
// Devuelve el motivo si no se puede.
std::string make_textures(const Options& o, const fs::path& iso, double from) {
  const fs::path file = o.data / "config" / "ajustes.ini";
  std::vector<std::string> notices;
  const gatcha::Settings s = gatcha::load_settings(file, notices);
  const unsigned scale = s.hd_scale ? s.hd_scale : platform::screen_height() > 1080 ? 4 : 2;
  const std::string making = tr("Generando las texturas HD", "Making the HD textures");
  progress(from, making);
  Tail tail;
  const int code = platform::run({program("bin/gatcha-texturas"), "genera", iso.string(), (o.data / "texturas-hd").string(), "--modelo",
                        s.hd_pbrify ? "pbrify" : "mezcla", "--escala", std::to_string(scale)},
                       [&](const std::string& l) {
                         unsigned n = 0, total = 0;
                         if (std::sscanf(l.c_str(), "progreso %u %u", &n, &total) == 2 && total)
                           progress(from + (0.999 - from) * n / total,
                                    making + " (" + std::to_string(n) + "/" + std::to_string(total) + ")");
                         else if (l[0] != '[')  // entre corchetes, los datos de la gráfica
                           tail(l);
                       });
  if (code != 0) {
    for (const auto& l : tail.lines)
      std::fprintf(stderr, "  %s\n", l.c_str());
    return code == 4   ? tr("Las texturas HD necesitan una tarjeta gráfica con Vulkan.", "HD textures need a graphics card with Vulkan.")
           : code == 5 ? tr("No hay espacio en el disco para las texturas HD.", "Not enough disk space for the HD textures.")
                       : tr("No se han podido generar las texturas HD (código ", "The HD textures could not be made (code ") +
                             std::to_string(code) + ").";
  }
  std::string error;
  if (!gatcha::save_setting(file, "Texturas", "hd", "si", error))
  {
    std::fprintf(stderr, "%s\n", error.c_str());
    return tr("Las texturas HD están hechas, pero no se guarda el ajuste. Actívalas en el menú del juego.",
              "The HD textures are made, but the setting can't be saved. Turn them on in the game's menu.");
  }
  return "";
}

// Lo último de prepare. El juego ya está listo: si las texturas fallan, se dice y se puede jugar igual.
int finish(const Options& o, const fs::path& iso, double from, const std::string& text) {
  if (o.textures)
    if (const std::string why = make_textures(o, iso, from); !why.empty()) {
      std::fprintf(stderr, "%s\n", why.c_str());
      progress(1.0, why + tr(" El juego está listo; puedes generarlas más tarde desde su menú.",
                                " The game is ready; you can make them later from its menu."));
      return 0;
    }
  progress(1.0, text);
  return 0;
}

int prepare(const Options& o) {
  const auto t0 = std::chrono::steady_clock::now();
  progress(0.0, tr("Comprobando tu copia", "Checking your copy"));
  if (o.game.empty())
    wrong_game(tr("No se ha indicado la copia del juego.", "No copy of the game was given."));
  if (std::error_code ec; !fs::is_regular_file(o.game, ec))
    wrong_game(tr("No se encuentra el fichero: ", "File not found: ") + o.game.string());
  std::string ext = o.game.extension().string();
  std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return char(std::tolower(c)); });
  if (ext != ".iso" && ext != ".rvz" && ext != ".gcz")
    wrong_game(tr("Hace falta una imagen del disco en .iso, .rvz o .gcz.", "A disc image is needed: .iso, .rvz or .gcz."));
  const std::string other_disc =
      tr("Este disco no es Gotcha Force USA (GG4E08).", "This disc is not Gotcha Force USA (GG4E08).");
  if (ext != ".gcz") {  // en GCZ la cabecera del disco va comprimida: la comprueba gatcha-dol
    std::ifstream f(o.game, std::ios::binary);
    char head[0x5E] = {};  // RVZ guarda la cabecera del disco en 0x58
    f.read(head, sizeof head);
    if (std::memcmp(ext == ".rvz" ? head + 0x58 : head, kDiscId, 6) != 0)
      wrong_game(other_disc);
  }

  const fs::path iso = fs::absolute(o.game);
  const fs::path build = o.data / "build", stamp = build / "prepared.txt", module = build / kModule;
  const std::string identity = "copy=" + copy_identity(iso) + "\ntools=" + tools_identity() + "\n";
  const std::string stamp_text = identity + "iso=" + iso.string() + "\n";
  fs::create_directories(build);
  if (fs::is_regular_file(module) && read_file(stamp).rfind(identity, 0) == 0) {
    std::ofstream(stamp, std::ios::binary) << stamp_text;  // la misma copia puede estar ahora en otra carpeta
    return finish(o, iso, 0.0, "Gatcha Force " GATCHA_VERSION + tr(": el juego ya estaba preparado, no hay que recompilarlo", ": the game was already set up, nothing to rebuild"));
  }
  // Lo más largo que se escribe ahí dentro: 260 caracteres es el límite de un Windows sin cambiar.
  if (platform::path_too_long(build / "dolrecomp-output/generated/chunks_reserve/chunk_0000_text0_80003100.c"))
    fail(tr("La carpeta de Gatcha Force está en una ruta demasiado larga para Windows. Muévela a otra con la ruta más corta, por ejemplo dentro de "
            "C:\\Games, y prueba otra vez. Ahora está en ",
            "The Gatcha Force folder is in a path too long for Windows. Move it to one with a shorter path, for example inside C:\\Games, and try "
            "again. It is now in ") + o.data.string());
  fs::remove(stamp);  // lo que quede de una compilación cortada no cuenta como terminado

  progress(0.02, tr("Sacando el programa del juego de tu disco", "Taking the game's program out of your disc"));
  const fs::path dol = build / "dol", out = build / "dolrecomp-output", obj = build / "obj";
  for (const fs::path& p : {dol, out, obj})
    fs::remove_all(p);
  {
    Tail tail;
    if (const int code = platform::run({program("bin/gatcha-dol"), iso.string(), dol.string()}, std::ref(tail)); code != 0) {
      for (const auto& l : tail.lines)
        if (l.find("no Gotcha Force") != std::string::npos)  // disc.cpp
          wrong_game(other_disc);
      tail.fail(tr("La lectura del disco", "Reading the disc"), code);
    }
  }

  progress(0.04, tr("Traduciendo el código del juego a C", "Translating the game's code to C"));
  unsigned jobs = std::max(1u, std::thread::hardware_concurrency());
  if (const unsigned fit = platform::jobs_for_memory())
    jobs = std::min(jobs, fit);
  run_or_fail({program("bin/dolrecomp"), "-j" + std::to_string(jobs), "--backend=c", "--cpu", "gekko", "--gamecube",
               "--c-direct-calls", "--c-reduced-entries", "--entry-hooks", part("module/GG4E08-hooks.txt"), (dol / "main.dol").string(),
               out.string()},
              "DolRecomp");

  // Lo mismo que runtime/module/CMakeLists.txt.
  progress(0.08, tr("Preparando la compilación", "Getting ready to compile"));
  const fs::path gen = out / "generated", source = part("module");
  std::vector<fs::path> sources;
  std::error_code ec;
  for (const char* folder : {"chunks", "chunks_reserve"}) {
    const size_t before = sources.size();
    for (fs::directory_iterator it(gen / folder, ec), end; !ec && it != end; it.increment(ec))
      if (it->path().extension() == ".c")
        sources.push_back(it->path());
    if (sources.size() == before)
      fail(tr("DolRecomp no ha generado código.", "DolRecomp made no code."));
  }
  // Los más grandes primero: alguno tarda minutos y no puede quedarse solo para el final.
  std::sort(sources.begin(), sources.end(), [](const fs::path& a, const fs::path& b) {
    const auto x = fs::file_size(a), y = fs::file_size(b);
    return x != y ? x > y : a < b;
  });
  sources.push_back(source / "module_glue.c");
  for (const char* s : {"cpu.c", "cpu_exception.c", "cpu_interpreter.c", "cpu_interpreter_table.c",
                        "cpu_interpreter_float.c", "cpu_interpreter_integer.c"})
    sources.push_back(source / "GXRuntime/src/core" / s);
  {
    // Linux: cabeceras de glibc de la release y enlace sin libc; sus símbolos los da gatcha-runtime al cargarlo.
    // Windows: lo de llvm-mingw, dentro de la DLL; solo pide KERNEL32 y el UCRT, que vienen con Windows.
    std::ofstream ninja(build / "build.ninja", std::ios::binary);
    ninja << "# Generado por gatcha-force --prepare\n"
          << "cc =" << arg(program(kClang))
          << (platform::kWindows ? " --target=x86_64-w64-mingw32" : arg("--sysroot=" + part("toolchain/sysroot"))) << "\n"
          << "opt = -O3\n"
          << "cflags = -std=gnu11" << (platform::kWindows ? "" : " -fPIC") << " -fvisibility=hidden -ffp-contract=off -fno-fast-math -DNDEBUG"
          << " -DDOLRECOMP_NO_MEM_WRITE_JOURNAL -DGATCHA_MODULE_SHARED"
          << arg("-DDOLRECOMP_CPU_HEADER=\"core/cpu.h\"") << arg("-I" + gen.string()) << arg("-I" + dol.string())
          << arg("-I" + (source / "GXRuntime/include").string()) << arg("-I" + source.string()) << "\n"
          << "ldflags = -shared -fuse-ld=lld"
          << (platform::kWindows ? std::string(" -static") : std::string(" -nostdlib -Wl,-soname,") + kModule) << "\n"
          << "rule cc\n  command = $cc $opt $cflags -c $in -o $out\n  description = CC $out\n"
          << "rule link\n  command = $cc $ldflags -o $out @$out.rsp\n"
          << "  rspfile = $out.rsp\n  rspfile_content = $in\n  description = LINK $out\n";
    std::string objects;
    for (size_t i = 0; i < sources.size(); ++i) {
      const std::string name = "obj/" + std::to_string(i) + "_" + sources[i].stem().string() + ".o";
      ninja << "build " << name << ": cc " << ninja_path(sources[i].string()) << "\n";
      if (sources[i].parent_path().filename() == "chunks_reserve")
        ninja << "  opt = -O1\n";  // la copia de reserva casi no se ejecuta
      objects += " " + name;
    }
    ninja << "build " << kModule << ".tmp: link" << objects << "\n";
    if (!ninja.flush())
      fail(tr("No se puede escribir en ", "Can't write to ") + build.string() + ".");
  }

  const std::string compiling = tr("Compilando el juego", "Compiling the game");
  progress(0.09, compiling);
  Tail tail;
  const int code = platform::run({program("toolchain/bin/ninja"), "-j", std::to_string(jobs)},
                       [&](const std::string& l) {
                         tail(l);
                         unsigned n = 0, total = 0;
                         if (std::sscanf(l.c_str(), "[%u/%u]", &n, &total) == 2 && total)
                           progress(0.09 + 0.90 * n / total, compiling + " (" + std::to_string(n) + "/" +
                                                                 std::to_string(total) + ")");
                       },
                       build);
  if (code != 0)
    tail.fail(tr("La compilación del juego", "Compiling the game"), code);
  // En Windows el antivirus puede tener abierto un momento lo que se acaba de escribir.
  for (int left = 50; fs::rename(build / (std::string(kModule) + ".tmp"), module, ec), ec; --left) {
    if (!left)
      fail(tr("No se puede escribir ", "Can't write ") + module.string() + ": " + ec.message());
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
  if (platform::library_blocked(module))
    fail(blocked_reason());
  for (const fs::path& p : {dol, out, obj, build / "build.ninja", build / ".ninja_log", build / ".ninja_deps"})
    fs::remove_all(p, ec);  // si algo sigue abierto, se borra la próxima vez; el juego ya está listo
  // Lo que generaban las versiones 0.0.x y ya no se usa: su módulo y el disco extraído (unos 850 MB).
  fs::remove(build / "gGG4E08_recomp.so");
  fs::remove(build / "module_tables.inc");
  if (fs::is_regular_file(o.data / "game/sys/main.dol"))
    fs::remove_all(o.data / "game");
  std::ofstream(stamp, std::ios::binary) << stamp_text;
  const auto s = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - t0).count();
  return finish(o, iso, 0.99, tr("Listo en ", "Ready in ") + std::to_string(s) + " s");
}

// La copia del jugador: la que se indique o la que se preparó.
fs::path game_copy(const Options& o) {
  const std::string stamp = read_file(o.data / "build" / "prepared.txt");
  fs::path iso = o.game;
  if (const size_t at = stamp.find("\niso="); iso.empty() && at != std::string::npos)
    iso = stamp.substr(at + 5, stamp.find('\n', at + 5) - at - 5);
  if (!fs::is_regular_file(iso))
    fail(tr("No se encuentra tu copia del juego: ", "Your copy of the game was not found: ") + iso.string());
  return fs::absolute(iso);
}

int textures_only(const Options& o) {
  if (const std::string why = make_textures(o, game_copy(o), 0.0); !why.empty())
    fail(why);
  progress(1.0, tr("Texturas HD listas", "HD textures ready"));
  return 0;
}

int play(const Options& o) {
  const fs::path build = o.data / "build", module = build / kModule;
  const std::string stamp = read_file(build / "prepared.txt");
  if (stamp.empty() || !fs::is_regular_file(module))
    fail(tr("El juego no está preparado. Ejecuta antes:", "The game is not prepared. Run this first:") +
         " gatcha-force --prepare --game=<iso> --data " + o.data.string());
  const fs::path iso = game_copy(o);

  // La caché de shaders del controlador, dentro de la carpeta de datos como todo lo demás.
  fs::create_directories(o.data / "cache");
  platform::set_default_env("MESA_SHADER_CACHE_DIR", (o.data / "cache").string());
  std::vector<std::string> args = {program("bin/gatcha-runtime"), "--iso", iso.string(), "--modulo",
                                   module.string(), "--datos", o.data.string(), "--espera-activa", "auto"};
  if (const char* mode = std::getenv("RECOMPLAUNCHER_MODE"); mode && std::strcmp(mode, "bigpicture") == 0)
    args.push_back("--pantalla-completa-auto");
  args.insert(args.end(), o.rest.begin(), o.rest.end());
  const auto blocked = [] {  // al jugar, siempre en una ventana
    if (!platform::silent())
      platform::show_message(blocked_reason());
    fail(blocked_reason());
  };
  if (platform::library_blocked(module))
    blocked();
  std::string error;
  const int code = platform::hand_over(args, error);
  if (code == platform::kBlocked)
    blocked();
  if (!error.empty())
    fail(tr("No se pudo arrancar ", "Could not start ") + args[0] + ": " + error);
  return code;
}

}  // namespace

int main(int argc, char** argv) try {
  platform::start();
  g_home = platform::program_folder();
  if (argc == 2 && std::strcmp(argv[1], "--version") == 0) {
    std::printf("Gatcha Force %s, commit %s\n", GATCHA_VERSION, GATCHA_COMMIT);
    return 0;
  }
  const Options o = parse(argc, argv);
  return o.prepare ? prepare(o) : o.textures ? textures_only(o) : play(o);
} catch (const std::exception& e) {
  std::fprintf(stderr, "gatcha-force: %s\n", e.what());
  return 1;
}
