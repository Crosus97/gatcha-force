/* Interfaz entre el runtime nativo y el módulo GG4E08 (runtime/module). */
#ifndef GG4E08_MODULE_H
#define GG4E08_MODULE_H

#include "core/cpu.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Punto de entrada del DOL (__start). */
u32 gatcha_module_entry_point(void);
/* Ejecuta el código traducido desde address hasta el siguiente salto que vuelve al
   despachador. 0 si no hay código traducido en esa dirección (dolrecomp_call). */
int gatcha_module_call(CPUState* ctx, u32 address);
/* Tamaño y FNV-1a del main.dol con el que se generó (dol_info.h, de gatcha-dol). */
u32 gatcha_module_dol_size(void);
u64 gatcha_module_dol_fnv1a64(void);

#ifdef __cplusplus
}
#endif

#endif
