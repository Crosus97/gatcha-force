#include "module_loader.hpp"

#include "gg4e08_module.h"

#include <dlfcn.h>

namespace {

decltype(&gatcha_module_entry_point) g_entry_point;
decltype(&gatcha_module_call) g_call;
decltype(&gatcha_module_dol_size) g_dol_size;
decltype(&gatcha_module_dol_fnv1a64) g_dol_fnv1a64;

}  // namespace

extern "C" {
u32 gatcha_module_entry_point(void) { return g_entry_point(); }
int gatcha_module_call(CPUState* ctx, u32 address) { return g_call(ctx, address); }
u32 gatcha_module_dol_size(void) { return g_dol_size(); }
u64 gatcha_module_dol_fnv1a64(void) { return g_dol_fnv1a64(); }
}

namespace gatcha {

bool load_module(const std::string& path, std::string& error) {
  // Enlazado sin libc (toolchain de la release): usa la que ya tiene cargada el programa. RTLD_NOW para
  // que, si falta algo, se sepa aquí y no a mitad del juego.
  void* lib = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
  if (!lib) {
    error = std::string("no se puede cargar el módulo del juego: ") + dlerror();
    return false;
  }
  const auto find = [&](auto& function, const char* name) {
    function = reinterpret_cast<std::decay_t<decltype(function)>>(dlsym(lib, name));
    if (!function)
      error = std::string("el módulo del juego no tiene ") + name + ": hay que volver a prepararlo";
    return function != nullptr;
  };
  decltype(&gatcha_module_cpu_state_size) cpu_state_size;
  if (!find(g_entry_point, "gatcha_module_entry_point") || !find(g_call, "gatcha_module_call") ||
      !find(g_dol_size, "gatcha_module_dol_size") || !find(g_dol_fnv1a64, "gatcha_module_dol_fnv1a64") ||
      !find(cpu_state_size, "gatcha_module_cpu_state_size"))
    return false;
  if (cpu_state_size() != sizeof(CPUState)) {
    error = "el módulo del juego es de otra versión: hay que volver a prepararlo";
    return false;
  }
  return true;
}

}  // namespace gatcha
