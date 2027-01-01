#include "crash.hpp"

#include "core/cpu.h"
#include "gatcha_version.hpp"

#include <algorithm>
#include <atomic>
#include <csignal>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <iterator>
#include <string>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#include <sys/stat.h>
#else
#include <dlfcn.h>
#include <execinfo.h>
#include <fcntl.h>
#include <sys/utsname.h>
#include <unistd.h>
#endif

namespace gatcha::crash {
namespace {

namespace fs = std::filesystem;

// Todo lo que hace falta al fallar está ya preparado: entonces no se puede contar con la memoria.
fs::path::value_type g_report[1024];
fs::path::value_type g_log[1024];
const CPUState* g_cpu;
char g_system[400];
std::atomic<bool> g_done{false};
bool g_ready;

#ifdef _WIN32
int open_new(const wchar_t* path) { return _wopen(path, _O_WRONLY | _O_CREAT | _O_EXCL | _O_BINARY, _S_IREAD | _S_IWRITE); }
int open_read(const wchar_t* path) { return _wopen(path, _O_RDONLY | _O_BINARY); }
#else
int open_new(const char* path) { return ::open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0644); }
int open_read(const char* path) { return ::open(path, O_RDONLY | O_CLOEXEC); }
#define _write ::write
#define _read ::read
#define _close ::close
#define _lseek ::lseek
#endif

void put(int fd, const char* p, size_t n) {
  while (n > 0) {
    const auto w = _write(fd, p, unsigned(n));
    if (w <= 0)
      return;
    p += w;
    n -= size_t(w);
  }
}

void line(int fd, const char* format, ...) {
  char text[512];
  va_list args;
  va_start(args, format);
  const int n = std::vsnprintf(text, sizeof text, format, args);
  va_end(args);
  if (n > 0)
    put(fd, text, std::min(size_t(n), sizeof text - 1));
}

void copy(int to, int from, long bytes) {
  static char buffer[4096];
  while (bytes > 0) {
    const auto n = _read(from, buffer, unsigned(std::min<long>(bytes, sizeof buffer)));
    if (n <= 0)
      return;
    put(to, buffer, size_t(n));
    bytes -= long(n);
  }
}

// Devuelve el fichero abierto, para añadir la pila; -1 si no hay dónde o ya se ha escrito uno.
int begin(const char* reason) {
  if (!g_ready || g_done.exchange(true))
    return -1;
  const std::time_t now = std::time(nullptr);
  std::tm t{};
#ifdef _WIN32
  localtime_s(&t, &now);
#else
  localtime_r(&now, &t);
#endif
  const int fd = open_new(g_report);
  if (fd < 0)
    return -1;
  char human[32];
  std::strftime(human, sizeof human, "%d-%m-%Y %H:%M:%S", &t);
  line(fd, "Gatcha Force %s, commit %s: informe de fallo\nFecha: %s\nSistema: %s\nCausa: ", GATCHA_VERSION, GATCHA_COMMIT, human, g_system);
  put(fd, reason, std::strlen(reason));
  line(fd, "\n");
  if (g_cpu)
    line(fd, "Juego: pc %08X  lr %08X  r1 %08X  msr %08X  srr0 %08X\n", g_cpu->pc, g_cpu->lr, g_cpu->gpr[1],
         g_cpu->msr, g_cpu->srr0);
  return fd;
}

void finish(int fd) {
  constexpr long kHead = 8 << 10, kTail = 48 << 10;
  if (const int log = open_read(g_log); log >= 0) {
    const long size = long(_lseek(log, 0, SEEK_END));
    _lseek(log, 0, SEEK_SET);
    if (size <= kHead + kTail) {
      line(fd, "\n== Registro de la sesión\n");
      copy(fd, log, size);
    } else {
      line(fd, "\n== Registro de la sesión: principio\n");
      copy(fd, log, kHead);
      line(fd, "\n[...]\n\n== Registro de la sesión: final\n");
      _lseek(log, size - kTail, SEEK_SET);
      copy(fd, log, kTail);
    }
    _close(log);
  }
  _close(fd);
}

#ifdef _WIN32
// «fichero.exe+0x1234», sin la carpeta. Con eso y los símbolos de la versión, tools/win/pila.py dice la función y la línea.
void place(DWORD64 address, char* out, size_t size) {
  HMODULE module = nullptr;
  wchar_t path[MAX_PATH] = {};
  if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                          reinterpret_cast<LPCWSTR>(address), &module) ||
      !GetModuleFileNameW(module, path, MAX_PATH - 1)) {
    std::snprintf(out, size, "0x%llX", address);
    return;
  }
  const wchar_t* name = path;
  for (const wchar_t* p = path; *p; ++p)
    if (*p == L'\\' || *p == L'/')
      name = p + 1;
  char text[MAX_PATH];
  size_t n = 0;
  for (; name[n] && n + 1 < sizeof text; ++n)
    text[n] = name[n] < 128 ? char(name[n]) : '?';
  text[n] = 0;
  std::snprintf(out, size, "%s+0x%llX", text, address - reinterpret_cast<DWORD64>(module));
}

// Con las tablas de desenrollado de los programas: no pide memoria ni carga nada.
void stack(int fd, CONTEXT c) {
  char text[MAX_PATH + 32];
  line(fd, "\n== Pila del programa\n");
  for (int i = 0; i < 64 && c.Rip; ++i) {
    place(c.Rip, text, sizeof text);
    line(fd, "#%02d %s\n", i, text);
    DWORD64 base = 0;
    const DWORD64 before = c.Rsp;
    if (RUNTIME_FUNCTION* f = RtlLookupFunctionEntry(c.Rip, &base, nullptr)) {
      void* data = nullptr;
      DWORD64 frame = 0;
      RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, f, &c, &data, &frame, nullptr);
    } else {  // función sin tabla: la vuelta está arriba de la pila
      SIZE_T n = 0;
      if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(c.Rsp), &c.Rip, sizeof c.Rip, &n) || n != sizeof c.Rip)
        break;
      c.Rsp += 8;
    }
    if (c.Rsp <= before)
      break;
  }
}

LONG WINAPI on_exception(EXCEPTION_POINTERS* e) {
  const EXCEPTION_RECORD& r = *e->ExceptionRecord;
  char reason[MAX_PATH + 200], where[MAX_PATH + 32];
  place(reinterpret_cast<DWORD64>(r.ExceptionAddress), where, sizeof where);
  if (r.ExceptionCode == EXCEPTION_ACCESS_VIOLATION && r.NumberParameters >= 2)
    std::snprintf(reason, sizeof reason, "acceso a memoria no válido en %s: %s 0x%llX", where,
                  r.ExceptionInformation[0] == 0   ? "leer"
                  : r.ExceptionInformation[0] == 1 ? "escribir"
                                                   : "ejecutar",
                  static_cast<unsigned long long>(r.ExceptionInformation[1]));
  else
    std::snprintf(reason, sizeof reason, "%s (excepción %08lX) en %s",
                  r.ExceptionCode == EXCEPTION_STACK_OVERFLOW         ? "pila agotada"
                  : r.ExceptionCode == EXCEPTION_ILLEGAL_INSTRUCTION  ? "instrucción no válida"
                  : r.ExceptionCode == EXCEPTION_INT_DIVIDE_BY_ZERO   ? "división entre cero"
                  : r.ExceptionCode == EXCEPTION_IN_PAGE_ERROR        ? "error al leer un fichero abierto"
                                                                      : "fallo",
                  r.ExceptionCode, where);
  if (const int fd = begin(reason); fd >= 0) {
    const CONTEXT& c = *e->ContextRecord;
    line(fd, "Procesador: rip %016llX  rsp %016llX  rbp %016llX\n  rax %016llX  rbx %016llX  rcx %016llX  rdx %016llX\n", c.Rip, c.Rsp,
         c.Rbp, c.Rax, c.Rbx, c.Rcx, c.Rdx);
    line(fd, "  rsi %016llX  rdi %016llX  r8 %016llX  r9 %016llX\n  r10 %016llX  r11 %016llX  r12 %016llX  r13 %016llX  r14 %016llX  r15 %016llX\n",
         c.Rsi, c.Rdi, c.R8, c.R9, c.R10, c.R11, c.R12, c.R13, c.R14, c.R15);
    stack(fd, c);
    finish(fd);
  }
  return EXCEPTION_CONTINUE_SEARCH;
}
void on_abort(int) {
  if (const int fd = begin("abort()"); fd >= 0) {
    CONTEXT c;
    RtlCaptureContext(&c);
    stack(fd, c);
    finish(fd);
  }
}

// La versión de verdad: GetVersionEx dice la que pone el manifiesto.
void describe_system() {
  RTL_OSVERSIONINFOW v{};
  v.dwOSVersionInfoSize = sizeof v;
  using Get = LONG(WINAPI*)(RTL_OSVERSIONINFOW*);
  if (const auto get = reinterpret_cast<Get>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"))))
    get(&v);
  DWORD patch = 0, size = sizeof patch;
  RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"UBR", RRF_RT_REG_DWORD, nullptr, &patch, &size);
  MEMORYSTATUSEX m{};
  m.dwLength = sizeof m;
  GlobalMemoryStatusEx(&m);
  std::snprintf(g_system, sizeof g_system, "Windows %s (%lu.%lu.%lu.%lu), %lu hilos, %llu MB de RAM (%llu libres al empezar)",
                v.dwBuildNumber >= 22000 ? "11" : "10", v.dwMajorVersion, v.dwMinorVersion, v.dwBuildNumber, patch,
                GetActiveProcessorCount(ALL_PROCESSOR_GROUPS), m.ullTotalPhys >> 20, m.ullAvailPhys >> 20);
}
#else
void on_signal(int number, siginfo_t* info, void*) {
  char reason[160];
  std::snprintf(reason, sizeof reason, "señal %d (%s), dirección %p", number,
                number == SIGSEGV   ? "SIGSEGV"
                : number == SIGABRT ? "SIGABRT"
                : number == SIGBUS  ? "SIGBUS"
                : number == SIGFPE  ? "SIGFPE"
                                    : "SIGILL",
                number == SIGABRT ? nullptr : info->si_addr);
  if (const int fd = begin(reason); fd >= 0) {
    line(fd, "\n== Pila del programa\n");
    void* frames[64];
    const int count = backtrace(frames, 64);
    for (int i = 0; i < count; ++i) {  // como backtrace_symbols_fd, pero sin la carpeta: puede llevar el nombre de usuario
      Dl_info info{};
      if (!dladdr(frames[i], &info) || !info.dli_fname) {
        line(fd, "%p\n", frames[i]);
        continue;
      }
      const char* slash = std::strrchr(info.dli_fname, '/');
      line(fd, "%s(+0x%zx) %s\n", slash ? slash + 1 : info.dli_fname,
           size_t(static_cast<char*>(frames[i]) - static_cast<char*>(info.dli_fbase)), info.dli_sname ? info.dli_sname : "");
    }
    finish(fd);
  }
  raise(number);  // SA_RESETHAND: ahora actúa el sistema, como si no hubiera informe
}
#endif

}  // namespace

void install(const fs::path& report, const fs::path& log, const CPUState* cpu) {
  if (report.native().size() + 1 > std::size(g_report) || log.native().size() + 1 > std::size(g_log))
    return;
  std::copy_n(report.c_str(), report.native().size() + 1, g_report);
  std::copy_n(log.c_str(), log.native().size() + 1, g_log);
  g_cpu = cpu;
#ifdef _WIN32
  describe_system();
  guard_thread();
  SetUnhandledExceptionFilter(&on_exception);
  std::signal(SIGABRT, &on_abort);
#else
  utsname u{};
  uname(&u);
  std::snprintf(g_system, sizeof g_system, "%.60s %.120s %.60s", u.sysname, u.release, u.machine);
  void* warm[4];
  backtrace(warm, 4);  // la primera vez carga libgcc_s: que no sea dentro del fallo
  guard_thread();
  struct sigaction action {};
  action.sa_sigaction = &on_signal;
  action.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESETHAND;
  for (const int s : {SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL})
    sigaction(s, &action, nullptr);
#endif
  g_ready = true;
}

void guard_thread() {
#ifdef _WIN32
  ULONG bytes = 64 << 10;
  SetThreadStackGuarantee(&bytes);
#else
  // Cada hilo tiene la suya. No se libera: los hilos que la piden duran lo que el programa.
  constexpr size_t kBytes = 64 << 10;
  const stack_t alt{.ss_sp = new char[kBytes], .ss_flags = 0, .ss_size = kBytes};
  sigaltstack(&alt, nullptr);
#endif
}

void report(const char* reason) {
  if (const int fd = begin(reason); fd >= 0)
    finish(fd);
}

}  // namespace gatcha::crash
