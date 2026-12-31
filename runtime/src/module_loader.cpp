#include "module_loader.hpp"

#include "gg4e08_module.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <filesystem>
#else
#include <dlfcn.h>
#endif

namespace {

decltype(&gatcha_module_entry_point) g_entry_point;
decltype(&gatcha_module_call) g_call;
decltype(&gatcha_module_dol_size) g_dol_size;
decltype(&gatcha_module_dol_fnv1a64) g_dol_fnv1a64;
decltype(&gatcha_module_reserve_total) g_reserve_total;
decltype(&gatcha_module_reserve_entry) g_reserve_entry;

}  // namespace

extern "C" {
u32 gatcha_module_entry_point(void) { return g_entry_point(); }
int gatcha_module_call(CPUState* ctx, u32 address) { return g_call(ctx, address); }
u32 gatcha_module_dol_size(void) { return g_dol_size(); }
u64 gatcha_module_dol_fnv1a64(void) { return g_dol_fnv1a64(); }
u32 gatcha_module_reserve_total(void) { return g_reserve_total(); }
int gatcha_module_reserve_entry(u32 index, u32* address, u32* count) { return g_reserve_entry(index, address, count); }
}

namespace gatcha {
namespace {

#ifdef _WIN32
std::string load_error(DWORD code) {
  if (code == ERROR_SYSTEM_INTEGRITY_POLICY_VIOLATION)
    return "Windows lo ha bloqueado (Smart App Control u otra directiva de control de aplicaciones): se compila en este PC y no "
           "lleva firma. Se mira en Seguridad de Windows > Control de aplicaciones y navegador";
  if (code == ERROR_BAD_EXE_FORMAT)  // el texto de Windows lleva un %1 sin rellenar
    return "el fichero está dañado o no es de 64 bits: hay que volver a prepararlo";
  wchar_t* text = nullptr;
  const DWORD n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                                 nullptr, code, 0, reinterpret_cast<wchar_t*>(&text), 0, nullptr);
  std::string out(size_t(WideCharToMultiByte(CP_UTF8, 0, text, int(n), nullptr, 0, nullptr, nullptr)), '\0');
  WideCharToMultiByte(CP_UTF8, 0, text, int(n), out.data(), int(out.size()), nullptr, nullptr);
  LocalFree(text);
  while (!out.empty() && (out.back() == '\n' || out.back() == '\r' || out.back() == ' '))
    out.pop_back();
  return out + " (error " + std::to_string(code) + ")";
}

void* open_library(const std::string& path, std::string& error) {
  // Con la ruta entera: las DLL que pida se buscan en su carpeta y en la de Windows, nunca en la actual.
  std::error_code ec;
  const auto file = std::filesystem::absolute(std::filesystem::path(std::u8string(path.begin(), path.end())), ec);
  const HMODULE lib = ec ? nullptr : LoadLibraryExW(file.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
  if (!lib)
    error = load_error(ec ? DWORD(ec.value()) : GetLastError());
  return lib;
}

void* find_symbol(void* lib, const char* name) { return reinterpret_cast<void*>(GetProcAddress(HMODULE(lib), name)); }
#else
void* open_library(const std::string& path, std::string& error) {
  // Enlazado sin libc (toolchain de la release): usa la que ya tiene cargada el programa. RTLD_NOW para
  // que, si falta algo, se sepa aquí y no a mitad del juego.
  void* lib = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
  if (!lib)
    error = dlerror();
  return lib;
}

void* find_symbol(void* lib, const char* name) { return dlsym(lib, name); }
#endif

}  // namespace

bool load_module(const std::string& path, std::string& error) {
  void* lib = open_library(path, error);
  if (!lib) {
    error = "no se puede cargar el módulo del juego: " + error;
    return false;
  }
  const auto find = [&](auto& function, const char* name) {
    function = reinterpret_cast<std::decay_t<decltype(function)>>(find_symbol(lib, name));
    if (!function)
      error = std::string("el módulo del juego no tiene ") + name + ": hay que volver a prepararlo";
    return function != nullptr;
  };
  decltype(&gatcha_module_cpu_state_size) cpu_state_size;
  if (!find(g_entry_point, "gatcha_module_entry_point") || !find(g_call, "gatcha_module_call") ||
      !find(g_dol_size, "gatcha_module_dol_size") || !find(g_dol_fnv1a64, "gatcha_module_dol_fnv1a64") ||
      !find(cpu_state_size, "gatcha_module_cpu_state_size") || !find(g_reserve_total, "gatcha_module_reserve_total") ||
      !find(g_reserve_entry, "gatcha_module_reserve_entry"))
    return false;
  if (cpu_state_size() != sizeof(CPUState)) {
    error = "el módulo del juego es de otra versión: hay que volver a prepararlo";
    return false;
  }
  return true;
}

}  // namespace gatcha
