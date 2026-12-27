/* Interfaz entre el runtime nativo y el módulo GG4E08 (runtime/module). */
#ifndef GG4E08_MODULE_H
#define GG4E08_MODULE_H

#include "core/cpu.h"

#ifdef __cplusplus
extern "C" {
#endif

/* En una biblioteca aparte (release) el módulo se compila con todo oculto menos esto. */
#if defined(GATCHA_MODULE_SHARED) && defined(__GNUC__)
#define GATCHA_MODULE_API __attribute__((visibility("default")))
#else
#define GATCHA_MODULE_API
#endif

/* Punto de entrada del DOL (__start). */
GATCHA_MODULE_API u32 gatcha_module_entry_point(void);
/* Ejecuta el código traducido desde address hasta el siguiente salto que vuelve al
   despachador. 0 si no hay código traducido en esa dirección (dolrecomp_call). */
GATCHA_MODULE_API int gatcha_module_call(CPUState* ctx, u32 address);
/* Tamaño y FNV-1a del main.dol con el que se generó (dol_info.h, de gatcha-dol). */
GATCHA_MODULE_API u32 gatcha_module_dol_size(void);
GATCHA_MODULE_API u64 gatcha_module_dol_fnv1a64(void);
/* sizeof(CPUState) con el que se compiló: tiene que ser el del runtime que lo carga. */
GATCHA_MODULE_API u32 gatcha_module_cpu_state_size(void);

#ifdef __cplusplus
}
#endif

#endif
