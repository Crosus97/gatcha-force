/* Interfaz del módulo GG4E08 con el runtime nativo (gg4e08_module.h). */
#include "generated.h"
#include "dol_info.h"
#include "gg4e08_module.h"

void dolrecomp_reserve_entry(u32 address);

u32 gatcha_module_entry_point(void) { return DOLRECOMP_ENTRY_POINT; }

int gatcha_module_call(CPUState* ctx, u32 address) { return dolrecomp_call(ctx, address); }

/* Las direcciones distintas son unas decenas; si algún día no caben, las demás solo suman al total. */
static struct { u32 address, count; } reserve_entries[1024];
static u32 reserve_total, reserve_used;

void dolrecomp_reserve_entry(u32 address) {
    ++reserve_total;
    for (u32 i = 0; i < reserve_used; ++i)
        if (reserve_entries[i].address == address) {
            ++reserve_entries[i].count;
            return;
        }
    if (reserve_used < sizeof reserve_entries / sizeof reserve_entries[0]) {
        reserve_entries[reserve_used].address = address;
        reserve_entries[reserve_used++].count = 1;
    }
}

u32 gatcha_module_reserve_total(void) { return reserve_total; }

int gatcha_module_reserve_entry(u32 index, u32* address, u32* count) {
    if (index >= reserve_used)
        return 0;
    *address = reserve_entries[index].address;
    *count = reserve_entries[index].count;
    return 1;
}

u32 gatcha_module_dol_size(void) { return GATCHA_DOL_SIZE; }

u64 gatcha_module_dol_fnv1a64(void) { return GATCHA_DOL_FNV1A64; }

u32 gatcha_module_cpu_state_size(void) { return (u32)sizeof(CPUState); }
