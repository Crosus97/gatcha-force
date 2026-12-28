# diario.py CPU.H: en la copia de la cabecera que usa compila.sh, cada escritura llama a verifica_store() (diario.c).
import re
import sys

text = open(sys.argv[1]).read()
text, count = re.subn(
    r'#if defined\(DOLRECOMP_NO_MEM_WRITE_JOURNAL\)\n#define PPC_MEM_WRITE_JOURNAL.*?#endif\n',
    '__attribute__((visibility("hidden"))) void verifica_store(u32 offset, u32 size);\n'
    '#define PPC_MEM_WRITE_JOURNAL(offset, size) verifica_store(offset, size)\n',
    text, count=1, flags=re.S)
assert count == 1
open(sys.argv[1], 'w').write(text)
