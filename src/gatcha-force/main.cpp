// SPDX-License-Identifier: GPL-3.0-or-later
// gatcha-force: programa único de la release.
//
//   gatcha-force --prepare --game=<iso> --data <dir>   prepara el juego en <dir>
//   gatcha-force [--data <dir>] [args de moderngekko-run...]   arranca el juego
//   gatcha-force --input-test [--data <dir>]           prueba de mandos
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
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <optional>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "pad.hpp"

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
  std::string version;
  Run({cc, "--version"}, [&](const std::string& l) {
    if (version.empty())
      version = l;
  });
  id += "|" + version;
  return Hex(Fnv1a(id));
}

// Port de lib/ModernGekko/vendor/dolphin/module-template/gen_module_tables.py.
// La salida tiene que ser idéntica byte a byte a la del script (se comprueba
// con `gatcha-force --gen-module-tables`, ver docs/ANALISIS.md).
bool GenerateModuleTables(const fs::path& generated_h, const fs::path& smc_txt,
                          const fs::path& dol_path, const fs::path& out_path, std::string* error)
{
  using Range = std::pair<uint32_t, uint32_t>;
  const std::string header = ReadFile(generated_h);
  auto hex = [](const std::string& s) { return static_cast<uint32_t>(std::stoul(s, nullptr, 16)); };

  std::set<Range> code_set;
  {
    static const std::regex guard(R"(address >= (0x[0-9A-Fa-f]+)u && address < (0x[0-9A-Fa-f]+)u)");
    for (std::sregex_iterator it(header.begin(), header.end(), guard), end; it != end; ++it)
      code_set.insert({hex((*it)[1]), hex((*it)[2])});
    static const std::regex table(R"(u32\s+offset\s*=\s*address\s*-\s*(0x[0-9A-Fa-f]+)u\s*;\s*)"
                                  R"(if\s*\(\s*offset\s*<\s*(0x[0-9A-Fa-f]+)u)");
    for (std::sregex_iterator it(header.begin(), header.end(), table), end; it != end; ++it)
    {
      const uint32_t start = hex((*it)[1]);
      code_set.insert({start, start + hex((*it)[2])});
    }
  }
  if (code_set.empty())
  {
    *error = "no coverage ranges found in " + generated_h.string();
    return false;
  }
  const std::vector<Range> code_ranges(code_set.begin(), code_set.end());

  std::vector<uint32_t> funcs;
  {
    static const std::regex decl(R"(void func_([0-9A-Fa-f]{8})\(CPUState\* ctx\);)");
    for (std::sregex_iterator it(header.begin(), header.end(), decl), end; it != end; ++it)
      funcs.push_back(hex((*it)[1]));
    std::sort(funcs.begin(), funcs.end());
  }
  if (funcs.empty())
  {
    *error = "no func_ declarations found in " + generated_h.string();
    return false;
  }
  std::vector<Range> chunk_ranges;
  for (size_t i = 0; i < funcs.size(); ++i)
  {
    const uint32_t addr = funcs[i];
    const auto containing = std::find_if(code_ranges.begin(), code_ranges.end(), [&](const Range& r) {
      return r.first <= addr && addr < r.second;
    });
    if (containing == code_ranges.end())
    {
      char buf[64];
      std::snprintf(buf, sizeof buf, "func_%08X outside all code ranges", addr);
      *error = buf;
      return false;
    }
    uint32_t end = containing->second;
    if (i + 1 < funcs.size() && containing->first <= funcs[i + 1] && funcs[i + 1] < containing->second)
      end = funcs[i + 1];
    chunk_ranges.push_back({addr, end});
  }

  std::vector<Range> smc_ranges;
  {
    static const std::regex line_re(R"((0x[0-9A-Fa-f]+)-(0x[0-9A-Fa-f]+))");
    std::istringstream in(ReadFile(smc_txt));
    std::string line;
    while (std::getline(in, line))
    {
      const auto b = line.find_first_not_of(" \t\r\n\f\v");
      if (b == std::string::npos)
        continue;
      line = line.substr(b);
      std::smatch m;
      if (std::regex_search(line, m, line_re, std::regex_constants::match_continuous))
        smc_ranges.push_back({hex(m[1]), hex(m[2]) + 4});
    }
    std::sort(smc_ranges.begin(), smc_ranges.end());
  }

  const std::string dol = ReadFile(dol_path);
  auto be32 = [&](size_t off) -> uint32_t {
    if (off + 4 > dol.size())
      return 0;
    const auto* p = reinterpret_cast<const unsigned char*>(dol.data() + off);
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
  };
  struct Section { uint32_t address, size, file_off; };
  std::vector<Section> sections;
  for (int i = 0; i < 18; ++i)
  {
    const uint32_t file_off = be32(0x00 + i * 4), address = be32(0x48 + i * 4), size = be32(0x90 + i * 4);
    if (file_off && address && size)
      sections.push_back({address, size, file_off});
  }

  std::string out;
  char buf[96];
  auto line = [&](const char* fmt, auto... args) {
    std::snprintf(buf, sizeof buf, fmt, args...);
    out += buf;
  };
  out += "// Generated by gen_module_tables.py \xE2\x80\x94 do not edit.\n";
  out += "static const StaticRecompRange s_code_ranges[] = {\n";
  for (const auto& [a, b] : code_ranges)
    line("    {0x%08Xu, 0x%08Xu},\n", a, b);
  out += "};\n";
  line("#define MODULE_CODE_RANGE_COUNT %zuu\n", code_ranges.size());
  out += "static const StaticRecompRange s_smc_ranges[] = {\n";
  if (smc_ranges.empty())
    out += "    {0u, 0u}, /* C and MSVC do not support zero-sized arrays. */\n";
  for (const auto& [a, b] : smc_ranges)
    line("    {0x%08Xu, 0x%08Xu},\n", a, b);
  out += "};\n";
  line("#define MODULE_SMC_RANGE_COUNT %zuu\n", smc_ranges.size());
  out += "static const StaticRecompRange s_chunk_ranges[] = {\n";
  for (const auto& [a, b] : chunk_ranges)
    line("    {0x%08Xu, 0x%08Xu},\n", a, b);
  out += "};\n";
  line("#define MODULE_CHUNK_RANGE_COUNT %zuu\n", chunk_ranges.size());
  out += "static const u64 s_chunk_hashes[] = {\n";
  for (const auto& [a, b] : chunk_ranges)
  {
    const Section* s = nullptr;
    for (const auto& sec : sections)
      if (sec.address <= a && b <= sec.address + sec.size)
      {
        s = &sec;
        break;
      }
    if (!s)
    {
      std::snprintf(buf, sizeof buf, "range [0x%08X,0x%08X) not inside one DOL section", a, b);
      *error = buf;
      return false;
    }
    const size_t lo = s->file_off + (a - s->address);
    line("    0x%016llXu,\n",
         static_cast<unsigned long long>(Fnv1a(dol.substr(lo, b - a))));
  }
  out += "};\n";

  std::ofstream f(out_path, std::ios::binary);
  f << out;
  if (!f)
  {
    *error = "could not write " + out_path.string();
    return false;
  }
  std::printf("module_tables.inc: %zu code ranges, %zu smc ranges, %zu chunk ranges (hashed)\n",
              code_ranges.size(), smc_ranges.size(), chunk_ranges.size());
  return true;
}

// Tres contextos distintos al escribir build.ninja:
//  - ShellQuote: un argumento para /bin/sh (ninja ejecuta `command` con sh -c).
//    Comillas simples, y cada ' interior como '\''.
//  - NinjaVar: el valor de una variable de ninja que acaba en un `command`.
//    Solo hay que escapar $ como $$; espacios y : son literales ahí.
//  - NinjaPath: una ruta en una línea `build`. $ como $$, espacio como "$ " y
//    : como "$:".
// $in y $out no se tocan: ninja los cita para el shell él solo.
std::string ShellQuote(const std::string& s)
{
  const bool safe = !s.empty() && s.find_first_not_of(
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-+=/.,@%") == std::string::npos;
  if (safe)
    return s;
  std::string out = "'";
  for (char c : s)
  {
    if (c == '\'')
      out += "'\\''";
    else
      out.push_back(c);
  }
  return out + "'";
}

std::string NinjaVar(const std::string& s)
{
  std::string out;
  for (char c : s)
  {
    if (c == '\n')
      Fail("Ruta con salto de línea: no se puede usar.");
    if (c == '$')
      out.push_back('$');
    out.push_back(c);
  }
  return out;
}

std::string NinjaPath(const std::string& s)
{
  std::string out;
  for (char c : s)
  {
    if (c == '\n')
      Fail("Ruta con salto de línea: no se puede usar.");
    if (c == '$' || c == ' ' || c == ':')
      out.push_back('$');
    out.push_back(c);
  }
  return out;
}

// Un argumento de compilador dentro del valor de una variable de ninja.
std::string Arg(const std::string& a)
{
  return " " + NinjaVar(ShellQuote(a));
}

struct Options
{
  bool prepare = false;
  bool input_test = false;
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
    else if (a == "--input-test")
      o.input_test = true;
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
  if (ext != ".iso")
    WrongInput("game", "De momento solo se acepta una imagen .iso. Si tu copia es RVZ o GCZ, "
                       "conviértela a ISO con Dolphin (clic derecho > Convertir archivo > ISO).");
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
  // Compilador: el clang de la release (toolchain/bin), GATCHA_CC, o el cc del sistema.
  std::string cc = Tool("clang", "GATCHA_CC");
  if (cc == "clang")
    cc = "cc";
  const fs::path sysroot = g_exe_dir / "toolchain/sysroot";
  const char* lto_env = std::getenv("GATCHA_LTO");
  const bool lto = lto_env && std::string(lto_env) == "1";
  // Opciones extra del compilador para pruebas de rendimiento (p. ej. "-O3 -march=native").
  // Van detrás de -O2, así que lo sustituyen; con ThinLTO también se pasan al enlazar.
  const char* extra_env = std::getenv("GATCHA_EXTRA_CFLAGS");
  const std::string extra = extra_env ? extra_env : "";
  // Hito 0 (docs/RUNTIME-NATIVO.md, sección 16). Activadas por defecto; las variables
  // sirven para medir sin ellas:
  // - GATCHA_DIRECT_CALLS=0: sin llamadas directas entre chunks (dolrecomp --c-direct-calls).
  // - GATCHA_MEM_JOURNAL=1: con el diario de escrituras en cada store (lo necesita el
  //   verificador lockstep de ModernGekko).
  const char* direct_env = std::getenv("GATCHA_DIRECT_CALLS");
  const bool direct_calls = !(direct_env && std::string(direct_env) == "0");
  // - GATCHA_SMC_WATCH=1: build de depuración que avisa en stderr de cualquier store sobre
  //   el código del DOL (src/module/smc_watch.c). Lleva el diario de escrituras.
  const char* smc_env = std::getenv("GATCHA_SMC_WATCH");
  const bool smc_watch = smc_env && std::string(smc_env) == "1";
  const char* journal_env = std::getenv("GATCHA_MEM_JOURNAL");
  const bool mem_journal = smc_watch || (journal_env && std::string(journal_env) == "1");
  const std::string stamp_text = "copy=" + CopyIdentity(o.game) + "\ntools=" + ToolsIdentity(cc) +
                                 "\nlto=" + (lto ? "1" : "0") +
                                 (extra.empty() ? "" : "\nextra=" + extra) +
                                 "\ndirect_calls=" + (direct_calls ? "1" : "0") +
                                 "\nmem_journal=" + (mem_journal ? "1" : "0") +
                                 (smc_watch ? "\nsmc_watch=1" : "") + "\n";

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
  std::vector<std::string> recomp = {Tool("dolrecomp"), "-j" + std::to_string(jobs), "--backend=c",
                                     "--cpu", "gekko", "--gamecube"};
  if (direct_calls)
    recomp.push_back("--c-direct-calls");
  recomp.push_back((game_dir / "sys/main.dol").string());
  recomp.push_back(out.string());
  RunOrFail(recomp, "DolRecomp");
  const fs::path gen = out / "generated";
  if (!fs::is_regular_file(gen / "generated.h"))
    Fail("DolRecomp no ha generado generated.h.");
  fs::copy_file(game_dir / "sys/main.dol", gen / "main.dol", fs::copy_options::overwrite_existing);
  if (!fs::exists(gen / "generated_smc.txt"))
    std::ofstream{gen / "generated_smc.txt"};

  // 3. Tablas del módulo (script de la plantilla de ModernGekko).
  Progress(0.30, "Generando las tablas del módulo");
  const fs::path mod_src = Resource("module");
  if (std::string err; !GenerateModuleTables(gen / "generated.h", gen / "generated_smc.txt",
                                              gen / "main.dol", build / "module_tables.inc", &err))
    Fail("La generación de tablas ha fallado: " + err);

  // 4. build.ninja equivalente a vendor/dolphin/module-template/CMakeLists.txt.
  Progress(0.32, "Preparando la compilación");
  std::vector<fs::path> sources = {mod_src / "module_export.c"};
  if (smc_watch)
  {
    // Secciones de código de main.dol (cabecera DOL: 7 de texto; offsets en 0x00,
    // direcciones en 0x48 y tamaños en 0x90, big-endian).
    const std::string dol = ReadFile(game_dir / "sys/main.dol");
    if (dol.size() < 0x100)
      Fail("main.dol no tiene cabecera DOL.");
    auto be32 = [&](size_t at) {
      const auto* b = reinterpret_cast<const unsigned char*>(dol.data() + at);
      return (uint32_t(b[0]) << 24) | (uint32_t(b[1]) << 16) | (uint32_t(b[2]) << 8) | b[3];
    };
    std::ofstream inc(build / "smc_ranges.inc");
    for (int i = 0; i < 7; ++i)
    {
      const uint32_t addr = be32(0x48 + 4 * i), size = be32(0x90 + 4 * i);
      if (size == 0 || addr < 0x80000000u)
        continue;
      char line[64];
      std::snprintf(line, sizeof line, "{0x%08Xu, 0x%08Xu},\n", addr - 0x80000000u,
                    addr - 0x80000000u + size);
      inc << line;
    }
    sources.push_back(mod_src / "smc_watch.c");
  }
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

  // Con clang: cabeceras de glibc del sysroot de la release y enlace sin libc
  // (-nostdlib): los símbolos de libc y libm los resuelve moderngekko-run al
  // cargar el módulo, que ya las tiene cargadas.
  std::string clang_flags;
  if (is_clang && fs::is_directory(sysroot))
    clang_flags += Arg("--sysroot=" + sysroot.string());
  std::string lto_flag = (is_clang && lto) ? " -flto=thin" : "";
  std::string extra_flags;
  {
    std::istringstream words(extra);
    for (std::string w; words >> w;)
      extra_flags += Arg(w);
  }
  if (is_clang && lto)
    lto_flag += extra_flags;  // ThinLTO genera el código al enlazar
  std::ofstream ninja(build / "build.ninja");
  ninja << "# Generado por gatcha-force --prepare\n"
        << "cc =" << Arg(cc) << "\n"
        << "cflags = -O2 -std=gnu11 -fPIC -fvisibility=hidden -ffp-contract=off -fno-fast-math"
        << clang_flags << lto_flag << (is_clang && lto ? "" : extra_flags) << " -DNDEBUG"
        << (mem_journal ? "" : " -DDOLRECOMP_NO_MEM_WRITE_JOURNAL")
        << Arg(std::string("-DMODULE_GAME_ID=\"") + kDiscId + "\"")
        << Arg("-DDOLRECOMP_CPU_HEADER=\"core/cpu.h\"") << (v3 ? " -DDOLRECOMP_MODULE_HAVE_X86_64_V3=1" : "")
        << Arg("-I" + gen.string()) << Arg("-I" + (mod_src / "GXRuntime/include").string())
        << Arg("-I" + (mod_src / "abi").string()) << Arg("-I" + build.string()) << "\n"
        << "ldflags = -shared" << Arg("-Wl,--version-script=" + (mod_src / "module.exports").string())
        << " -Wl,-soname," << kModuleName
        << (is_clang ? " -fuse-ld=lld -nostdlib" + clang_flags + lto_flag : std::string()) << "\n"
        << "libs = " << (is_clang ? "" : "-lm") << "\n"
        << "rule cc\n  command = $cc $cflags -MD -MF $out.d -c $in -o $out\n"
        << "  depfile = $out.d\n  deps = gcc\n  description = CC $out\n"
        << "rule link\n  command = $cc $ldflags -o $out @$out.rsp $libs\n"
        << "  rspfile = $out.rsp\n  rspfile_content = $in\n  description = LINK $out\n";
  std::string objs;
  for (size_t i = 0; i < sources.size(); ++i)
  {
    const std::string obj = "obj/" + std::to_string(i) + "_" + sources[i].stem().string() + ".o";
    ninja << "build " << NinjaPath(obj) << ": cc " << NinjaPath(sources[i].string())
          << " | module_tables.inc\n";
    objs += " " + NinjaPath(obj);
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
  // Todo lo que escribe el juego va a {data}: la configuración y las partidas
  // a {data}/user (--user-dir) y la caché de shaders del driver Mesa a
  // {data}/cache, salvo que el jugador ya haya puesto la variable.
  // Mesa añade por su cuenta el subdirectorio mesa_shader_cache.
  const fs::path mesa_cache = data / "cache";
  fs::create_directories(mesa_cache);
  setenv("MESA_SHADER_CACHE_DIR", mesa_cache.c_str(), 0);

  // Mandos y modo de ventana. Lo que se decide aquí va a stderr y a
  // {data}/logs/gatcha-force.log (se reescribe en cada arranque).
  fs::create_directories(data / "logs");
  std::ofstream log_file(data / "logs/gatcha-force.log", std::ios::trunc);
  gatcha::PrepareControllers(data / "user", [&](const std::string& line) {
    std::fprintf(stderr, "gatcha-force: %s\n", line.c_str());
    log_file << line << '\n';
  });
  log_file.close();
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
  if (argc == 6 && std::string(argv[1]) == "--gen-module-tables")
  {
    std::string err;
    if (!GenerateModuleTables(argv[2], argv[3], argv[4], argv[5], &err))
      Fail("error: " + err);
    return 0;
  }
  const Options o = ParseArgs(argc, argv);
  if (o.input_test)
    return gatcha::InputTest(o.data.empty() ? fs::path() : fs::absolute(o.data) / "user");
  return o.prepare ? Prepare(o) : Play(o);
}
