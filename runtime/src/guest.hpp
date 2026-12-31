// La CPU y la memoria del juego en el runtime nativo (docs/RUNTIME-NATIVO.md, 17).
//
// El código del juego es el módulo que DolRecomp traduce del main.dol del jugador. Aquí están:
// - el cargador, que deja la memoria como la dejan el IPL y el apploader del disco (sin IPL);
// - el bucle de despacho por continuaciones (sección 3.2);
// - lo que el código traducido pide al anfitrión: instrucciones de sistema que no traduce
//   (SPR, caché), puntos de entrada del SDK (sección 3.3) y la red de seguridad para cualquier
//   acceso a hardware (17.1).
#pragma once

#include "audio_out.hpp"
#include "ax/mixer.hpp"
#include "card_ui.hpp"
#include "option_ui.hpp"
#include "core/cpu.h"
#include "gxbridge.hpp"
#include "memory_card.hpp"

#include "video_fields.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <fstream>
#include <initializer_list>
#include <mutex>
#include <string>
#include <vector>

namespace gatcha {

class Disc;

struct SdkHook {
  uint32_t address;
  const char* name;
  int step;  // paso del M0 en que se sustituye (docs/RUNTIME-NATIVO.md, 17.4)
};

class Guest {
public:
  Guest();
  Guest(const Guest&) = delete;
  Guest& operator=(const Guest&) = delete;

  // Carga el DOL y prepara la memoria baja y los registros como al salir del apploader.
  // `console_type` va a 0x8000002C (lo lee OSInit para "Console Type").
  bool load(const Disc& disc, uint32_t console_type, std::string& error);

  // Tipos de consola del IPL (enum ConsoleType de Dolphin, Boot_BS2Emu): el de desarrollo que
  // pone Dolphin, para comparar con ModernGekko durante el M0, y el de una consola de venta.
  static constexpr uint32_t kConsoleDevkit = 0x10000006u;
  static constexpr uint32_t kConsoleRetail = 0x00000003u;

  // Ejecuta el juego hasta que algo lo pare. No vuelve: la parada imprime el informe y termina
  // el proceso (red de seguridad, 17.1). `stop_requested` (cierre de la ventana) también para.
  [[noreturn]] void run();

  std::atomic<bool> stop_requested{false};

  // Memoria de la GameCube (big-endian). Solo MEM1 (0x80000000/0xC0000000 + 24 MiB).
  uint8_t* ptr(uint32_t address, uint32_t size);
  uint8_t read8(uint32_t address);
  uint16_t read16(uint32_t address);
  uint32_t read32(uint32_t address);
  void write8(uint32_t address, uint8_t value);
  void write16(uint32_t address, uint16_t value);
  void write32(uint32_t address, uint32_t value);
  void write64(uint32_t address, uint64_t value);

  // Informe de parada y fin del proceso.
  [[noreturn]] void stop(const std::string& reason);

  CPUState& cpu() { return ctx_; }
  // Cadena C de la memoria del juego (para OSReport y compañía).
  std::string read_cstr(uint32_t address, size_t max = 4096);
  // Llamada de nativo a código traducido (17.1): r3.. con los argumentos, lr centinela y
  // despacho hasta que vuelve. Conserva lr y pc de quien llamó a la sustitución. Devuelve r3.
  uint32_t call(uint32_t address, std::initializer_list<uint32_t> args = {});

  // ---- Alarmas (paso 4, docs/RUNTIME-NATIVO.md 17.10) ----
  // Hora del sistema del SDK: base de tiempo + desfase de 800030D8 (__OSGetSystemTime,
  // 80207080-80207094).
  uint64_t timebase_now() const;  // base de tiempo del juego: reloj del host a 40.5 MHz
  uint64_t system_time();
  // Cola nativa de alarmas, por hora de disparo (y orden de llegada si coinciden).
  void alarm_insert(uint32_t alarm, uint64_t fire, uint32_t handler);
  bool alarm_cancel(uint32_t alarm);
  void alarm_clear();
  // Despierta al hilo de la CPU si duerme en la espera del SDK (para avisos de otros hilos).
  void wake();

  // ---- Contextos y FPU (docs/RUNTIME-NATIVO.md 17.12) ----
  // Guarda la FPU en un OSContext como OSSaveFPUContext (80200B4C-80200C70): FPSAVED en state,
  // los 32 FPR, FPSCR y, con HID2[PSE], las parejas (ps0, ps1) en psf. Y la carga como
  // __OSLoadFPUContext, solo si el contexto tiene FPSAVED.
  void save_fpu(uint32_t context);
  void load_fpu(uint32_t context);
  // Una sustitución nativa que no vuelve a quien la llamó (OSLoadContext): pc nuevo.
  void native_jump(uint32_t pc) {
    ctx_.pc = pc;
    native_jumped_ = true;
  }

  // ---- Disco (paso 5, docs/RUNTIME-NATIVO.md 17.11) ----
  // Lectura en curso: el bloque queda en BUSY y los datos llegan con nod en el siguiente punto
  // seguro, donde se llama a su callback como haría la interrupción de DI.
  void dvd_submit(uint32_t block, uint32_t command, uint64_t disc_offset, uint32_t addr, uint32_t length,
                  uint32_t callback);
  // Igual, con datos que no salen del disco (respuesta de la orden INQUIRY).
  void dvd_submit_data(uint32_t block, uint32_t command, std::vector<uint8_t> data, uint32_t addr,
                       uint32_t callback);
  bool dvd_cancel(uint32_t block);  // la quita de la cola si aún no ha terminado
  bool dvd_busy() const { return !dvd_queue_.empty(); }
  bool dvd_log = true;  // una línea por lectura (para comparar con ModernGekko)

  // ---- ARAM (paso 8) ----
  // 16 MiB de ARAM en el host. ARStartDMA copia en el momento y el fin del DMA llega en el
  // siguiente punto seguro, donde se llama al callback de ARRegisterDMACallback (r13-20280) como
  // haría __ARHandler (80215190).
  static constexpr uint32_t kAramSize = 16u << 20;
  void ar_dma(uint32_t type, uint32_t main, uint32_t aram, uint32_t length);

  // ---- ROM del IPL (docs/RUNTIME-NATIVO.md, 17.16) ----
  // De la ROM solo existe la fuente ANSI que lee OSInitFont: 0x3000 bytes desde 0x1FCF00
  // (ReadFont, 80202B98-80202BA8), generados con una tipografía libre. Nada sale del IPL.
  static constexpr uint32_t kRomFontAnsi = 0x1FCF00, kRomFontAnsiSize = 0x3000;
  void set_rom_font_ansi(std::vector<uint8_t> font) { rom_font_ansi_ = std::move(font); }
  const std::vector<uint8_t>& rom_font_ansi() const { return rom_font_ansi_; }

  // ---- Audio mudo (paso 8) ----
  // AIStartDMA: desde el primero, la interrupción de DMA de AI llega cada 5 ms (640 bytes a
  // 32 kHz en estéreo de 16 bits) con el reloj del host. Aquí irá el mezclador nativo.
  void ai_dma_started();
  // Tarea del DSP sin DSP: lo que haría __DSPHandler (8021C8CC) al llegar el correo de la tarea
  // iniciada (0xDCD10000: init_cb) o el de cesión con la tarea afirmada (0xDCD10002: res_cb).
  // AIInitDMA: bloque que el DMA empieza a reproducir en la siguiente interrupción.
  void ai_set_dma(uint32_t addr, uint32_t length) {
    ai_dma_addr_ = addr;
    ai_dma_len_ = length;
  }
  AudioOut& audio_out() { return audio_out_; }
  // Memoria que lee y escribe el mezclador de AX.
  ax::Memory ax_memory();
  enum class DspEvent { kInit, kYield };
  void dsp_event(DspEvent event, uint32_t task);

  // ---- VI (docs/RUNTIME-NATIVO.md 17.14) ----
  // Al desenmascarar VIInit su interrupción: desde aquí el runtime entrega el retrazado vertical a 59,94 Hz.
  void vi_start();
  void report_vi_drift();

  // ---- Pausa del menú (docs/RUNTIME-NATIVO.md, 17.37) ----
  // Hilo principal: para el juego en el siguiente fotograma cerrado, con su reloj y el sonido, o lo deja seguir.
  void request_pause(bool pause);
  bool paused() const { return paused_.load(std::memory_order_acquire); }
  // Hilo del juego, con un fotograma recién cerrado: espera si hay una pausa pedida y la tarjeta no está ocupada.
  // Devuelve los ms que ha estado parado.
  double pause_point();

  // ---- Mandos (docs/RUNTIME-NATIVO.md 17.18) ----
  // Lo que lee PADRead (8021379C). El hilo principal lo deja con set_pads en cada vuelta de la
  // ventana (SDL y aurora solo se tocan ahí) y PADRead nativa se lleva una copia.
  struct Pad {
    uint16_t button = 0;
    int8_t stick_x = 0, stick_y = 0, substick_x = 0, substick_y = 0;
    uint8_t trigger_l = 0, trigger_r = 0, analog_a = 0, analog_b = 0;
    int8_t err = -1;  // PAD_ERR_NO_CONTROLLER
  };
  using Pads = std::array<Pad, 4>;
  void set_pads(const Pads& pads);
  // Estado para una llamada a PADRead: el del mando, más las pulsaciones del guion.
  Pads next_pads();
  // Vídeo del opening (17.39): cada cuadro, al terminar de convertirlo (DCFlushRangeNoSync, os.cpp).
  bool fix_video = true;
  VideoFields video_fields;
  std::array<uint32_t, 3> video_results{};  // por VideoFields::Result
  double video_ms = 0;

  // Vibración: la pide el juego (SISetCommand, si.cpp) y la aplica el hilo principal. Por canal, PAD_MOTOR_*.
  std::array<std::atomic<uint8_t>, 4> motors{};
  // Canales con mando en la última lectura (bit 0, el primero). Solo desde el hilo del juego.
  uint32_t pads_connected = 0;
  // Guion de pruebas: "N:BOTONES[:DURACIÓN],..." con N = número de llamada a PADRead (una por
  // fotograma del juego), botones unidos con + y duración en llamadas (6 por defecto).
  bool set_pad_script(const std::string& text, std::string& error);
  // Semilla del azar del juego (u16 en 804360C6), escrita en cada lectura del mando: con el mismo
  // guion sale la misma demo que en la referencia (tools/axprueba). 0 = sin tocar.
  uint16_t test_seed = 0;
  // --tiempos: una línea por fotograma del juego (de un PADRead al siguiente).
  bool time_frames_to(const std::string& path);
  void frame_mark();

  // Fichero con la SRAM de la consola (64 bytes: sonido estéreo o mono y poco más). Vacío: no se guarda.
  std::filesystem::path sram_path;

  // ---- Tarjeta de memoria (docs/RUNTIME-NATIVO.md 17.26) ----
  MemoryCard& card() { return card_; }
  // Bloque de control de CARD de una ranura (CARDGetResultCode, 8021E1B0-8021E1C0).
  static constexpr uint32_t card_control(uint32_t chan) { return 0x803F50E0u + chan * 272u; }
  // Orden de la tarjeta terminada: callback(canal, 0) en el siguiente punto seguro.
  void card_event(uint32_t callback, uint32_t chan) { card_events_.push_back({callback, chan}); }
  bool card_idle();   // sin orden pendiente ni operación del SDK en curso
  void sync_card();   // lleva los cambios a la carpeta y los apunta en el registro
  // Icono y ventanas de la tarjeta (sdk/cardui.cpp).
  CardUi card_ui;
  OptionUi option_ui;
  void watch_card_ui();  // una vez por fotograma, desde PADRead
  void apply_options();  // igual (sdk/option.cpp)
  void reopen_card();

  // --traza-tarjeta: una línea cada vez que cambia el estado de las ventanas de la tarjeta (cardui.cpp).
  bool card_trace = false;
  void trace_card();

  // --perfil: cada milisegundo, qué hilo del SDK corre y por dónde va (pc y lr del juego). Lee sin
  // cerrojos el estado del hilo del juego: vale para repartir el tiempo, no para depurar.
  void profile_to(const std::string& path);

  // Lo que enseña el OSD, una vez por fotograma. Lo escribe el hilo del juego y lo lee el principal.
  struct Live {
    std::atomic<double> work_ms{0}, sound_ms{0};
    std::atomic<uint64_t> cuts{0}, dropped{0};
  } live;

  // ---- Puente GX (paso 7, docs/RUNTIME-NATIVO.md 17.13) ----
  GxBridge& gx() { return gx_; }
  // DCInvalidateRange: si cae sobre el destino de una copia de EFB a textura, la CPU va a leer
  // esa copia (aviso: haría falta devolverla con GX_AURORA_READBACK_CAPTURE_COPIES).
  void check_copy_read(uint32_t addr, uint32_t size);

  // Opciones de prueba (main.cpp): sin dormir en la espera, y prueba de alarmas.
  bool idle_sleep = true;
  // --espera-activa: ms finales de cada espera de fotograma sin dormir; 100, ninguna espera duerme;
  // kSpinAuto, ninguna duerme mientras los fotogramas vengan cargados (busy_frames_).
  static constexpr double kSpinAuto = -1;
  double spin_wait_ms = 0;
  uint64_t fast_until = 0;  // --avance: sin esperas hasta ese fotograma
  std::string ax_test;      // --prueba-ax: efectos de sonido que se fuerzan (dolby, aux, itd, cambios)
  long clock_test_s = 0;    // --prueba-reloj: el reloj arranca como si llevara estos segundos en marcha
  bool alarm_test = false;
  bool dvd_test = false;
  bool fpu_test = false;

private:
  static u64 on_external_read(CPUState* cpu, u32 ea, u8 size);
  static void on_external_write(CPUState* cpu, u32 ea, u64 value, u8 size);
  static void* on_external_pointer(CPUState* cpu, u32 ea, u32 size);
  static void on_instruction_fallback(CPUState* cpu, u32 raw, u32 cia);
  static bool on_host_call(CPUState* cpu, u32 address);
  static u32 on_spr_read(CPUState* cpu, u16 spr, u32 cia);
  static void on_spr_write(CPUState* cpu, u16 spr, u32 value, u32 cia);
  static void on_cache_control(CPUState* cpu, u8 operation, u32 ea, u32 cia);
  static Guest& from(CPUState* cpu) { return *static_cast<Guest*>(cpu->external_user_data); }

  // Base de tiempo (TBL/TBU) a 40,5 MHz con el reloj del host (sin tiempo virtual, 17.1).
  void set_timebase(uint64_t value);

  const SdkHook* find_hook(uint32_t address) const {
    const uint32_t i = (address - kTextStart) / 4;
    return i < hook_index_.size() && hook_index_[i] != 0 ? hook_at(hook_index_[i] - 1) : nullptr;
  }
  static const SdkHook* hook_at(size_t i);
  void report_reserve(bool summary);
  uint32_t reserve_seen_ = 0;   // direcciones ya apuntadas
  uint32_t reserve_total_ = 0;  // entradas en la última consulta
  // Por instrucción del código del juego desde kTextStart: 1 + el gancho que empieza ahí, o 0. Se pregunta
  // varios miles de veces por fotograma.
  static constexpr uint32_t kTextStart = 0x80003100;
  std::vector<uint16_t> hook_index_;
  void dispatch_once();
  void step();

  // Punto seguro del bucle principal: alarmas vencidas, espera y retrasos del host.
  void service_events();
  void deliver_alarm(uint64_t now);
  void deliver_dvd();
  // `handler` 0: sin llamada. `wake_queue`: OSWakeupThread de esa cola al final del manejador.
  void deliver_interrupt(uint32_t handler, uint32_t a0, uint32_t a1, bool a1_is_context, uint32_t wake_queue = 0);
  void deliver_pe();
  void deliver_ar();
  void deliver_card();
  MemoryCard card_;
  std::deque<std::pair<uint32_t, uint32_t>> card_events_;
  uint64_t card_orders_ = 0;
  void fpu_unavailable();
  void system_call();
  uint64_t fpu_switches_ = 0;
  void deliver_ai();
  void deliver_dsp();
  bool ai_active_ = false;
  uint64_t ai_base_ = 0, ai_n_ = 0, ai_next_ = 0, ai_ticks_ = 0, ai_skipped_ = 0, ai_late_ = 0;
  uint32_t ai_dma_addr_ = 0, ai_dma_len_ = 0;
  AudioOut audio_out_;
  std::deque<std::pair<DspEvent, uint32_t>> dsp_events_;
  uint64_t dsp_delivered_ = 0;
  std::vector<uint8_t> aram_;
  std::vector<uint8_t> rom_font_ansi_;
  uint32_t ar_pending_ = 0;
  uint64_t ar_dmas_ = 0, ar_bytes_ = 0;
  void deliver_retrace();
  void report_vi();
  // Ejecuta `body` como manejador de interrupción: estado interrumpido en su contexto, contexto
  // de excepción, y __OSReschedule al final (17.10). `body` recibe el contexto interrumpido.
  template <typename F>
  void run_as_interrupt(F&& body, uint32_t wake_queue);
  void report_gx();
  void report_threads();
  void idle_wait(uint64_t now);
  // Trabajo por fotograma (media móvil) y si es bastante para no dormir en las esperas.
  void note_frame_work(std::chrono::steady_clock::time_point now);
  std::chrono::steady_clock::time_point work_mark_{};
  std::chrono::steady_clock::duration work_slept_{};
  double work_ms_ = 0;
  bool busy_frames_ = false;
  std::chrono::steady_clock::duration pe_spun_{};  // vueltas dadas esperando al fin de dibujo actual
  void run_alarm_test();
  void run_dvd_test();
  void run_fpu_test();
  void fpu_test_step();
  void fpu_set_pattern(int thread, int round);
  void fpu_check(int thread, int round);
  void report_alarms();

public:
  using NativeFn = void (*)(Guest&);

private:
  std::vector<NativeFn> natives_;
  bool native_jumped_ = false;  // sustitución nativa por gancho (mismo orden que la tabla)

  CPUState ctx_{};
  std::vector<uint8_t> ram_;
  GxBridge gx_{*this};
  std::vector<uint32_t> copy_reads_warned_;
  uint64_t pe_draw_done_ = 0, pe_tokens_ = 0;
  // Retrazado: próximo en base de tiempo; medidas con el reloj del host.
  bool vi_active_ = false;
  uint64_t vi_next_ = 0, vi_retraces_ = 0, vi_skipped_ = 0;
  uint64_t vi_base_ = 0, vi_field_ = 0;  // retrazado n = vi_base_ + n * campo
  std::chrono::steady_clock::time_point vi_last_, vi_first_;
  uint64_t vi_first_field_ = 0, vi_last_field_ = 0;
  double vi_late_sum_ = 0, vi_late_max_ = 0;
  double vi_interval_sum_ = 0, vi_interval_max_ = 0, vi_interval_min_ = 1e9;
  uint32_t spr_[1024]{};
  std::chrono::steady_clock::time_point tb_origin_;
  uint64_t tb_at_origin_ = 0;
  bool fast_ = false;  // solo pruebas (--avance)

  struct Alarm {
    uint32_t alarm, handler;
    uint64_t fire, order;
  };
  std::vector<Alarm> alarms_;  // ordenada por (fire, order)
  uint64_t alarm_order_ = 0;
  uint32_t pending_context_ = 0;  // contexto que retoma OSLoadContext tras __OSReschedule
  // Medidas: retraso de disparo en ticks, paradas del host y tiempo dormido.
  uint64_t alarms_fired_ = 0, late_sum_ = 0, late_max_ = 0, stalls_ = 0;
  std::chrono::steady_clock::duration stall_total_{}, slept_total_{};
  std::chrono::steady_clock::time_point last_service_;
  std::chrono::steady_clock::duration slept_since_service_{};
  std::atomic<bool> pause_requested_{false}, paused_{false};
  std::mutex pause_mutex_;
  std::condition_variable pause_cv_;
  uint64_t pauses_ = 0;
  std::chrono::steady_clock::duration pause_total_{};
  std::mutex wake_mutex_;
  std::condition_variable wake_cv_;
  bool wake_flag_ = false;
  // En Windows la espera usa un temporizador de alta resolución y un evento para los avisos: con
  // la variable de condición, el reloj del sistema (15,6 ms por defecto) redondea la espera.
  void* wait_timer_ = nullptr;
  void* wake_event_ = nullptr;
  // Prueba de alarmas.
  struct TestFire {
    uint32_t alarm;
    uint64_t fire, at;
  };
  std::vector<TestFire> test_fires_;
  struct DvdTestCall {
    uint32_t result, block;
    std::chrono::steady_clock::time_point at;
  };
  std::vector<DvdTestCall> dvd_test_calls_;
  int fpu_round_a_ = -1, fpu_round_b_ = -1;
  uint64_t fpu_alarms_ = 0, fpu_seen_b_ = 0, fpu_checks_ = 0, fpu_errors_ = 0;
  std::chrono::steady_clock::time_point fpu_started_;

  struct DvdRequest {
    uint32_t block, addr, length, callback;
    uint64_t offset;
    std::vector<uint8_t> data;  // si no está vacío, se entrega esto en vez de leer el disco
  };
  std::deque<DvdRequest> dvd_queue_;
  const Disc* disc_ = nullptr;
  uint64_t dvd_reads_ = 0, dvd_bytes_ = 0;

  struct PadPress {
    uint64_t first, last;
    uint16_t button;
    int8_t stick_x = 0, stick_y = 0, substick_x = 0, substick_y = 0;
  };
  std::mutex pad_mutex_;
  Pads pads_{};
  std::vector<PadPress> pad_script_;
  std::ofstream times_;
  struct FrameTimes {
    std::chrono::steady_clock::time_point at;
    std::chrono::steady_clock::duration slept{};
    uint64_t field = 0, ax = 0, dvd = 0;
    double gx_ms = 0, wait_ms = 0, ax_ms = 0, dvd_ms = 0, cpu_ms = 0, aurora_ms = 0, tail_ms = 0;
    uint32_t pipelines = 0;
    uint64_t cycles = 0, instructions = 0;
  } mark_;
  double ax_ms_ = 0, dvd_ms_ = 0;
  uint64_t pad_reads_ = 0;

  uint64_t dispatches_ = 0;
  std::chrono::steady_clock::time_point started_;
  std::vector<uint32_t> hook_calls_;  // llamadas por gancho, mismo orden que la tabla
  uint32_t last_hook_ = 0, last_hook_lr_ = 0, last_hook_sp_ = 0;
  const SdkHook* last_sdk_ = nullptr;
  uint32_t last_sdk_lr_ = 0;
};

}  // namespace gatcha
