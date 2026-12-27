/* Interfaz del módulo GG4E08 con el runtime nativo (gg4e08_module.h). */
#include "generated.h"
#include "dol_info.h"
#include "gg4e08_module.h"

u32 gatcha_module_entry_point(void) { return DOLRECOMP_ENTRY_POINT; }

int gatcha_module_call(CPUState* ctx, u32 address) { return dolrecomp_call(ctx, address); }

u32 gatcha_module_dol_size(void) { return GATCHA_DOL_SIZE; }

u64 gatcha_module_dol_fnv1a64(void) { return GATCHA_DOL_FNV1A64; }

u32 gatcha_module_cpu_state_size(void) { return (u32)sizeof(CPUState); }
