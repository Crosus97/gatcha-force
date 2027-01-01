#include "osd.hpp"

#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <ctime>
#include <vector>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <sys/resource.h>
#endif

namespace fs = std::filesystem;

namespace gatcha {
namespace {

// Tiempo ocupado y total de todos los núcleos, en unidades cualesquiera.
bool system_times(uint64_t& busy, uint64_t& total) {
#if defined(_WIN32)
  FILETIME idle, kernel, user;
  if (!GetSystemTimes(&idle, &kernel, &user))
    return false;
  const auto v = [](FILETIME f) { return uint64_t(f.dwHighDateTime) << 32 | f.dwLowDateTime; };
  total = v(kernel) + v(user);  // el del núcleo incluye el ocioso
  busy = total - v(idle);
  return true;
#else
  std::ifstream f("/proc/stat");
  std::string cpu;
  uint64_t t[8]{};
  if (!(f >> cpu >> t[0] >> t[1] >> t[2] >> t[3] >> t[4] >> t[5] >> t[6] >> t[7]))
    return false;
  total = 0;
  for (const uint64_t x : t)
    total += x;
  busy = total - t[3] - t[4];  // ocioso y espera de disco
  return true;
#endif
}

double process_seconds() {
#if defined(_WIN32)
  FILETIME c, e, k, u;
  GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u);
  const auto v = [](FILETIME f) { return double(uint64_t(f.dwHighDateTime) << 32 | f.dwLowDateTime) / 1e7; };
  return v(k) + v(u);
#else
  rusage r{};
  getrusage(RUSAGE_SELF, &r);
  return double(r.ru_utime.tv_sec + r.ru_stime.tv_sec) + double(r.ru_utime.tv_usec + r.ru_stime.tv_usec) / 1e6;
#endif
}

// Frecuencia del núcleo más rápido. Solo Linux: en Windows no hay una lectura fiable sin permisos.
double max_ghz() {
#if defined(__linux__)
  double best = 0;
  for (int i = 0; i < 256; ++i) {
    std::ifstream f("/sys/devices/system/cpu/cpu" + std::to_string(i) + "/cpufreq/scaling_cur_freq");
    double khz = 0;
    if (!(f >> khz))
      break;
    best = std::max(best, khz / 1e6);
  }
  return best;
#else
  return 0;
#endif
}

std::string date_text(const char* format) {
  const std::time_t t = std::time(nullptr);
  std::tm tm{};
#if defined(_WIN32)
  localtime_s(&tm, &t);
#else
  localtime_r(&t, &tm);
#endif
  char text[40];
  std::strftime(text, sizeof text, format, &tm);
  return text;
}

}  // namespace

bool Osd::log_to(const fs::path& folder) {
  std::error_code ec;
  fs::create_directories(folder, ec);
  std::vector<fs::path> old;
  for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
    const std::string name = it->path().filename().string();
    if (name.starts_with("registro-") && name.ends_with(".csv"))
      old.push_back(it->path());
  }
  std::sort(old.begin(), old.end());  // la fecha va en el nombre
  for (size_t i = 0; i + 9 < old.size(); ++i)
    fs::remove(old[i], ec);
  return log_file(folder / ("registro-" + date_text("%Y%m%d-%H%M%S") + ".csv"));
}

bool Osd::log_file(const fs::path& file) {
  log_.open(file);
  log_ << "hora,fps,ms_max,juego_ms,juego_max,dibujo_ms,dibujo_max,shaders,sonido_min_ms,cortes,tirados,"
          "cpu_equipo,cpu_juego,ghz,tirones,causa\n";
  return bool(log_.flush());
}

void Osd::sample_cpu(double elapsed_s) {
  uint64_t busy = 0, total = 0;
  if (system_times(busy, total)) {
    if (system_total_ != 0 && total > system_total_)
      cpu_system_ = 100.0 * double(busy - system_busy_) / double(total - system_total_);
    system_busy_ = busy;
    system_total_ = total;
  }
  const double p = process_seconds();
  if (process_s_ > 0 && elapsed_s > 0)
    cpu_process_ = 100.0 * (p - process_s_) / elapsed_s;
  process_s_ = p;
  ghz_ = max_ghz();
}

void Osd::frame(double aurora_ms, uint32_t pipelines, const OsdGame& game) {
  const auto now = Clock::now();
  const uint32_t shaders = pipelines - pipelines_;
  pipelines_ = pipelines;
  if (last_.time_since_epoch().count() == 0) {
    last_ = second_start_ = now;
    game_ = game;
    sample_cpu(0);
    return;
  }
  const double ms = std::chrono::duration<double, std::milli>(now - last_).count();
  last_ = now;
  game_ = game;
  history_[head_] = float(ms);
  head_ = (head_ + 1) % kHistory;

  ++now_.frames;
  now_.shaders += shaders;
  now_.ms += ms;
  now_.ms_max = std::max(now_.ms_max, ms);
  now_.work += game.work_ms;
  now_.work_max = std::max(now_.work_max, game.work_ms);
  now_.aurora += aurora_ms;
  now_.aurora_max = std::max(now_.aurora_max, aurora_ms);
  now_.sound_min = std::min(now_.sound_min, game.sound_ms);

  // Tirón: un fotograma bastante más largo que los de antes (el juego puede ir a 60 o a 30).
  if (ms > std::max(25.0, 1.6 * average_ms_)) {
    ++now_.hitches;
    hitch_ms_ = ms;
    hitch_at_ = now;
    hitch_cause_ = shaders > 0          ? "shaders nuevos"
                   : cpu_system_ > 90   ? "equipo ocupado"
                   : aurora_ms > ms / 2 ? "dibujo"
                   : game.work_ms > ms / 2 ? "juego"
                                           : "otra";
    now_.cause = hitch_cause_;
  }
  average_ms_ += (std::min(ms, 50.0) - average_ms_) / 30;
  if (now - second_start_ >= std::chrono::seconds(1))
    second(now);
}

void Osd::resume() {
  if (last_.time_since_epoch().count() == 0)
    return;
  const auto now = Clock::now();
  second_start_ += now - last_;
  last_ = now;
}

void Osd::second(Clock::time_point now) {
  const double elapsed = std::chrono::duration<double>(now - second_start_).count();
  second_start_ = now;
  sample_cpu(elapsed);
  shown_ = now_;
  now_ = {};
  if (!log_.is_open())
    return;
  const double n = double(shown_.frames);
  char line[256];
  std::snprintf(line, sizeof line, "%s,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%u,%.1f,%llu,%llu,%.0f,%.0f,%.2f,%u,%s\n",
                date_text("%H:%M:%S").c_str(), 1000.0 * n / shown_.ms, shown_.ms_max, shown_.work / n, shown_.work_max,
                shown_.aurora / n, shown_.aurora_max, shown_.shaders, shown_.sound_min,
                static_cast<unsigned long long>(game_.cuts), static_cast<unsigned long long>(game_.dropped),
                cpu_system_, cpu_process_, ghz_, shown_.hitches, shown_.cause.c_str());
  log_ << line << std::flush;
}

void draw_pipeline_notice(ImDrawList& list, float width, float height, float phase) {
  static constexpr const char* kText = "Preparando gr\xC3\xA1" "ficos";
  const float scale = std::max(1.0f, height / 720.0f);
  const float size = 13 * scale, radius = 6 * scale, pad = 7 * scale, margin = 10 * scale;
  ImFont* font = ImGui::GetFont();
  const ImVec2 text = font->CalcTextSizeA(size, FLT_MAX, 0, kText);
  const ImVec2 max{width - margin, height - margin};
  const ImVec2 min{max.x - text.x - 2 * radius - 3 * pad, max.y - std::max(text.y, 2 * radius) - 2 * pad};
  list.AddRectFilled(min, max, IM_COL32(0, 0, 0, 165), 5 * scale);
  const ImVec2 center{min.x + pad + radius, (min.y + max.y) / 2};
  constexpr float kTurn = 6.2831853f;
  list.PathArcTo(center, radius, kTurn * phase, kTurn * (phase + 0.72f), 24);
  list.PathStroke(IM_COL32(255, 255, 255, 235), 0, 2 * scale);
  list.AddText(font, size, {center.x + radius + pad, center.y - text.y / 2}, IM_COL32(255, 255, 255, 235), kText);
}

double Osd::fps() const { return shown_.ms > 0 ? 1000.0 * std::max(1.0, double(shown_.frames)) / shown_.ms : 0.0; }

void Osd::draw_fps(ImFont* font) const {
  if (visible || shown_.ms <= 0)  // hasta el primer segundo no hay cifra
    return;
  const float scale = std::max(1.0f, ImGui::GetIO().DisplaySize.y / 720.0f), size = 22 * scale;
  char text[16];
  std::snprintf(text, sizeof text, "%.0f FPS", fps());
  ImDrawList& list = *ImGui::GetBackgroundDrawList();
  if (!font)
    font = ImGui::GetFont();
  list.AddText(font, size, {12 * scale, 10 * scale}, IM_COL32(0, 0, 0, 255), text);
  list.AddText(font, size, {10 * scale, 8 * scale}, IM_COL32(39, 227, 60, 255), text);
}

void Osd::draw() const {
  if (!visible)
    return;
  const float scale = std::max(1.0f, ImGui::GetIO().DisplaySize.y / 720.0f);
  ImGui::SetNextWindowPos({8 * scale, 8 * scale});
  ImGui::SetNextWindowBgAlpha(0.65f);
  ImGui::Begin("Rendimiento", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize |
                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
  ImGui::SetWindowFontScale(scale);
  const Sum& s = shown_;
  const double n = std::max(1.0, double(s.frames));
  ImGui::Text("%5.1f FPS   peor %.0f ms", fps(), s.ms_max);
  ImGui::PlotLines("##ms", history_.data(), int(kHistory), int(head_), nullptr, 0.0f, 66.7f, {260 * scale, 44 * scale});
  ImGui::Text("Juego  %4.1f ms   Dibujo %4.1f ms", s.work / n, s.aurora / n);
  ImGui::Text("Shaders nuevos %u (total %u)", s.shaders, pipelines_);
  ImGui::Text("Sonido %3.0f ms   Cortes %llu", game_.sound_ms, static_cast<unsigned long long>(game_.cuts + game_.dropped));
  if (ghz_ > 0)
    ImGui::Text("CPU    equipo %.0f %%   %.2f GHz", cpu_system_, ghz_);
  else
    ImGui::Text("CPU    equipo %.0f %%", cpu_system_);
  if (hitch_ms_ > 0)
    ImGui::Text("Tir\xC3\xB3n  %.0f ms, hace %.0f s: %s", hitch_ms_,
                std::chrono::duration<double>(Clock::now() - hitch_at_).count(), hitch_cause_.c_str());
  ImGui::End();
}

}  // namespace gatcha
