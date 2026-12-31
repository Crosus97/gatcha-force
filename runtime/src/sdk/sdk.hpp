// Sustituciones nativas de funciones del SDK (docs/RUNTIME-NATIVO.md, 17).
//
// Cada una va por nombre a la dirección confirmada de runtime/sdk/GG4E08-hooks.txt: sin
// dirección confirmada no se puede registrar. Siguen la ABI del PowerPC del SDK: argumentos en
// r3-r10 y f1-f8, resultado en r3/f1; el runtime vuelve a lr después.
//
// Referencia de cada sustitución: el código de la propia función en el DOL (el C generado lleva
// cada instrucción comentada). Se conserva lo que hace en la RAM del juego y se quita el
// hardware. Las direcciones de funciones traducidas a las que se llama salen de ese código y se
// citan junto a la llamada.
#pragma once

#include <cstdint>
#include <span>
#include <string>

namespace gatcha {
class Guest;
}

namespace gatcha::sdk {

struct Native {
  const char* name;
  void (*fn)(Guest&);
};

std::span<const Native> natives();

// Registros de hardware que usan funciones del SDK que siguen siendo las traducidas: el cálculo lo hace el código del
// juego y aquí solo está lo que contestaría el hardware. Vale solo para las instrucciones entre code_first y
// code_last; cualquier otro acceso sigue parando el runtime.
struct Registers {
  uint32_t code_first, code_last;
  uint32_t first, last;
  uint32_t (*read)(Guest&, uint32_t address);
  void (*write)(Guest&, uint32_t address, uint32_t value);
};

// nullptr si nadie contesta a ese acceso.
const Registers* find_registers(uint32_t pc, uint32_t address);

// Resumen del mezclador de AX al salir.
void report_audio();

// printf con los argumentos de una función variádica del juego (EABI de PowerPC): los enteros
// desde r[first_gpr], los double desde f1 si el llamante puso el bit 6 de CR, y lo que no cabe
// en registros, de la zona de parámetros de la pila del llamante (r1 + 8).
std::string format_guest(Guest& g, const std::string& fmt, int first_gpr);

}  // namespace gatcha::sdk
