// gatcha-force: programa único de la release.
//
//   gatcha-force --prepare --game=<iso> --data <dir>   prepara el juego en <dir>
//   gatcha-force [--data <dir>] [args de moderngekko-run...]   arranca el juego
//
// prepare extrae el disco del jugador, recompila main.dol con DolRecomp y
// compila el módulo nativo, todo en <dir>. Imprime "progress <0-1> <texto>"
// para RecompLauncher. La release solo lleva herramientas: nada derivado del
// DOL ni datos del juego.
//
// Prototipo: busca las herramientas junto al ejecutable (layout de `make dist`)
// y, si no están, en el PATH.

#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr const char* kDiscId = "GG4E08";
constexpr const char* kModuleName = "gGG4E08_recomp.so";
// Súbelo cuando cambie lo que produce prepare (flags, layout, herramientas).
constexpr const char* kBuildVersion = "gatcha-force-prepare-1";

fs::path g_exe_dir;

void Progress(double value, const std::string& text)
{
  std::printf("progress %.3f %s\n", value, text.c_str());
  std::fflush(stdout);
}

[[noreturn]] void Fail(const std::string& reason)
{
  std::fflush(stdout);
  std::fprintf(stderr, "%s\n", reason.c_str());
  std::exit(1);
}

[[noreturn]] void WrongInput(const std::string& id, const std::string& reason)
{
  std::printf("wrong-input %s %s\n", id.c_str(), reason.c_str());
  std::fflush(stdout);
  std::exit(1);
}

// Ejecuta argv y pasa cada línea de stdout+stderr a on_line. Devuelve el código de salida.
int Run(const std::vector<std::string>& argv, const std::function<void(const std::string&)>& on_line,
        const fs::path& cwd = {})
{
  int fds[2];
  if (pipe(fds) != 0)
    return -1;
  const pid_t pid = fork();
  if (pid < 0)
    return -1;
  if (pid == 0)
  {
    dup2(fds[1], STDOUT_FILENO);
    dup2(fds[1], STDERR_FILENO);
    close(fds[0]);
    close(fds[1]);
    if (!cwd.empty() && chdir(cwd.c_str()) != 0)
      _exit(127);
    std::vector<char*> args;
    for (const auto& a : argv)
      args.push_back(const_cast<char*>(a.c_str()));
    args.push_back(nullptr);
    execvp(args[0], args.data());
    std::fprintf(stderr, "no se pudo ejecutar %s: %s\n", args[0], std::strerror(errno));
    _exit(127);
  }
  close(fds[1]);
  FILE* in = fdopen(fds[0], "r");
  std::string line;
  int c;
  while ((c = std::fgetc(in)) != EOF)
  {
    if (c == '\n' || c == '\r')
    {
      if (!line.empty())
        on_line(line);
      line.clear();
    }
    else
      line.push_back(static_cast<char>(c));
  }
  if (!line.empty())
    on_line(line);
  std::fclose(in);
  int status = 0;
  waitpid(pid, &status, 0);
  return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
}

// Guarda las últimas líneas de un comando para enseñarlas si falla.
struct Tail
{
  std::vector<std::string> lines;
  void operator()(const std::string& l)
  {
    lines.push_back(l);
    if (lines.size() > 15)
      lines.erase(lines.begin());
  }
  void Dump() const
  {
    for (const auto& l : lines)
      std::fprintf(stderr, "  %s\n", l.c_str());
  }
};

void RunOrFail(const std::vector<std::string>& argv, const std::string& what)
{
  Tail tail;
  const int code = Run(argv, std::ref(tail));
  if (code != 0)
  {
    tail.Dump();
    Fail(what + " ha fallado (código " + std::to_string(code) + ").");
  }
}

// Herramienta: primero en la release (toolchain/bin o bin), después en el PATH.
std::string Tool(const std::string& name, const char* env_override = nullptr)
{
  if (env_override)
    if (const char* v = std::getenv(env_override); v && *v)
      return v;
  for (const char* dir : {"toolchain/bin", "bin"})
  {
    const fs::path p = g_exe_dir / dir / name;
    if (fs::is_regular_file(p))
      return p.string();
  }
  return name;
}

fs::path Resource(const std::string& rel)
{
  const fs::path p = g_exe_dir / rel;
  if (!fs::exists(p))
    Fail("Falta " + p.string() + " en la instalación. Reinstala el juego.");
  return p;
}

std::string ReadFile(const fs::path& p)
{
  std::ifstream f(p, std::ios::binary);
  std::ostringstream s;
  s << f.rdbuf();
  return s.str();
}

uint64_t Fnv1a(const std::string& data, uint64_t h = 0xCBF29CE484222325ull)
{
  for (unsigned char b : data)
    h = (h ^ b) * 0x100000001B3ull;
  return h;
}

std::string Hex(uint64_t v)
{
  char buf[17];
  std::snprintf(buf, sizeof buf, "%016llx", static_cast<unsigned long long>(v));
  return buf;
}

// Identidad de la copia del jugador: tamaño + cabecera del disco (ID, nombre, FST).
std::string CopyIdentity(const fs::path& iso)
{
  std::ifstream f(iso, std::ios::binary);
  std::string head(0x440, '\0');
  f.read(head.data(), static_cast<std::streamsize>(head.size()));
  return std::to_string(fs::file_size(iso)) + "-" + Hex(Fnv1a(head));
}

// Identidad de las herramientas: si cambia, hay que compilar otra vez.
std::string ToolsIdentity(const std::string& cc)
{
  std::string id = kBuildVersion;
  id += "|" + Hex(Fnv1a(ReadFile(Tool("dolrecomp"))));
  id += "|" + Hex(Fnv1a(ReadFile(g_exe_dir / "module/gen_module_tables.py")));
  std::string version;
  Run({cc, "--version"}, [&](const std::string& l) {
    if (version.empty())
      version = l;
  });
  id += "|" + version;
  return Hex(Fnv1a(id));
}

std::string Quote(const std::string& s)
{
  // Escapado para build.ninja: $ , espacio y : se escapan con $.
  std::string out;
  for (char c : s)
  {
    if (c == '$' || c == ' ' || c == ':')
      out.push_back('$');
    out.push_back(c);
  }
  return out;
}

struct Options
{
  bool prepare = false;
  fs::path game;
  fs::path data;
  std::vector<std::string> passthrough;
};

Options ParseArgs(int argc, char** argv)
{
  Options o;
  for (int i = 1; i < argc; ++i)
  {
    const std::string a = argv[i];
    auto value = [&](const std::string& flag) -> std::optional<std::string> {
      if (a == flag && i + 1 < argc)
        return std::string(argv[++i]);
      if (a.rfind(flag + "=", 0) == 0)
        return a.substr(flag.size() + 1);
      return std::nullopt;
    };
    if (a == "--prepare")
      o.prepare = true;
    else if (auto v = value("--game"))
      o.game = *v;
    else if (auto v = value("--data"))
      o.data = *v;
    else
      o.passthrough.push_back(a);
  }
  if (o.data.empty())
    if (const char* d = std::getenv("RECOMPLAUNCHER_DATA"); d && *d)
      o.data = d;
  return o;
}

int Prepare(const Options& o)
{
  const auto t0 = std::chrono::steady_clock::now();
  if (o.data.empty())
    Fail("Falta --data <carpeta>.");
  if (o.game.empty())
    WrongInput("game", "No se ha indicado la copia del juego.");

  Progress(0.0, "Comprobando tu copia");
  if (!fs::is_regular_file(o.game))
    WrongInput("game", "No se encuentra el fichero: " + o.game.string());
  std::string ext = o.game.extension().string();
  std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
  if (ext == ".rvz" || ext == ".gcz")
    WrongInput("game", "Los formatos RVZ y GCZ todavía no se aceptan. Conviértelo a ISO con Dolphin "
                       "(clic derecho > Convertir archivo > ISO) y elige el .iso.");
  {
    std::ifstream f(o.game, std::ios::binary);
    char id[7] = {};
    f.read(id, 6);
    if (std::string(id) != kDiscId)
      WrongInput("game", std::string("Este disco es ") + (id[0] ? id : "desconocido") +
                             "; hace falta Gotcha Force USA (GG4E08).");
  }

  const fs::path data = fs::absolute(o.data);
  const fs::path game_dir = data / "game";
  const fs::path build = data / "build";
  const fs::path stamp = build / "prepared.txt";
  const fs::path module = build / kModuleName;
  const std::string cc = Tool("cc", "GATCHA_CC");
  const std::string stamp_text =
      "copy=" + CopyIdentity(o.game) + "\ntools=" + ToolsIdentity(cc) + "\n";

  if (fs::is_regular_file(stamp) && fs::is_regular_file(module) &&
      fs::is_regular_file(game_dir / "sys/main.dol") && ReadFile(stamp) == stamp_text)
  {
    Progress(1.0, "Already built");
    return 0;
  }

  // Lo que quede de una build anterior no cuenta como terminado.
  fs::remove(stamp);
  fs::create_directories(build);

  // 1. Extraer el disco.
  Progress(0.02, "Extrayendo el disco");
  const fs::path game_tmp = data / "game.tmp";
  fs::remove_all(game_tmp);
  RunOrFail({Tool("dolrecomp"), "extract", o.game.string(), game_tmp.string()},
            "La extracción del disco");
  if (!fs::is_regular_file(game_tmp / "sys/main.dol"))
    Fail("La extracción no ha dejado sys/main.dol.");
  fs::remove_all(game_dir);
  fs::rename(game_tmp, game_dir);

  // 2. Recompilar main.dol a C.
  Progress(0.20, "Traduciendo el código del juego a C");
  const fs::path out = build / "dolrecomp-output";
  fs::remove_all(out);
  const unsigned jobs = std::max(1u, std::thread::hardware_concurrency());
  RunOrFail({Tool("dolrecomp"), "-j" + std::to_string(jobs), "--backend=c", "--cpu", "gekko",
             "--gamecube", (game_dir / "sys/main.dol").string(), out.string()},
            "DolRecomp");
  const fs::path gen = out / "generated";
  if (!fs::is_regular_file(gen / "generated.h"))
    Fail("DolRecomp no ha generado generated.h.");
  fs::copy_file(game_dir / "sys/main.dol", gen / "main.dol", fs::copy_options::overwrite_existing);
  if (!fs::exists(gen / "generated_smc.txt"))
    std::ofstream{gen / "generated_smc.txt"};

  // 3. Tablas del módulo (script de la plantilla de ModernGekko).
  Progress(0.30, "Generando las tablas del módulo");
  const fs::path mod_src = Resource("module");
  RunOrFail({Tool("python3", "GATCHA_PYTHON"), (mod_src / "gen_module_tables.py").string(),
             (gen / "generated.h").string(), (gen / "generated_smc.txt").string(),
             (gen / "main.dol").string(), (build / "module_tables.inc").string()},
            "La generación de tablas");

  // 4. build.ninja equivalente a vendor/dolphin/module-template/CMakeLists.txt.
  Progress(0.32, "Preparando la compilación");
  std::vector<fs::path> sources = {mod_src / "module_export.c"};
  for (const char* s : {"cpu.c", "cpu_exception.c", "cpu_interpreter.c", "cpu_interpreter_table.c",
                        "cpu_interpreter_float.c", "cpu_interpreter_integer.c"})
    sources.push_back(mod_src / "GXRuntime/src/core" / s);
  std::vector<fs::path> chunks;
  for (const auto& e : fs::directory_iterator(gen / "chunks"))
    if (e.path().extension() == ".c")
      chunks.push_back(e.path());
  std::sort(chunks.begin(), chunks.end());
  if (chunks.empty())
    Fail("DolRecomp no ha generado chunks.");
  sources.insert(sources.end(), chunks.begin(), chunks.end());

  const bool is_clang = [&] {
    bool clang = false;
    Run({cc, "--version"}, [&](const std::string& l) {
      if (l.find("clang") != std::string::npos)
        clang = true;
    });
    return clang;
  }();
  const bool v3 = ReadFile(gen / "generated.h").find("dolrecomp_call__x86_64_v3") != std::string::npos;

  std::ofstream ninja(build / "build.ninja");
  ninja << "# Generado por gatcha-force --prepare\n"
        << "cc = " << Quote(cc) << "\n"
        << "cflags = -O2 -std=gnu11 -fPIC -fvisibility=hidden -ffp-contract=off -fno-fast-math"
        << (is_clang ? " -flto=thin" : "") << " -DNDEBUG"
        << " -DMODULE_GAME_ID=\\\"" << kDiscId << "\\\""
        << " -DDOLRECOMP_CPU_HEADER=\\\"core/cpu.h\\\"" << (v3 ? " -DDOLRECOMP_MODULE_HAVE_X86_64_V3=1" : "")
        << " -I" << Quote(gen.string()) << " -I" << Quote((mod_src / "GXRuntime/include").string())
        << " -I" << Quote((mod_src / "abi").string()) << " -I" << Quote(build.string()) << "\n"
        << "ldflags = -shared -Wl,--version-script=" << Quote((mod_src / "module.exports").string())
        << " -Wl,-soname," << kModuleName << (is_clang ? " -flto=thin -fuse-ld=lld" : "") << "\n"
        << "rule cc\n  command = $cc $cflags -MD -MF $out.d -c $in -o $out\n"
        << "  depfile = $out.d\n  deps = gcc\n  description = CC $out\n"
        << "rule link\n  command = $cc $ldflags -o $out @$out.rsp -lm\n"
        << "  rspfile = $out.rsp\n  rspfile_content = $in\n  description = LINK $out\n";
  std::string objs;
  for (size_t i = 0; i < sources.size(); ++i)
  {
    const std::string obj = "obj/" + std::to_string(i) + "_" + sources[i].stem().string() + ".o";
    ninja << "build " << Quote(obj) << ": cc " << Quote(sources[i].string()) << " | module_tables.inc\n";
    objs += " " + Quote(obj);
  }
  ninja << "build " << kModuleName << ".tmp: link" << objs << "\n";
  ninja.close();

  // 5. Compilar.
  Progress(0.35, "Compilando el módulo");
  Tail tail;
  double last = 0;
  const int code = Run({Tool("ninja", "GATCHA_NINJA"), "-j", std::to_string(jobs)},
                       [&](const std::string& l) {
                         tail(l);
                         unsigned n = 0, m = 0;
                         if (std::sscanf(l.c_str(), "[%u/%u]", &n, &m) == 2 && m)
                         {
                           const double p = 0.35 + 0.63 * n / m;
                           if (p - last >= 0.01 || n == m)
                           {
                             last = p;
                             Progress(p, "Compilando el módulo (" + std::to_string(n) + "/" +
                                             std::to_string(m) + ")");
                           }
                         }
                       },
                       build);
  if (code != 0)
  {
    tail.Dump();
    Fail("La compilación del módulo ha fallado (código " + std::to_string(code) + ").");
  }
  fs::rename(build / (std::string(kModuleName) + ".tmp"), module);

  // El C generado y los objetos ya no hacen falta para jugar.
  fs::remove_all(out);
  fs::remove_all(build / "obj");

  std::ofstream(stamp) << stamp_text;
  const auto secs =
      std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - t0).count();
  Progress(1.0, "Listo en " + std::to_string(secs) + " s");
  return 0;
}

int Play(const Options& o)
{
  if (o.data.empty())
    Fail("Falta --data <carpeta> (o RECOMPLAUNCHER_DATA).");
  const fs::path data = fs::absolute(o.data);
  const fs::path module = data / "build" / kModuleName;
  if (!fs::is_regular_file(data / "build/prepared.txt") || !fs::is_regular_file(module))
    Fail("El juego no está preparado. Ejecuta antes: gatcha-force --prepare --game=<iso> --data " +
         data.string());
  std::vector<std::string> argv = {Tool("moderngekko-run"), "--game", (data / "game").string(),
                                   "--module", module.string(), "--user-dir",
                                   (data / "user").string()};
  argv.insert(argv.end(), o.passthrough.begin(), o.passthrough.end());
  std::vector<char*> c;
  for (auto& a : argv)
    c.push_back(a.data());
  c.push_back(nullptr);
  execvp(c[0], c.data());
  Fail("No se pudo arrancar " + argv[0] + ": " + std::strerror(errno));
}

}  // namespace

int main(int argc, char** argv)
{
  std::error_code ec;
  g_exe_dir = fs::read_symlink("/proc/self/exe", ec).parent_path();
  if (ec)
    g_exe_dir = fs::absolute(argv[0]).parent_path();
  const Options o = ParseArgs(argc, argv);
  return o.prepare ? Prepare(o) : Play(o);
}
