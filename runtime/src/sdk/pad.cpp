// Mandos (docs/RUNTIME-NATIVO.md, 17.18): PADRead nativa. El resto de PAD se queda traducido; ve
// SI sin dispositivos (si.cpp) y no toca hardware.
#include "sdk.hpp"

#include "../guest.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string_view>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <linux/perf_event.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#endif

namespace gatcha {

// CPU gastada por este hilo. Si en un fotograma es mucho menor que el tiempo ocupado, el sistema
// tenía el hilo parado (otro programa, una espera) y no era trabajo del juego. En Windows solo
// avanza a saltos de unos 15,6 ms.
static double thread_cpu_ms() {
#ifdef _WIN32
  FILETIME created, exited, kernel, user;
  if (!GetThreadTimes(GetCurrentThread(), &created, &exited, &kernel, &user))
    return 0;
  const auto ticks = [](const FILETIME& t) { return double(uint64_t(t.dwHighDateTime) << 32 | t.dwLowDateTime); };
  return (ticks(kernel) + ticks(user)) / 1e4;
#else
  timespec t{};
  clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
  return double(t.tv_sec) * 1e3 + double(t.tv_nsec) / 1e6;
#endif
}

void Guest::set_pads(const Pads& pads) {
  std::lock_guard lock(pad_mutex_);
  pads_ = pads;
}

// Ciclos e instrucciones de usuario de este hilo (contadores del procesador, solo Linux; 0 si no
// hay). A diferencia de los ms, no dependen de la frecuencia a la que vaya la CPU.
static uint64_t thread_counter([[maybe_unused]] int which) {
#ifdef __linux__
  static thread_local int fd[2] = {-2, -2};
  if (fd[which] == -2) {
    perf_event_attr a{};
    a.type = PERF_TYPE_HARDWARE;
    a.size = sizeof a;
    a.config = which == 0 ? PERF_COUNT_HW_CPU_CYCLES : PERF_COUNT_HW_INSTRUCTIONS;
    a.exclude_kernel = 1;
    a.exclude_hv = 1;
    fd[which] = int(syscall(SYS_perf_event_open, &a, 0, -1, -1, 0));
  }
  uint64_t v = 0;
  return fd[which] >= 0 && read(fd[which], &v, sizeof v) == ssize_t(sizeof v) ? v : 0;
#else
  return 0;
#endif
}

bool Guest::time_frames_to(const std::string& path) {
  times_.open(path);
  times_ << "lectura,ms,campos,ocupado,dormido,gx,espera_ventana,ax,ciclos_ax,lecturas_disco,ms_disco,cpu_hilo,aurora,cierre_a_leido,shaders,ciclos,instrucciones\n";
  return times_.is_open();
}

void Guest::frame_mark() {
  if (!times_.is_open())
    return;
  using Ms = std::chrono::duration<double, std::milli>;
  const FrameTimes now{std::chrono::steady_clock::now(), slept_total_, vi_retraces_, dsp_delivered_, dvd_reads_,
                       gx_.busy_ms, gx_.total_wait_ms, ax_ms_, dvd_ms_, thread_cpu_ms(),
                       gx_.aurora_ms_sum, gx_.tail_ms_sum, gx_.pipelines, thread_counter(0), thread_counter(1)};
  if (mark_.at.time_since_epoch().count() != 0) {
    const double total = Ms(now.at - mark_.at).count(), slept = Ms(now.slept - mark_.slept).count();
    const double wait = now.wait_ms - mark_.wait_ms;
    times_ << pad_reads_ << ',' << total << ',' << now.field - mark_.field << ',' << total - slept - wait << ','
           << slept << ',' << now.gx_ms - mark_.gx_ms << ',' << wait << ',' << now.ax_ms - mark_.ax_ms << ','
           << now.ax - mark_.ax << ',' << now.dvd - mark_.dvd << ',' << now.dvd_ms - mark_.dvd_ms << ','
           << now.cpu_ms - mark_.cpu_ms << ',' << now.aurora_ms - mark_.aurora_ms << ',' << now.tail_ms - mark_.tail_ms << ','
           << now.pipelines - mark_.pipelines << ',' << now.cycles - mark_.cycles << ','
           << now.instructions - mark_.instructions << '\n';
  }
  mark_ = now;
}

Guest::Pads Guest::next_pads() {
  Pads pads;
  {
    std::lock_guard lock(pad_mutex_);
    pads = pads_;
  }
  const uint64_t n = ++pad_reads_;
  note_frame_work(std::chrono::steady_clock::now());
  frame_mark();
  watch_card_ui();
  if (card_trace)
    trace_card();
  if (test_seed != 0)
    write16(0x804360C6u, test_seed);
  if (!pad_script_.empty() && pads[0].err != 0)
    pads[0] = Pad{.err = 0};  // con guion, el puerto 0 siempre tiene mando
  for (const PadPress& p : pad_script_) {
    if (n == p.first) {
      std::printf("[pad] guion: botones %04X en la lectura %llu\n", p.button, static_cast<unsigned long long>(n));
      std::fflush(stdout);
    }
    if (n >= p.first && n <= p.last) {
      Pad& pad = pads[0];
      pad.button |= p.button;
      if (p.button & 0x0040)  // con el gatillo hasta el fondo, como en el mando
        pad.trigger_l = 255;
      if (p.button & 0x0020)
        pad.trigger_r = 255;
      if (p.stick_x | p.stick_y)
        pad.stick_x = p.stick_x, pad.stick_y = p.stick_y;
      if (p.substick_x | p.substick_y)
        pad.substick_x = p.substick_x, pad.substick_y = p.substick_y;
    }
  }
  return pads;
}

bool Guest::set_pad_script(const std::string& text, std::string& error) {
  // Bits de PADStatus.button (pad.h).
  static constexpr struct {
    std::string_view name;
    uint16_t bit;
  } kButtons[] = {{"LEFT", 0x0001}, {"RIGHT", 0x0002}, {"DOWN", 0x0004}, {"UP", 0x0008},
                  {"Z", 0x0010},    {"R", 0x0020},     {"L", 0x0040},    {"A", 0x0100},
                  {"B", 0x0200},    {"X", 0x0400},     {"Y", 0x0800},    {"START", 0x1000}};
  // Palancas al tope: S, la principal, y C, la amarilla.
  static constexpr struct {
    std::string_view name;
    int8_t x, y;
    bool c;
  } kSticks[] = {{"SU", 0, 72, false}, {"SD", 0, -72, false}, {"SL", -72, 0, false}, {"SR", 72, 0, false},
                 {"CU", 0, 59, true},  {"CD", 0, -59, true},  {"CL", -59, 0, true},  {"CR", 59, 0, true}};
  pad_script_.clear();
  size_t pos = 0;
  while (pos < text.size()) {
    const size_t end = std::min(text.find(',', pos), text.size());
    const std::string item = text.substr(pos, end - pos);
    pos = end + 1;
    const auto bad = [&] {
      error = "--guion: se esperaba N:BOTONES[:DURACIÓN]: " + item;
      return false;
    };
    char* p = nullptr;
    const unsigned long long first = std::strtoull(item.c_str(), &p, 10);
    if (first == 0 || *p != ':')
      return bad();
    const size_t names = size_t(p + 1 - item.c_str());
    const size_t colon = std::min(item.find(':', names), item.size());
    unsigned long long length = 6;
    if (colon < item.size()) {
      length = std::strtoull(item.c_str() + colon + 1, &p, 10);
      if (length == 0 || *p != '\0')
        return bad();
    }
    PadPress press{first, first + length - 1, 0};
    for (size_t b = names; b <= colon;) {
      const size_t e = std::min(item.find('+', b), colon);
      const std::string_view name = std::string_view(item).substr(b, e - b);
      const auto* found = std::find_if(std::begin(kButtons), std::end(kButtons),
                                       [&](const auto& k) { return k.name == name; });
      const auto* stick = std::find_if(std::begin(kSticks), std::end(kSticks), [&](const auto& k) { return k.name == name; });
      if (found != std::end(kButtons)) {
        press.button |= found->bit;
      } else if (stick != std::end(kSticks)) {
        (stick->c ? press.substick_x : press.stick_x) = int8_t((stick->c ? press.substick_x : press.stick_x) + stick->x);
        (stick->c ? press.substick_y : press.stick_y) = int8_t((stick->c ? press.substick_y : press.stick_y) + stick->y);
      } else {
        return bad();
      }
      b = e + 1;
    }
    pad_script_.push_back(press);
  }
  return true;
}

namespace sdk {
namespace {

// u32 PADRead(PADStatus* status) — 8021379C. Por canal, 12 bytes: botones (sin el bit 0x80,
// 80213B08-80213B10), palancas, gatillos, analógicos y err (0x0A). Con error, los 10 primeros
// bytes a 0 (802138B4-802138C8 y sus copias); el byte 0x0B no se toca. Devuelve la máscara de
// canales con motor (80213A34-80213A40); el juego no la mira (8010D4D0 pisa r3).
// PADControlMotor (80213B48) se queda traducida y necesita dos cosas: el canal en la máscara de canales
// activos (r13-20380, 80213B70-80213B80), que se pone aquí, y su tipo de mando (SIGetType, si.cpp).
void PADRead(Guest& g) {
  auto& c = g.cpu();
  const uint32_t status = c.gpr[3];
  const Guest::Pads pads = g.next_pads();
  g.apply_options();
  uint32_t enabled = 0;
  g.pads_connected = 0;
  for (uint32_t i = 0; i < 4; ++i) {
    const Guest::Pad p = pads[i].err == 0 ? pads[i] : Guest::Pad{.err = pads[i].err};
    if (p.err == 0) {
      enabled |= 0x80000000u >> i;
      g.pads_connected |= 1u << i;
    } else {
      g.motors[i].store(0, std::memory_order_relaxed);  // PAD_MOTOR_STOP
    }
    const uint32_t a = status + i * 12u;
    g.write16(a, uint16_t(p.button & ~0x0080u));
    g.write8(a + 2, uint8_t(p.stick_x));
    g.write8(a + 3, uint8_t(p.stick_y));
    g.write8(a + 4, uint8_t(p.substick_x));
    g.write8(a + 5, uint8_t(p.substick_y));
    g.write8(a + 6, p.trigger_l);
    g.write8(a + 7, p.trigger_r);
    g.write8(a + 8, p.analog_a);
    g.write8(a + 9, p.analog_b);
    g.write8(a + 10, uint8_t(p.err));
  }
  g.write32(c.gpr[13] - 20380u, enabled);
  c.gpr[3] = enabled;
}

constexpr Native kNatives[] = {
    {"PADRead", &PADRead},
};

}  // namespace

std::span<const Native> pad_natives() { return kNatives; }

}  // namespace sdk
}  // namespace gatcha
