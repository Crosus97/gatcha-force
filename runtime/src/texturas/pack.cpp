#include "texturas/pack.hpp"

#include <chrono>
#include <cstdio>

namespace gatcha::hd {

void Pack::open(const std::filesystem::path& folder, uint64_t disc_id) {
  folder_ = folder;
  disc_id_ = disc_id;
  refresh();
}

void Pack::enable(bool on) {
  if (on == enabled_ || (on && !info_.complete))
    return;
  const auto start = std::chrono::steady_clock::now();
  if (on) {
    group_ = aurora::texture::load_replacement_directory(folder_);
  } else {
    aurora::texture::unregister_replacements(group_);
    group_ = {};
  }
  enabled_ = on;
  std::printf("[texturas] %s: %zu ficheros, %.1f ms\n", on ? "puestas" : "quitadas", group_.registrations.size(),
              std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
  std::fflush(stdout);
}

void Pack::report() {
  if (!enabled_)
    return;
  const auto s = aurora::texture::replacement_cache_stats();
  if (s.bytes == reported_)
    return;
  reported_ = s.bytes;
  std::printf("[texturas] %zu en memoria, %.1f MB, %llu descartadas, %zu con error; tardan %.0f ms de media y %.0f como mucho\n", s.textures,
              double(s.bytes) / 1e6, (unsigned long long)s.evictions, s.failed, s.loads ? s.load_ms / double(s.loads) : 0, s.load_max_ms);
  std::fflush(stdout);
}

}  // namespace gatcha::hd
