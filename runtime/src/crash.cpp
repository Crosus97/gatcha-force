#include "crash.hpp"

#include "core/cpu.h"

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
#include <execinfo.h>
#include <fcntl.h>
#include <sys/utsname.h>
#include <unistd.h>
#endif

#ifndef GATCHA_VERSION
#define GATCHA_VERSION "desarrollo"
#endif

namespace gatcha::crash {
namespace {

namespace fs = std::filesystem;

// Todo lo que hace falta al fallar está ya preparado: entonces no se puede contar con la memoria.
fs::path::value_type g_prefix[1024];  // <carpeta>/fallo-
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
  char date[32];
  std::strftime(date, sizeof date, "%Y%m%d-%H%M%S.txt", &t);
  size_t n = std::char_traits<fs::path::value_type>::length(g_prefix);
  for (const char* p = date;; ++p) {
    g_prefix[n++] = fs::path::value_type(*p);
    if (*p == 0)
      break;
  }
  const int fd = open_new(g_prefix);
  if (fd < 0)
    return -1;
  char human[32];
  std::strftime(human, sizeof human, "%d-%m-%Y %H:%M:%S", &t);
  line(fd, "Gatcha Force %s: informe de fallo\nFecha: %s\nSistema: %s\nCausa: ", GATCHA_VERSION, human, g_system);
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
LONG WINAPI on_exception(EXCEPTION_POINTERS* e) {
  char reason[160];
  std::snprintf(reason, sizeof reason, "excepción %08lX en %p (programa cargado en %p)", e->ExceptionRecord->ExceptionCode,
                e->ExceptionRecord->ExceptionAddress, static_cast<void*>(GetModuleHandleW(nullptr)));
  if (const int fd = begin(reason); fd >= 0)
    finish(fd);
  return EXCEPTION_CONTINUE_SEARCH;
}
void on_abort(int) {
  if (const int fd = begin("abort()"); fd >= 0)
    finish(fd);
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
    backtrace_symbols_fd(frames, backtrace(frames, 64), fd);
    finish(fd);
  }
  raise(number);  // SA_RESETHAND: ahora actúa el sistema, como si no hubiera informe
}
#endif

}  // namespace

void install(const fs::path& folder, const fs::path& log, const CPUState* cpu) {
  std::error_code ec;
  fs::create_directories(folder, ec);
  const fs::path prefix = folder / "fallo-";
  if (ec || prefix.native().size() + 40 > std::size(g_prefix) || log.native().size() + 1 > std::size(g_log))
    return;
  std::copy_n(prefix.c_str(), prefix.native().size() + 1, g_prefix);
  std::copy_n(log.c_str(), log.native().size() + 1, g_log);
  g_cpu = cpu;
#ifdef _WIN32
  std::snprintf(g_system, sizeof g_system, "Windows");
  SetUnhandledExceptionFilter(&on_exception);
  std::signal(SIGABRT, &on_abort);
#else
  utsname u{};
  uname(&u);
  std::snprintf(g_system, sizeof g_system, "%.60s %.120s %.60s", u.sysname, u.release, u.machine);
  void* warm[4];
  backtrace(warm, 4);  // la primera vez carga libgcc_s: que no sea dentro del fallo
  static char stack[64 << 10];
  const stack_t alt{.ss_sp = stack, .ss_flags = 0, .ss_size = sizeof stack};
  sigaltstack(&alt, nullptr);
  struct sigaction action {};
  action.sa_sigaction = &on_signal;
  action.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESETHAND;
  for (const int s : {SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL})
    sigaction(s, &action, nullptr);
#endif
  g_ready = true;
}

void report(const char* reason) {
  if (const int fd = begin(reason); fd >= 0)
    finish(fd);
}

}  // namespace gatcha::crash
