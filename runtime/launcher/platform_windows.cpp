// SPDX-License-Identifier: GPL-3.0-or-later
// Con el manifiesto UTF-8 (packaging/gatcha-force.manifest), los textos y las rutas son UTF-8, también en argv.
#include "platform.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <fcntl.h>
#include <io.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <utility>

namespace platform {
namespace {

std::wstring wide(const std::string& s) {
  std::wstring out(size_t(MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0)), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), out.data(), int(out.size()));
  return out;
}

std::string error_text(DWORD code, const std::string& program) {
  wchar_t text[512];
  const DWORD n = FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, code, 0, text, 512, nullptr);
  std::string out(size_t(WideCharToMultiByte(CP_UTF8, 0, text, int(n), nullptr, 0, nullptr, nullptr)), '\0');
  WideCharToMultiByte(CP_UTF8, 0, text, int(n), out.data(), int(out.size()), nullptr, nullptr);
  while (!out.empty() && (out.back() == '\n' || out.back() == '\r' || out.back() == ' '))
    out.pop_back();
  if (const size_t at = out.find("%1"); at != std::string::npos)  // algunos mensajes esperan el nombre del programa
    out.replace(at, 2, program);
  return out + " (error " + std::to_string(code) + ")";
}

bool is_block(DWORD code) { return code == ERROR_SYSTEM_INTEGRITY_POLICY_VIOLATION || code == ERROR_ACCESS_DISABLED_BY_POLICY; }

UINT g_console_cp;

// Lo que se lanza va en un trabajo que muere con este programa: si RecompLauncher cancela, no queda nada compilando.
HANDLE job() {
  static const HANDLE handle = [] {
    const HANDLE j = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
    info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(j, JobObjectExtendedLimitInformation, &info, sizeof info);
    return j;
  }();
  return handle;
}

// Lanza argv con esa salida. Si no se puede, devuelve nullptr y GetLastError() dice por qué.
HANDLE launch(const std::vector<std::string>& argv, HANDLE out, HANDLE err, const std::filesystem::path& cwd) {
  std::string line;
  for (const auto& a : argv)
    line += (line.empty() ? "" : " ") + quote(a);
  std::wstring command = wide(line);
  STARTUPINFOW si{};
  si.cb = sizeof si;
  si.dwFlags = STARTF_USESTDHANDLES;
  si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
  si.hStdOutput = out;
  si.hStdError = err;
  PROCESS_INFORMATION pi{};
  if (!CreateProcessW(wide(argv[0]).c_str(), command.data(), nullptr, nullptr, TRUE, CREATE_SUSPENDED | CREATE_NO_WINDOW, nullptr,
                      cwd.empty() ? nullptr : cwd.c_str(), &si, &pi))
    return nullptr;
  AssignProcessToJobObject(job(), pi.hProcess);
  ResumeThread(pi.hThread);
  CloseHandle(pi.hThread);
  return pi.hProcess;
}

int wait_for(HANDLE process) {
  DWORD code = 1;
  WaitForSingleObject(process, INFINITE);
  GetExitCodeProcess(process, &code);
  CloseHandle(process);
  return int(code);
}

}  // namespace

void start() {
  // No abre consola. Si lo lanzan desde una y nadie recoge la salida, escribe en ella.
  if (_fileno(stdout) < 0 && _fileno(stderr) < 0 && AttachConsole(ATTACH_PARENT_PROCESS)) {
    (void)_wfreopen(L"CONOUT$", L"w", stdout);
    (void)_wfreopen(L"CONOUT$", L"w", stderr);
    for (const auto& [fd, handle] : {std::pair{_fileno(stdout), STD_OUTPUT_HANDLE}, std::pair{_fileno(stderr), STD_ERROR_HANDLE}})
      if (fd >= 0)
        SetStdHandle(handle, reinterpret_cast<HANDLE>(_get_osfhandle(fd)));
  }
  // Los saltos de línea, como en Linux: RecompLauncher lee las líneas de progreso de aquí.
  for (FILE* f : {stdout, stderr})
    if (_fileno(f) >= 0)
      _setmode(_fileno(f), _O_BINARY);
  g_console_cp = GetConsoleOutputCP();  // 0 si no hay consola
  if (g_console_cp && g_console_cp != CP_UTF8 && SetConsoleOutputCP(CP_UTF8))
    std::atexit([] { SetConsoleOutputCP(g_console_cp); });
}

bool path_too_long(const std::filesystem::path& file) {
  // Depende de un ajuste de Windows, apagado de fábrica, y del manifiesto del programa.
  using Enabled = BOOLEAN(NTAPI*)();
  const auto enabled = reinterpret_cast<Enabled>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlAreLongPathsEnabled")));
  // En bytes de UTF-8 y no en letras: así la mide ninja, y nunca sale menos.
  return !(enabled && enabled()) && file.u8string().size() >= MAX_PATH;
}

std::filesystem::path program_folder() {
  std::wstring path(32768, L'\0');
  path.resize(GetModuleFileNameW(nullptr, path.data(), DWORD(path.size())));
  return std::filesystem::path(path).parent_path();
}

bool spanish() { return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_SPANISH; }

int screen_height() {
  int best = 0;
  DISPLAY_DEVICEW device{};
  device.cb = sizeof device;
  for (DWORD i = 0; EnumDisplayDevicesW(nullptr, i, &device, 0); ++i) {
    DEVMODEW mode{};
    mode.dmSize = sizeof mode;
    if ((device.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP) && EnumDisplaySettingsW(device.DeviceName, ENUM_CURRENT_SETTINGS, &mode))
      best = std::max(best, int(std::min(mode.dmPelsWidth, mode.dmPelsHeight)));
  }
  return best;
}

unsigned jobs_for_memory() {
  MEMORYSTATUSEX m{};
  m.dwLength = sizeof m;
  if (!GlobalMemoryStatusEx(&m))
    return 0;
  // Medido: 20 compiladores a la vez usan 2,6 GB (docs/WINDOWS.md, apartado 3). Se dejan 256 MB para lo demás.
  constexpr unsigned long long kMiB = 1024 * 1024, kJob = 150 * kMiB, kRest = 256 * kMiB;
  return unsigned(std::max(2ull, (std::max<unsigned long long>(m.ullAvailPhys, kRest) - kRest) / kJob));
}

// Las reglas de CommandLineToArgvW: solo cuentan las barras que van antes de unas comillas.
std::string quote(const std::string& s) {
  if (!s.empty() && s.find_first_of(" \t\"") == std::string::npos)
    return s;
  std::string out = "\"";
  size_t slashes = 0;
  for (const char c : s) {
    if (c == '"')
      out.append(slashes + 1, '\\');
    slashes = c == '\\' ? slashes + 1 : 0;
    out.push_back(c);
  }
  return out.append(slashes, '\\') + "\"";
}

void set_default_env(const char* name, const std::string& value) {
  if (!std::getenv(name))
    _putenv_s(name, value.c_str());
}

int run(const std::vector<std::string>& argv, const std::function<void(const std::string&)>& on_line,
        const std::filesystem::path& cwd) {
  SECURITY_ATTRIBUTES inherit{sizeof inherit, nullptr, TRUE};
  HANDLE in = nullptr, out = nullptr;
  if (!CreatePipe(&in, &out, &inherit, 0))
    return -1;
  SetHandleInformation(in, HANDLE_FLAG_INHERIT, 0);
  const HANDLE process = launch(argv, out, out, cwd);
  const DWORD error = process ? 0 : GetLastError();
  CloseHandle(out);
  if (!process) {
    CloseHandle(in);
    on_line(argv[0] + ": " + error_text(error, argv[0]));
    return is_block(error) ? kBlocked : 127;
  }
  std::string line;
  char buffer[4096];
  for (DWORD n = 0; ReadFile(in, buffer, sizeof buffer, &n, nullptr) && n;)
    for (DWORD i = 0; i < n; ++i) {
      if (buffer[i] != '\n' && buffer[i] != '\r') {
        line.push_back(buffer[i]);
      } else if (!line.empty()) {
        on_line(line);
        line.clear();
      }
    }
  if (!line.empty())
    on_line(line);
  CloseHandle(in);
  return wait_for(process);
}

int hand_over(const std::vector<std::string>& argv, std::string& error) {
  std::fflush(stdout);
  const HANDLE process = launch(argv, GetStdHandle(STD_OUTPUT_HANDLE), GetStdHandle(STD_ERROR_HANDLE), {});
  if (!process) {
    const DWORD code = GetLastError();
    error = error_text(code, argv[0]);
    return is_block(code) ? kBlocked : 127;
  }
  return wait_for(process);
}

bool smart_app_control_on() {
  DWORD state = 0, size = sizeof state;  // 0 apagado, 1 activado, 2 en evaluación (no bloquea)
  return RegGetValueW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\CI\\Policy", L"VerifiedAndReputablePolicyState",
                      RRF_RT_REG_DWORD, nullptr, &state, &size) == ERROR_SUCCESS && state == 1;
}

bool library_blocked(const std::filesystem::path& library) {
  const HMODULE lib = LoadLibraryExW(library.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
  if (!lib)
    return is_block(GetLastError());
  FreeLibrary(lib);
  return false;
}

bool silent() { return _fileno(stderr) < 0; }

void show_message(const std::string& text) { MessageBoxW(nullptr, wide(text).c_str(), L"Gatcha Force", MB_OK | MB_ICONWARNING); }

}  // namespace platform
