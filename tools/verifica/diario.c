/* Se añade a cada módulo que compara verifica.cpp: deja poner su diario de escrituras desde fuera. */
#include "core/cpu.h"

static PPCMemWriteJournal journal_callback;

void verifica_store(u32 offset, u32 size) { journal_callback(offset, size, 0); }

#ifdef _WIN32
__declspec(dllexport)
#else
__attribute__((visibility("default")))
#endif
void verifica_set_journal(PPCMemWriteJournal journal) {
    journal_callback = journal;
}
