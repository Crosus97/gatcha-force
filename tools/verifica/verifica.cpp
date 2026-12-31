// Módulo doble: gatcha-runtime lo carga con --modulo como si fuera el del juego y ejecuta cada tramo dos veces,
// con el módulo A (referencia) y con el B (el que se comprueba). Solo Linux; tools/verifica/compila.sh.
//
// Un tramo va de un contacto con el runtime al siguiente (función del SDK sustituida, registro especial, vuelta al
// despachador…). Se ejecuta A, se deshacen sus escrituras en la RAM, se ejecuta B desde el mismo estado y se
// compara, bit a bit:
// - todos los registros de CPUState (enteros, coma flotante, CR, XER, FPSCR, ciclos…);
// - las escrituras en la RAM: orden, dirección, tamaño y valor. Si son las mismas y se parte de la misma RAM, la RAM
//   queda igual;
// - lo que se manda a la FIFO de GX, y el contacto con el runtime y sus argumentos;
// - FPRF (dentro de FPSCR) se compara ya calculado: con fprf_pending, sus bits de FPSCR están caducados y nadie los lee
//   sin pasar antes por gxrt_fprf_sync();
// - el modo de coma flotante del procesador (MXCSR, sin las marcas de excepción).
// Lo único que no se compara es `pc` al llegar a un gancho: ahí no lo lee nadie, y el módulo nuevo no lo guarda.
// Los módulos tienen que estar compilados con el diario de escrituras (sin DOLRECOMP_NO_MEM_WRITE_JOURNAL).
// Un módulo que acabe en .dll es el de Windows: lo carga pe.hpp.
// Con la primera diferencia, lo cuenta y termina con 9. Los totales quedan en $VERIFICA_SALIDA.
#include <dlfcn.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <ucontext.h>
#include <unistd.h>
#include <xmmintrin.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string_view>
#include <vector>

#include "gg4e08_module.h"
#include "pe.hpp"

namespace {

enum class Event : u8 { kReturn, kHostCall, kRead, kWrite, kRead32, kWrite32, kPointer, kFallback, kSprRead, kSprWrite, kCache };
const char* const kEventName[] = {"vuelta al despachador", "gancho", "lectura externa", "escritura externa", "eciwx",
                                  "ecowx", "puntero externo", "instrucción sin traducir", "lectura de SPR",
                                  "escritura de SPR", "caché"};

struct Store {
  u64 value;   // lo que queda escrito
  u64 old;     // lo que había
  u32 offset;  // en la RAM; con fifo, la dirección
  u8 size;
  bool fifo;
  bool operator==(const Store& o) const {
    return value == o.value && offset == o.offset && size == o.size && fifo == o.fifo;
  }
};

struct Module {
  const char* name;
  decltype(&gatcha_module_call) call;
  decltype(&gatcha_module_entry_point) entry_point;
  decltype(&gatcha_module_dol_size) dol_size;
  decltype(&gatcha_module_dol_fnv1a64) dol_fnv1a64;
  decltype(&gatcha_module_reserve_total) reserve_total;
  decltype(&gatcha_module_reserve_entry) reserve_entry;
  bool windows;
};
Module g_module[2];

constexpr size_t kStack = 8u << 20;

struct Side {
  int which;
  CPUState ctx;
  ucontext_t fiber, controller;
  void* stack = nullptr;
  std::vector<Store> stores;
  bool open = false;  // la última escritura aún no tiene `value`: el diario avisa justo antes de escribir
  unsigned csr;
  Event event;
  u64 arg[4];
  u64 result;  // lo que devolvió el runtime
  u32 address;
  int returned;
};

struct Frame {
  Side side[2];
};
std::vector<std::unique_ptr<Frame>> g_frames;  // uno por llamada anidada: un gancho puede volver a llamar al módulo
size_t g_depth = 0;
Side* g_running = nullptr;
u8* g_ram = nullptr;

struct Totals {
  u64 segments, stores, fifo, calls;
};
Totals* g_totals;

u64 load(u32 offset, u8 size) {
  u64 v = 0;
  std::memcpy(&v, g_ram + offset, size);
  return v;
}

void close_store(Side& s) {
  if (s.open) {
    s.stores.back().value = load(s.stores.back().offset, s.stores.back().size);
    s.open = false;
  }
}

void on_store(u32 offset, u32 size, void*) {
  Side& s = *g_running;
  close_store(s);
  s.stores.push_back({0, load(offset, u8(size)), offset, u8(size), false});
  s.open = true;
}

u64 yield(CPUState* cpu, Event e, u64 a = 0, u64 b = 0, u64 c = 0, u64 d = 0) {
  Side& s = *static_cast<Side*>(cpu->external_user_data);
  s.event = e;
  s.arg[0] = a, s.arg[1] = b, s.arg[2] = c, s.arg[3] = d;
  s.csr = _mm_getcsr();
  swapcontext(&s.fiber, &s.controller);
  _mm_setcsr(s.csr);
  return s.result;
}

bool host_call(CPUState* cpu, u32 address) { return yield(cpu, Event::kHostCall, address) != 0; }
u64 ext_read(CPUState* cpu, u32 ea, u8 size) { return yield(cpu, Event::kRead, ea, size); }
void ext_write(CPUState* cpu, u32 ea, u64 value, u8 size) {
  Side& s = *static_cast<Side*>(cpu->external_user_data);
  if ((ea & 0xFFFFF000u) == 0xCC008000u) {  // la FIFO: miles por fotograma; se apuntan y se entregan juntas
    close_store(s);
    s.stores.push_back({value, 0, ea, size, true});
    return;
  }
  yield(cpu, Event::kWrite, ea, value, size);
}
u32 ext_read32(CPUState* cpu, u32 ea, u8 rid) { return u32(yield(cpu, Event::kRead32, ea, rid)); }
void ext_write32(CPUState* cpu, u32 ea, u32 value, u8 rid) { yield(cpu, Event::kWrite32, ea, value, rid); }
void* ext_pointer(CPUState* cpu, u32 ea, u32 size) {
  return reinterpret_cast<void*>(yield(cpu, Event::kPointer, ea, size));
}
void fallback(CPUState* cpu, u32 raw, u32 cia) { yield(cpu, Event::kFallback, raw, cia); }
u32 spr_read(CPUState* cpu, u16 spr, u32 cia) { return u32(yield(cpu, Event::kSprRead, spr, cia)); }
void spr_write(CPUState* cpu, u16 spr, u32 value, u32 cia) { yield(cpu, Event::kSprWrite, spr, value, cia); }
void cache(CPUState* cpu, u8 op, u32 ea, u32 cia) { yield(cpu, Event::kCache, op, ea, cia); }

// El estado del juego, con las funciones del runtime (o las de aquí) que ya tenga el destino.
void copy_state(CPUState& to, const CPUState& from) {
  CPUState t = from;
#define KEEP(f) t.f = to.f
  KEEP(external_read), KEEP(external_write), KEEP(external_read32), KEEP(external_write32), KEEP(instruction_fallback);
  KEEP(host_call), KEEP(external_user_data), KEEP(external_pointer), KEEP(spr_read), KEEP(spr_write), KEEP(cache_control);
#undef KEEP
  to = t;
}

// La misma función, con la convención de llamada de Windows.
template <auto F> struct Ms;
template <class R, class... A, R (*F)(A...)> struct Ms<F> {
  static MS_ABI R call(A... a) { return F(a...); }
};

void hook_up(Side& s, const CPUState& real) {
  s.ctx = real;
  s.ctx.external_user_data = &s;
  const bool windows = g_module[s.which].windows;
#define HOOK(f, mine) \
  s.ctx.f = !real.f ? nullptr : windows ? reinterpret_cast<decltype(s.ctx.f)>(&Ms<&mine>::call) : mine
  HOOK(external_read, ext_read), HOOK(external_write, ext_write), HOOK(external_read32, ext_read32);
  HOOK(external_write32, ext_write32), HOOK(instruction_fallback, fallback), HOOK(host_call, host_call);
  HOOK(external_pointer, ext_pointer), HOOK(spr_read, spr_read), HOOK(spr_write, spr_write), HOOK(cache_control, cache);
#undef HOOK
}

void fiber_main(unsigned hi, unsigned lo) {
  Side& s = *reinterpret_cast<Side*>(uintptr_t(hi) << 32 | lo);
  for (;;) {
    s.returned = g_module[s.which].call(&s.ctx, s.address);
    yield(&s.ctx, Event::kReturn, u64(s.returned));
  }
}

void run(Side& s) {
  Side* before = g_running;
  const unsigned csr = _mm_getcsr();
  g_running = &s;
  swapcontext(&s.controller, &s.fiber);
  close_store(s);
  g_running = before;
  _mm_setcsr(csr);
}

[[noreturn]] void different(const Side& a, const Side& b, const char* what) {
  std::fflush(stdout);
  std::fprintf(stderr, "\n[verifica] DIFERENCIA: %s\n  tramo %llu, desde %08X, A acaba en «%s» y B en «%s»\n", what,
               (unsigned long long)g_totals->segments, a.address, kEventName[int(a.event)], kEventName[int(b.event)]);
  for (int i = 0; i < 4; ++i)
    if (a.arg[i] != b.arg[i])
      std::fprintf(stderr, "  argumento %d: %llX y %llX\n", i, (unsigned long long)a.arg[i], (unsigned long long)b.arg[i]);
  std::fprintf(stderr, "  argumento 0: %llX\n", (unsigned long long)a.arg[0]);
  for (int i = 0; i < 32; ++i) {
    if (a.ctx.gpr[i] != b.ctx.gpr[i])
      std::fprintf(stderr, "  r%d: %08X y %08X\n", i, a.ctx.gpr[i], b.ctx.gpr[i]);
    const auto fp = [&](const char* n, const f64& x, const f64& y) {
      u64 p, q;
      std::memcpy(&p, &x, 8), std::memcpy(&q, &y, 8);
      if (p != q)
        std::fprintf(stderr, "  %s%d: %016llX y %016llX\n", n, i, (unsigned long long)p, (unsigned long long)q);
    };
    fp("f", a.ctx.fpr[i], b.ctx.fpr[i]);
    fp("ps1_", a.ctx.ps1[i], b.ctx.ps1[i]);
  }
#define SHOW(f) \
  if (a.ctx.f != b.ctx.f) std::fprintf(stderr, "  %s: %llX y %llX\n", #f, (unsigned long long)a.ctx.f, (unsigned long long)b.ctx.f)
  SHOW(pc); SHOW(lr); SHOW(ctr); SHOW(cr); SHOW(xer); SHOW(fpscr); SHOW(fprf_pending); SHOW(msr); SHOW(downcount);
  SHOW(exception); SHOW(reserve_valid); SHOW(reserve_addr);
#undef SHOW
  std::fprintf(stderr, "  escrituras: %zu y %zu; mxcsr %04X y %04X\n", a.stores.size(), b.stores.size(), a.csr, b.csr);
  for (size_t i = 0; i < a.stores.size() && i < b.stores.size(); ++i)
    if (!(a.stores[i] == b.stores[i])) {
      const Store &x = a.stores[i], &y = b.stores[i];
      std::fprintf(stderr, "  escritura %zu: %08X (%u) %llX y %08X (%u) %llX\n", i, x.offset, x.size,
                   (unsigned long long)x.value, y.offset, y.size, (unsigned long long)y.value);
      break;
    }
  std::_Exit(9);
}

void compare(Side& a, Side& b) {
  gxrt_fprf_sync(&a.ctx);
  gxrt_fprf_sync(&b.ctx);
  if (a.event != b.event || std::memcmp(a.arg, b.arg, sizeof a.arg) != 0)
    different(a, b, "contacto con el runtime");
  if (a.stores != b.stores)
    different(a, b, "escrituras en la RAM o en la FIFO");
  if ((a.csr ^ b.csr) & 0xFFC0u)
    different(a, b, "modo de coma flotante");
  // Copias con lo que no se compara igualado. CPUState tiene huecos, pero las dos salen de la misma.
  static CPUState x, y;
  x = a.ctx, y = b.ctx;
  copy_state(y, x);  // y: funciones de B y datos de A
  if (a.event == Event::kHostCall)
    y.pc = b.ctx.pc;
  if (std::memcmp(&y, &b.ctx, sizeof y) != 0) {
    // Los huecos no cuentan: campo a campo.
#define SAME(f) (std::memcmp(&a.ctx.f, &b.ctx.f, sizeof a.ctx.f) == 0)
    const bool same = SAME(gpr) && SAME(fpr) && SAME(ps1) && (a.event == Event::kHostCall || SAME(pc)) && SAME(lr) &&
        SAME(ctr) && SAME(cr) && SAME(xer) && SAME(fpscr) && SAME(msr) && SAME(srr0) && SAME(srr1) && SAME(dar) &&
        SAME(dsisr) && SAME(ear) && SAME(hid2) && SAME(timebase) && SAME(sr) && SAME(gqr) && SAME(exception) &&
        SAME(program_exception) && SAME(tlb_last_vps) && SAME(tlb_last_index) && SAME(tlb_invalidate_count) &&
        SAME(external_addr) && SAME(external_value) && SAME(external_rid) && SAME(external_read_count) &&
        SAME(external_write_count) && SAME(reserve_addr) && SAME(reserve_valid) && SAME(locked_cache_tag) &&
        SAME(locked_cache_valid) && SAME(ram) && SAME(ram_size) && SAME(downcount) && SAME(cycle_budget) &&
        SAME(exram) && SAME(exram_size) && SAME(fprf_pending);
#undef SAME
    if (!same)
      different(a, b, "registros");
  }
}

u64 call_runtime(CPUState* real, const Side& s) {
  const u64* a = s.arg;
  switch (s.event) {
  case Event::kHostCall: return real->host_call(real, u32(a[0]));
  case Event::kRead: return real->external_read(real, u32(a[0]), u8(a[1]));
  case Event::kWrite: real->external_write(real, u32(a[0]), a[1], u8(a[2])); return 0;
  case Event::kRead32: return real->external_read32(real, u32(a[0]), u8(a[1]));
  case Event::kWrite32: real->external_write32(real, u32(a[0]), u32(a[1]), u8(a[2])); return 0;
  case Event::kPointer: return u64(reinterpret_cast<uintptr_t>(real->external_pointer(real, u32(a[0]), u32(a[1]))));
  case Event::kFallback: real->instruction_fallback(real, u32(a[0]), u32(a[1])); return 0;
  case Event::kSprRead: return real->spr_read(real, u16(a[0]), u32(a[1]));
  case Event::kSprWrite: real->spr_write(real, u16(a[0]), u32(a[1]), u32(a[2])); return 0;
  case Event::kCache: real->cache_control(real, u8(a[0]), u32(a[1]), u32(a[2])); return 0;
  case Event::kReturn: break;
  }
  return 0;
}

template <class F> void find(void* lib, F& f, const char* name) {
  f = reinterpret_cast<F>(dlsym(lib, name));
  if (!f) {
    std::fprintf(stderr, "[verifica] el módulo no tiene %s\n", name);
    std::_Exit(2);
  }
}

// Las funciones del módulo de Windows, llamadas desde aquí.
template <int I> struct Pe {
  static inline MS_ABI int (*call_)(CPUState*, u32);
  typedef u32(MS_ABI* Get)();
  static inline Get get_[4];
  static inline MS_ABI u64 (*fnv_)();
  static int call(CPUState* c, u32 a) { return call_(c, a); }
  template <int N> static u32 get() { return get_[N](); }
  static u64 fnv() { return fnv_(); }
  static void load(const char* path, Module& m) {
    const PeModule dll(path);
    const auto set = [&](auto& f, const char* name) { f = reinterpret_cast<std::decay_t<decltype(f)>>(dll.find(name)); };
    set(call_, "gatcha_module_call"), set(fnv_, "gatcha_module_dol_fnv1a64");
    set(get_[0], "gatcha_module_entry_point"), set(get_[1], "gatcha_module_dol_size");
    set(get_[2], "gatcha_module_reserve_total"), set(get_[3], "gatcha_module_cpu_state_size");
    MS_ABI void (*set_journal)(void*);
    set(set_journal, "verifica_set_journal");
    set_journal(reinterpret_cast<void*>(&Ms<&on_store>::call));
    if (get<3>() != sizeof(CPUState)) {
      std::fprintf(stderr, "[verifica] CPUState mide distinto en %s\n", path);
      std::_Exit(2);
    }
    m = {path, &call, &get<0>, &get<1>, &fnv, &get<2>, nullptr, true};
  }
};

__attribute__((constructor)) void start() {
  const char* path[2] = {std::getenv("VERIFICA_A"), std::getenv("VERIFICA_B")};
  for (int i = 0; i < 2; ++i) {
    if (path[i] && std::string_view(path[i]).ends_with(".dll")) {
      i ? Pe<1>::load(path[i], g_module[i]) : Pe<0>::load(path[i], g_module[i]);
      continue;
    }
    void* lib = path[i] ? dlopen(path[i], RTLD_NOW | RTLD_LOCAL) : nullptr;
    if (!lib) {
      std::fprintf(stderr, "[verifica] VERIFICA_%c: %s\n", 'A' + i, path[i] ? dlerror() : "falta");
      std::_Exit(2);
    }
    Module& m = g_module[i];
    m.name = path[i];
    find(lib, m.call, "gatcha_module_call");
    find(lib, m.entry_point, "gatcha_module_entry_point");
    find(lib, m.dol_size, "gatcha_module_dol_size");
    find(lib, m.dol_fnv1a64, "gatcha_module_dol_fnv1a64");
    m.reserve_total = reinterpret_cast<decltype(m.reserve_total)>(dlsym(lib, "gatcha_module_reserve_total"));
    m.reserve_entry = reinterpret_cast<decltype(m.reserve_entry)>(dlsym(lib, "gatcha_module_reserve_entry"));
    void (*set_journal)(PPCMemWriteJournal);
    find(lib, set_journal, "verifica_set_journal");
    set_journal(&on_store);
  }
  const char* out = std::getenv("VERIFICA_SALIDA");
  const int fd = open(out ? out : "/tmp/verifica.bin", O_RDWR | O_CREAT | O_TRUNC, 0644);
  if (fd < 0 || ftruncate(fd, sizeof(Totals)) != 0)
    std::_Exit(2);
  g_totals = static_cast<Totals*>(mmap(nullptr, sizeof(Totals), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0));
}

}  // namespace

extern "C" {
u32 gatcha_module_entry_point(void) { return g_module[1].entry_point(); }
u32 gatcha_module_dol_size(void) { return g_module[1].dol_size(); }
u64 gatcha_module_dol_fnv1a64(void) { return g_module[1].dol_fnv1a64(); }
u32 gatcha_module_cpu_state_size(void) { return u32(sizeof(CPUState)); }
u32 gatcha_module_reserve_total(void) { return g_module[1].reserve_total ? g_module[1].reserve_total() : 0; }
int gatcha_module_reserve_entry(u32 index, u32* address, u32* count) {
  return g_module[1].reserve_entry ? g_module[1].reserve_entry(index, address, count) : 0;
}

int gatcha_module_call(CPUState* real, u32 address) {
  g_ram = real->ram;
  if (g_depth == g_frames.size()) {
    auto f = std::make_unique<Frame>();
    for (int i = 0; i < 2; ++i) {
      Side& s = f->side[i];
      s.which = i;
      s.stack = mmap(nullptr, kStack, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
      getcontext(&s.fiber);
      s.fiber.uc_stack.ss_sp = s.stack;
      s.fiber.uc_stack.ss_size = kStack;
      s.fiber.uc_link = nullptr;
      const uintptr_t p = reinterpret_cast<uintptr_t>(&s);
      makecontext(&s.fiber, reinterpret_cast<void (*)()>(&fiber_main), 2, unsigned(p >> 32), unsigned(p));
    }
    g_frames.push_back(std::move(f));
  }
  Side &a = g_frames[g_depth]->side[0], &b = g_frames[g_depth]->side[1];
  ++g_depth;
  ++g_totals->calls;
  for (Side* s : {&a, &b}) {
    hook_up(*s, *real);
    s->address = address;
    s->csr = _mm_getcsr();
  }
  for (;;) {
    for (Side* s : {&a, &b})
      s->stores.clear();
    run(a);
    for (size_t i = a.stores.size(); i-- > 0;)
      if (!a.stores[i].fifo)
        std::memcpy(g_ram + a.stores[i].offset, &a.stores[i].old, a.stores[i].size);
    run(b);
    compare(a, b);
    ++g_totals->segments;
    g_totals->stores += a.stores.size();
    copy_state(*real, a.ctx);
    _mm_setcsr(a.csr);
    for (const Store& s : a.stores)
      if (s.fifo) {
        ++g_totals->fifo;
        real->external_write(real, s.offset, s.value, s.size);
      }
    if (a.event == Event::kReturn)
      break;
    const u64 result = call_runtime(real, a);
    for (Side* s : {&a, &b}) {
      copy_state(s->ctx, *real);
      s->result = result;
      s->csr = _mm_getcsr();
    }
  }
  --g_depth;
  return a.returned;
}
}
