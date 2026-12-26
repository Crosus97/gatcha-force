// Puente GX (paso 7 del M0, docs/RUNTIME-NATIVO.md 17.13).
//
// El juego escribe sus órdenes de GX en la FIFO (0xCC008000) con la CPU. El runtime las recibe
// como escrituras de hardware (Guest::on_external_write) y las junta aquí. El puente:
// - corta el flujo por órdenes enteras: necesita saber cuánto ocupa cada una, así que sigue los
//   registros de formato de vértices de CP (VCD y VAT);
// - pasa a aurora las órdenes tal cual (su procesador acepta la FIFO de GameCube), salvo las que
//   llevan direcciones de la GameCube: las bases de arrays, las imágenes de textura, las paletas,
//   las display lists y el destino de las copias de EFB se traducen a las órdenes propias de
//   aurora (GX_AURORA) con punteros a la RAM del juego;
// - anota lo que en la consola harían las interrupciones de PE (fin de dibujo y token), para que
//   el runtime haga en el juego lo mismo que sus manejadores;
// - cierra un fotograma en cada copia de la EFB a la pantalla (XFB) y lo deja en una cola para el
//   hilo principal, que es el que habla con aurora.
#pragma once

#include <array>
#include <chrono>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace gatcha {

class Guest;

class GxBridge {
public:
  explicit GxBridge(Guest& g) : g_(g) {}

  // Hilo de la CPU: una escritura en la FIFO (1, 2, 4 u 8 bytes, big-endian).
  void write(uint64_t value, unsigned size);
  // Hilo de la CPU: procesa lo capturado (órdenes enteras).
  void process();

  // Sucesos de PE para el juego (hilo de la CPU): fin de dibujo y tokens, en orden.
  struct PeEvent {
    bool draw_done;
    uint16_t token;
    uint64_t frame;  // fotogramas cerrados antes del suceso
  };
  std::deque<PeEvent> pe_events;
  // El primero se puede entregar: aurora ya ha leído de la RAM los fotogramas anteriores. Antes, el
  // juego podría cambiar vértices o texturas que aún no se han copiado.
  bool pe_ready() const { return !pe_events.empty() && consumed_.load(std::memory_order_acquire) >= pe_events.front().frame; }
  uint64_t early_done = 0;  // fines de dibujo con dibujos del fotograma sin cerrar

  // Órdenes para aurora. Un fotograma llega en trozos, mientras el juego aún lo dibuja, para que
  // aurora vaya leyendo a la vez, como la GPU de la consola; el último lleva `last`.
  struct Piece {
    std::vector<uint8_t> data;
    bool last = true;
    std::chrono::steady_clock::time_point closed{};  // en el último, cuándo se cerró el fotograma
  };
  // Hilo principal: saca el siguiente trozo. Espera como mucho `wait`.
  bool take_piece(Piece& out, std::chrono::milliseconds wait);
  // Hilo principal: aurora ya ha leído la RAM del fotograma entero (`ms`, lo que ha trabajado el hilo
  // principal en él; `closed`, cuándo lo cerró el juego).
  void frame_consumed(double ms, std::chrono::steady_clock::time_point closed);
  bool stream = true;  // false: el fotograma se envía entero al cerrarse (--gx-entero, para comparar)

  // Destinos de copias de EFB a textura en la RAM (para avisar si la CPU los lee).
  struct CopyDest {
    uint32_t addr, size;
    uint64_t frame;
  };
  const std::vector<CopyDest>& copy_dests() const { return copy_dests_; }

  // Medidas por fotograma.
  struct FrameStats {
    uint64_t writes = 0, bytes = 0, out_bytes = 0, draws = 0;
    uint64_t array_bytes = 0;  // arrays de vértices que aurora copia a su búfer de 8 MiB
    double process_ms = 0;
  };
  std::vector<FrameStats> stats;  // un elemento por fotograma cerrado
  uint64_t frames_closed() const { return closed_; }
  std::atomic<double> aurora_ms_sum{0}, aurora_ms_max{0};  // proceso de aurora por fotograma
  std::atomic<double> tail_ms_sum{0};  // del cierre del fotograma a que aurora lo ha leído
  std::atomic<uint32_t> pipelines{0};  // shaders creados por aurora, acumulado (--tiempos)
  double busy_ms = 0;  // traducción de las órdenes, acumulado (--tiempos)
  double total_wait_ms = 0;  // espera del juego al hilo principal con la cola llena

  // Volcado de las primeras FIFO (capturada y traducida) a un directorio, para revisarlas.
  std::string dump_dir;
  int dump_frames = 0;

private:
  Guest& g_;

  // Lo capturado y aún no procesado.
  std::vector<uint8_t> in_;
  size_t in_pos_ = 0;
  // Fotograma en curso (traducido) y fotogramas completos.
  std::vector<uint8_t> out_, raw_frame_;
  static constexpr size_t kMaxQueued = 3;  // fotogramas cerrados en cola
  static constexpr size_t kPieceBytes = 16 * 1024;
  size_t frames_waiting_ = 0;  // trozos `last` en la cola
  size_t sent_bytes_ = 0;      // de este fotograma, en trozos ya enviados
  std::mutex frames_mutex_;
  std::condition_variable frames_cv_, ready_cv_;
  std::atomic<uint64_t> consumed_{0};
  double waited_ms_ = 0;
  std::deque<Piece> pieces_;
  void push_piece(bool last);
  uint64_t closed_ = 0;
  FrameStats cur_;

  // Estado que hace falta seguir (registros de CP y BP).
  std::array<uint32_t, 256> bp_{};
  uint32_t bp_mask_ = 0xFFFFFF;
  // Viewport de XF (0x101A-0x101F) tal como lo escribe el juego, para volver a mandarlo a aurora
  // con el origen corregido cuando cambia el desplazamiento del scissor (BP 0x59).
  std::array<uint32_t, 6> xf_viewport_{};
  uint32_t xf_viewport_valid_ = 0;  // bit i: palabra 0x101A + i escrita
  uint32_t vcd_lo_ = 0, vcd_hi_ = 0;
  std::array<uint32_t, 8> vat_a_{}, vat_b_{}, vat_c_{};
  std::array<uint32_t, 16> array_base_{}, array_stride_{};
  std::array<uint32_t, 16> array_sent_size_{};  // tamaño ya enviado a aurora para esa base
  std::array<bool, 16> array_sent_{};
  std::array<uint64_t, 16> array_counted_{};  // último fotograma (+1) que lo cuenta en array_bytes
  std::array<uint32_t, 8> tex_image0_{}, tex_image3_{}, tex_tlut_{}, tex_mode0_{}, tex_mode1_{};
  std::array<bool, 8> tex_dirty_{};
  uint32_t tlut_load_addr_ = 0;
  // TLUT cargadas en TMEM: dirección de TMEM (en unidades de 512 bytes) → dirección y entradas.
  struct TlutLoad {
    uint32_t tmem, addr, entries;
  };
  std::vector<TlutLoad> tlut_loads_;
  uint32_t copy_dest_ = 0, copy_src_size_ = 0, copy_stride_ = 0;
  std::vector<CopyDest> copy_dests_;

  void emit_xf_viewport();
  uint32_t viewport_origin_fix(unsigned word, uint32_t bits) const;

  // Una orden: devuelve los bytes que ocupa, o 0 si aún no está entera. `dl` = dentro de una
  // display list (no se anidan).
  size_t command(const uint8_t* p, size_t avail, bool dl);
  void call_display_list(uint32_t addr, uint32_t size);
  size_t vertex_size(unsigned vat) const;
  void before_draw(const uint8_t* p, unsigned vat, unsigned count);
  void send_array(unsigned idx, uint32_t size);
  void send_textures();
  void close_frame();
  void emit(const uint8_t* p, size_t n) { out_.insert(out_.end(), p, p + n); }
  void emit_u8(uint8_t v) { out_.push_back(v); }
  void emit_u16(uint16_t v);
  void emit_u32(uint32_t v);
  void emit_u64(uint64_t v);
  void emit_aurora(uint16_t sub);
  [[noreturn]] void fail(const std::string& why, const uint8_t* p, size_t avail);
};

}  // namespace gatcha
