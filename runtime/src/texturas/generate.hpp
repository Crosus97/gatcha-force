// Genera las texturas HD (docs/TEXTURAS-HD.md, fase 2): cada una pasa por una red de ncnn con Vulkan, se corrige el
// color, se comprueba, se comprime en BC7 con mipmaps y se guarda como DDS con el nombre de Dolphin.
#pragma once

#include "texturas/extract.hpp"

#include <atomic>
#include <filesystem>
#include <functional>
#include <string>

namespace gatcha::hd {

enum class Model { Mix, Pbrify };  // Mezcla: Real-CUGAN para lo dibujado y PBRify para cielos y grano

struct Options {
  std::filesystem::path out;     // carpeta del paquete
  std::filesystem::path models;  // runtime/modelos
  Model model = Model::Mix;
  unsigned scale = 4;            // 2 o 4
  unsigned threads = 0;          // 0: los del equipo
  int gpu = -1;                  // -1: la mejor
  size_t limit = 0;              // 0: todas (pruebas)
  bool keep_raw = false;         // guarda además .rgba x4 sin comprimir (pruebas)
};

struct Result {
  size_t total = 0, made = 0, reused = 0, original = 0;  // original: no pasó la comprobación y se deja como está
  double seconds = 0;
  uint64_t bytes = 0;
  uint64_t missing_mb = 0;  // con Status::NoSpace
};

enum class Status { Ok, Cancelled, NoGpu, NoSpace, Failed };

// `progress(hechas, total)`; `cancel` se consulta entre texturas. Se puede repetir: sigue donde se quedó.
Status generate(const std::vector<Texture>& textures, uint64_t disc_id, const Options& options, const std::atomic<bool>& cancel,
                const std::function<void(size_t, size_t)>& progress, Result& result, std::string& error);

// Qué red le toca con la mezcla: true, PBRify. Público para las pruebas.
bool prefers_pbrify(const Texture& texture, const std::vector<uint8_t>& rgba);

}  // namespace gatcha::hd
