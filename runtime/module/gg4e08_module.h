/* Interfaz entre el runtime nativo y el módulo GG4E08 (runtime/module). */
#ifndef GG4E08_MODULE_H
#define GG4E08_MODULE_H

#include "core/cpu.h"

#ifdef __cplusplus
extern "C" {
#endif

/* En una biblioteca aparte (release) el módulo se compila con todo oculto menos esto. */
#if defined(GATCHA_MODULE_SHARED) && defined(_WIN32)
#define GATCHA_MODULE_API __declspec(dllexport)
#elif defined(GATCHA_MODULE_SHARED) && defined(__GNUC__)
#define GATCHA_MODULE_API __attribute__((visibility("default")))
#else
#define GATCHA_MODULE_API
#endif

/* Punto de entrada del DOL (__start). */
GATCHA_MODULE_API u32 gatcha_module_entry_point(void);
/* Ejecuta el código traducido desde address hasta el siguiente salto que vuelve al
   despachador. 0 si no hay código traducido en esa dirección (dolrecomp_call). */
GATCHA_MODULE_API int gatcha_module_call(CPUState* ctx, u32 address);
/* Entradas por la copia de reserva (dolrecomp --c-reduced-entries): veces que se ha entrado en una dirección que
   no estaba entre los puntos de entrada previstos. El resultado es el mismo, pero el código es más lento. */
GATCHA_MODULE_API u32 gatcha_module_reserve_total(void);
/* La entrada `index` (0, 1…, por orden de aparición): dirección y veces. 0 si no hay tantas. */
GATCHA_MODULE_API int gatcha_module_reserve_entry(u32 index, u32* address, u32* count);
/* Tamaño y FNV-1a del main.dol con el que se generó (dol_info.h, de gatcha-dol). */
GATCHA_MODULE_API u32 gatcha_module_dol_size(void);
GATCHA_MODULE_API u64 gatcha_module_dol_fnv1a64(void);
/* sizeof(CPUState) con el que se compiló: tiene que ser el del runtime que lo carga. */
GATCHA_MODULE_API u32 gatcha_module_cpu_state_size(void);

#ifdef __cplusplus
}
#endif

#endif
