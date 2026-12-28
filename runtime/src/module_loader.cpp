#include "module_loader.hpp"

#include "gg4e08_module.h"

#include <dlfcn.h>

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
