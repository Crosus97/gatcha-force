#include "texturas/generate.hpp"
#include "texturas/manifest.hpp"

#include "bc7decomp.h"
#include "bc7enc.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <deque>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <thread>

#include <datareader.h>
#include <gpu.h>
#include <net.h>
#include <xxhash.h>

namespace fs = std::filesystem;

namespace gatcha::hd {
namespace {

constexpr int kPad = 8;       // texels de alrededor que ve la red, para que no queden costuras
constexpr int kCuganPad = 19; // lo que recorta Real-CUGAN x4 por cada lado
constexpr float kMaxError = 16, kMaxTint = 6;
constexpr double kMaxCompression = 12;  // RMS de BC7 respecto a lo generado; en las medidas, 4,7 como mucho

struct Image {
  int w = 0, h = 0;
  std::vector<float> rgb;  // 0..255, entrelazado
  std::vector<uint8_t> alpha;
};

std::string hex(uint64_t v) {
  char s[17];
  std::snprintf(s, sizeof s, "%016llx", (unsigned long long)v);
  return s;
}

bool read_file(const fs::path& path, std::vector<uint8_t>& out) {
  std::ifstream f(path, std::ios::binary | std::ios::ate);
  if (!f)
    return false;
  out.resize(size_t(f.tellg()));
  f.seekg(0);
  f.read(reinterpret_cast<char*>(out.data()), std::streamsize(out.size()));
  return bool(f);
}

int edge(int v, int n, uint8_t wrap) { return wrap == 1 ? ((v % n) + n) % n : std::clamp(v, 0, n - 1); }

class Network {
public:
  bool load(const fs::path& models, const char* name, int gpu, bool cugan, std::string& error) {
    cugan_ = cugan;
    net_.opt.use_vulkan_compute = true;
    net_.set_vulkan_device(gpu);
    std::vector<uint8_t> param;
    // De memoria: así valen las rutas con tildes en Windows.
    if (!read_file(models / (std::string(name) + ".param"), param) || !read_file(models / (std::string(name) + ".bin"), weights_)) {
      error = "falta el modelo " + std::string(name);
      return false;
    }
    hash_ = XXH64(weights_.data(), weights_.size(), XXH64(param.data(), param.size(), 0));
    param.push_back(0);
    const unsigned char* mem = weights_.data();
    ncnn::DataReaderFromMemory reader(mem);
    if (net_.load_param_mem(reinterpret_cast<const char*>(param.data())) != 0 || net_.load_model(reader) != 0) {
      error = "no se puede cargar el modelo " + std::string(name);
      return false;
    }
    return true;
  }
  uint64_t hash() const { return hash_; }

  // `in` con su margen de kPad; devuelve x4 sin el margen. false si la red falla o el resultado no vale.
  bool run(const Image& in, Image& out) const {
    const int w = in.w, h = in.h, p = cugan_ ? kCuganPad : 0;
    const int iw = w + 2 * p + (cugan_ ? w & 1 : 0), ih = h + 2 * p + (cugan_ ? h & 1 : 0);
    ncnn::Mat m(iw, ih, 3);
    if (m.empty())
      return false;
    auto reflect = [](int v, int n) {
      const int period = 2 * n - 2;
      v = ((v % period) + period) % period;
      return v < n ? v : period - v;
    };
    for (int c = 0; c < 3; ++c)
      for (int y = 0; y < ih; ++y) {
        float* row = m.channel(c).row(y);
        const float* src = &in.rgb[size_t(reflect(y - p, h)) * w * 3];
        for (int x = 0; x < iw; ++x)
          row[x] = src[reflect(x - p, w) * 3 + c] / 255.f;
      }
    ncnn::Extractor ex = net_.create_extractor();
    ncnn::Mat r;
    if (ex.input(net_.input_indexes()[0], m) != 0 || ex.extract(net_.output_indexes()[0], r) != 0 || r.empty())
      return false;
    if (r.c != 3 || r.elemsize != 4 || r.elempack != 1 || r.w < 4 * w || r.h < 4 * h || (!cugan_ && (r.w != 4 * w || r.h != 4 * h)))
      return false;
    out.w = 4 * (w - 2 * kPad);
    out.h = 4 * (h - 2 * kPad);
    out.rgb.resize(size_t(out.w) * out.h * 3);
    for (int c = 0; c < 3; ++c)
      for (int y = 0; y < out.h; ++y) {
        const float* row = r.channel(c).row(y + 4 * kPad) + 4 * kPad;
        for (int x = 0; x < out.w; ++x) {
          float v = row[x];
          if (!std::isfinite(v))
            return false;
          if (cugan_)  // la red da la diferencia con la imagen ampliada sin suavizar
            v += in.rgb[(size_t(y / 4 + kPad) * w + x / 4 + kPad) * 3 + c] / 255.f;
          out.rgb[(size_t(y) * out.w + x) * 3 + c] = std::clamp(v, 0.f, 1.f) * 255.f;
        }
      }
    return true;
  }

private:
  ncnn::Net net_;
  std::vector<uint8_t> weights_;
  uint64_t hash_ = 0;
  bool cugan_ = false;
};

// Reduce x4 con la media de cada bloque de 4x4.
std::vector<float> shrink4(const std::vector<float>& in, int w, int h) {
  std::vector<float> out(size_t(w) * h * 3);
  for (int y = 0; y < 4 * h; ++y)
    for (int x = 0; x < 4 * w; ++x)
      for (int c = 0; c < 3; ++c)
        out[(size_t(y / 4) * w + x / 4) * 3 + c] += in[(size_t(y) * 4 * w + x) * 3 + c] / 16.f;
  return out;
}

// Amplía x4 con un filtro de `taps` puntos (2: bilineal; 4: bicúbico, a = -0,5). Los bordes se renormalizan.
std::vector<float> enlarge4(const std::vector<float>& in, int w, int h, int channels, int taps) {
  float k[4][4]{};
  for (int s = 0; s < 4; ++s) {
    const float f = (s + .5f) / 4 - .5f, frac = f - std::floor(f);
    for (int t = 0; t < taps; ++t) {
      const float d = std::fabs(t - (taps / 2 - 1) - frac);
      k[s][t] = taps == 2 ? 1 - d : d < 1 ? (1.5f * d - 2.5f) * d * d + 1 : ((-.5f * d + 2.5f) * d - 4) * d + 2;
    }
  }
  auto pass = [&](const std::vector<float>& src, int n, int lines, size_t step, size_t line, size_t out_step, size_t out_line, size_t size) {
    std::vector<float> dst(size);
    for (int l = 0; l < lines; ++l)
      for (int o = 0; o < 4 * n; ++o) {
        const int first = int(std::floor((o + .5f) / 4 - .5f)) - (taps / 2 - 1);
        float sum = 0;
        for (int t = 0; t < taps; ++t)
          if (first + t >= 0 && first + t < n)
            sum += k[o & 3][t];
        for (int c = 0; c < channels; ++c) {
          float v = 0;
          for (int t = 0; t < taps; ++t)
            if (first + t >= 0 && first + t < n)
              v += k[o & 3][t] * src[l * line + size_t(first + t) * step + c];
          dst[l * out_line + o * out_step + c] = v / sum;
        }
      }
    return dst;
  };
  const size_t c = size_t(channels), W = 4 * size_t(w);
  const auto wide = pass(in, w, h, c, size_t(w) * c, c, W * c, W * h * c);
  std::vector<float> out(W * 4 * h * c);
  // En vertical, columna a columna de texels.
  return pass(wide, h, int(W), W * c, c, W * c, c, out.size());
}

// Corrige el desvío de color a baja resolución y pone la transparencia. false si no se parece a la original.
bool finish(const Texture& t, const std::vector<uint8_t>& original, Image& big, float& error, float& tint) {
  const int w = t.width, h = t.height;
  const size_t n = size_t(w) * h;
  auto small = shrink4(big.rgb, w, h);
  std::vector<float> diff(n * 3), alpha(n);
  for (size_t i = 0; i < n; ++i) {
    alpha[i] = original[4 * i + 3];
    for (int c = 0; c < 3; ++c)
      diff[3 * i + c] = alpha[i] > 0 ? original[4 * i + c] - small[3 * i + c] : 0;
  }
  const auto up = enlarge4(diff, w, h, 3, 2);
  for (size_t i = 0; i < up.size(); ++i)
    big.rgb[i] = std::floor(std::clamp(big.rgb[i] + up[i], 0.f, 255.f) + .5f);
  const auto a = enlarge4(alpha, w, h, 1, 4);
  big.alpha.resize(a.size());
  for (size_t i = 0; i < a.size(); ++i)
    big.alpha[i] = uint8_t(std::clamp(a[i] + .5f, 0.f, 255.f));
  small = shrink4(big.rgb, w, h);
  double sum = 0, weight = 0, shift[3]{};
  for (size_t i = 0; i < n; ++i) {
    const double m = alpha[i] / 255;
    weight += m;
    for (int c = 0; c < 3; ++c) {
      const double d = (small[3 * i + c] - original[4 * i + c]) * m;
      sum += d * d;
      shift[c] += d;
    }
  }
  weight = std::max(weight, 1.);
  error = float(std::sqrt(sum / (3 * weight)));
  tint = float(std::max({std::fabs(shift[0]), std::fabs(shift[1]), std::fabs(shift[2])}) / weight);
  return error <= kMaxError && tint <= kMaxTint;
}

struct Level {
  int w, h;
  std::vector<uint8_t> rgba;
};

// Mitad de tamaño. El color se promedia con el peso de la transparencia, para que no asome lo que no se ve.
Level half(const Level& in) {
  Level out{std::max(in.w / 2, 1), std::max(in.h / 2, 1), {}};
  out.rgba.resize(size_t(out.w) * out.h * 4);
  for (int y = 0; y < out.h; ++y)
    for (int x = 0; x < out.w; ++x) {
      uint32_t color[3]{}, plain[3]{}, a = 0;
      for (int k = 0; k < 4; ++k) {
        const uint8_t* p = &in.rgba[(size_t(std::min(2 * y + (k >> 1), in.h - 1)) * in.w + std::min(2 * x + (k & 1), in.w - 1)) * 4];
        a += p[3];
        for (int c = 0; c < 3; ++c)
          color[c] += p[c] * p[3], plain[c] += p[c];
      }
      uint8_t* q = &out.rgba[(size_t(y) * out.w + x) * 4];
      for (int c = 0; c < 3; ++c)
        q[c] = uint8_t(a ? (color[c] + a / 2) / a : (plain[c] + 2) / 4);
      q[3] = uint8_t((a + 2) / 4);
    }
  return out;
}

void put32(std::vector<uint8_t>& out, uint32_t v) {
  for (int i = 0; i < 4; ++i)
    out.push_back(uint8_t(v >> (8 * i)));
}

// DDS con BC7 y todos los mipmaps. Devuelve el RMS del nivel 0 ya descomprimido.
double encode(Level level, std::vector<uint8_t>& out) {
  uint32_t mips = 1;
  for (int m = std::max(level.w, level.h); m > 1; m >>= 1)
    ++mips;
  out.clear();
  const uint32_t w = uint32_t(level.w), h = uint32_t(level.h);
  const uint32_t header[] = {0x20534444, 124, 0x000A1007, h, w, (w + 3) / 4 * ((h + 3) / 4) * 16, 0, mips, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                             32, 4, 0x30315844, 0, 0, 0, 0, 0, 0x00401008, 0, 0, 0, 0, 98 /* BC7_UNORM */, 3, 0, 1, 0};
  for (uint32_t v : header)
    put32(out, v);
  bc7enc_compress_block_params params;
  bc7enc_compress_block_params_init(&params);
  params.m_uber_level = 0;
  params.m_max_partitions = 16;
  double sum = 0, count = 0;
  for (uint32_t mip = 0; mip < mips; ++mip) {
    if (mip)
      level = half(level);
    for (int y = 0; y < level.h; y += 4)
      for (int x = 0; x < level.w; x += 4) {
        uint8_t block[64], packed[16];
        for (int i = 0; i < 16; ++i)
          std::memcpy(block + 4 * i, &level.rgba[(size_t(std::min(y + i / 4, level.h - 1)) * level.w + std::min(x + i % 4, level.w - 1)) * 4], 4);
        bc7enc_compress_block(packed, block, &params);
        out.insert(out.end(), packed, packed + 16);
        if (mip)
          continue;
        bc7decomp::color_rgba back[16];
        if (!bc7decomp::unpack_bc7(packed, back))
          return 1e9;
        for (int i = 0; i < 16; ++i) {
          const uint8_t* q = reinterpret_cast<const uint8_t*>(&back[i]);
          for (int c = block[4 * i + 3] ? 0 : 3; c < 4; ++c)
            sum += (q[c] - block[4 * i + c]) * (q[c] - block[4 * i + c]), ++count;
        }
      }
  }
  return count ? std::sqrt(sum / count) : 0;
}

// Escribe en un temporal, lo vuelve a leer, lo compara y solo entonces le da su nombre.
bool store(const fs::path& path, const std::vector<uint8_t>& data) {
  fs::path temp = path;
  temp += ".tmp";
  {
    std::ofstream f(temp, std::ios::binary);
    f.write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));
    f.close();
    if (!f)
      return false;
  }
  std::vector<uint8_t> back;
  std::error_code ec;
  if (!read_file(temp, back) || back != data) {
    fs::remove(temp, ec);
    return false;
  }
  fs::rename(temp, path, ec);
  return !ec;
}

// manifiesto.txt: la primera línea dice con qué se hizo; después, una línea por textura, y «fin» al acabar.
class Manifest {
public:
  // Lee lo que haya. Si es de otra configuración, se empieza de cero.
  void open(const fs::path& folder, const std::string& config) {
    path_ = folder / "manifiesto.txt";
    std::ifstream in(path_);
    std::string line;
    if (in && std::getline(in, line) && line == config)
      while (std::getline(in, line)) {
        std::istringstream s(line);
        std::string name, state;
        if (s >> name >> state && !in.eof())  // una línea sin su salto está a medias
          done_[name] = state;
      }
    in.close();
    done_.erase("fin");
    same_ = !done_.empty();
    config_ = config;
  }
  const std::string* state(const std::string& name) const {
    const auto it = done_.find(name);
    return it == done_.end() ? nullptr : &it->second;
  }
  bool same() const { return same_; }
  void forget(const std::string& name) { done_.erase(name); }
  // Reescribe lo que vale y deja el fichero abierto para añadir.
  bool begin() {
    fs::path temp = path_;
    temp += ".tmp";
    {
      std::ofstream f(temp, std::ios::binary);
      f << config_ << '\n';
      for (const auto& [n, s] : done_)
        f << n << ' ' << s << '\n';
      f.close();
      if (!f)
        return false;
    }
    std::error_code ec;
    fs::rename(temp, path_, ec);
    if (ec)
      return false;
    out_.open(path_, std::ios::binary | std::ios::app);
    return bool(out_);
  }
  bool add(const std::string& name, const std::string& state) { return bool(out_ << name << ' ' << state << '\n' << std::flush); }

private:
  fs::path path_;
  std::string config_;
  std::map<std::string, std::string> done_;
  std::ofstream out_;
  bool same_ = false;
};

struct GpuInstance {
  GpuInstance() { ncnn::create_gpu_instance(); }
  ~GpuInstance() { ncnn::destroy_gpu_instance(); }
};

}  // namespace

bool prefers_pbrify(const Texture& t, const std::vector<uint8_t>& rgba) {
  const int w = t.width, h = t.height;
  std::vector<float> y(size_t(w) * h);
  size_t opaque = 0;
  for (size_t i = 0; i < y.size(); ++i) {
    y[i] = .299f * rgba[4 * i] + .587f * rgba[4 * i + 1] + .114f * rgba[4 * i + 2];
    opaque += rgba[4 * i + 3] > 128;
  }
  const bool all = opaque <= 32;
  size_t grain = 0, line = 0, count = 0;
  for (int r = 0; r < h; ++r)
    for (int c = 0; c < w; ++c) {
      if (!all && rgba[(size_t(r) * w + c) * 4 + 3] <= 128)
        continue;
      float lo = 1e9f, hi = -1e9f;
      for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i) {
          const float v = y[size_t(std::clamp(r + j, 0, h - 1)) * w + std::clamp(c + i, 0, w - 1)];
          lo = std::min(lo, v);
          hi = std::max(hi, v);
        }
      ++count;
      grain += hi - lo > 4 && hi - lo < 48;
      line += hi - lo >= 48;
    }
  const double g = double(grain) / double(count), l = double(line) / double(count);
  return l < .05 || (g > .55 && l < .12);
}

Status generate(const std::vector<Texture>& textures, uint64_t disc_id, const Options& options, const std::atomic<bool>& cancel,
                const std::function<void(size_t, size_t)>& progress, Result& result, std::string& error) {
  const auto start = std::chrono::steady_clock::now();
  std::vector<const Texture*> work;
  for (const Texture& t : textures)
    if (t.kind == Kind::Art && (!options.limit || work.size() < options.limit))
      work.push_back(&t);
  result.total = work.size();

  std::error_code ec;
  fs::create_directories(options.out, ec);
  if (ec) {
    error = "no se puede crear la carpeta de las texturas: " + ec.message();
    return Status::Failed;
  }

  GpuInstance instance;
  int gpu = options.gpu;
  if (gpu < 0 && ncnn::get_gpu_count() > 0)
    gpu = ncnn::get_default_gpu_index();
  if (gpu < 0 || gpu >= ncnn::get_gpu_count() || (options.gpu < 0 && ncnn::get_gpu_info(gpu).type() == 3)) {  // 3: por software
    error = "no hay una tarjeta gráfica con Vulkan";
    return Status::NoGpu;
  }
  std::printf("gráfica: %s\n", ncnn::get_gpu_info(gpu).device_name());

  Network pbrify;
  auto cugan = std::make_unique<Network>();
  if (!pbrify.load(options.models, "pbrify-span-x4", gpu, false, error) ||
      (options.model == Model::Mix && !cugan->load(options.models, "realcugan-se-x4", gpu, true, error)))
    return Status::Failed;

  std::ostringstream config;
  config << "gatcha-texturas-hd receta=" << kRecipe << " disco=" << hex(disc_id) << " modelo=" << (options.model == Model::Mix ? "mezcla" : "pbrify")
         << " escala=" << options.scale << " pesos=" << hex(pbrify.hash() ^ (options.model == Model::Mix ? cugan->hash() : 0));
  Manifest manifest;
  manifest.open(options.out, config.str());

  // Lo que ya está se comprueba con su huella; lo que no cuadre se rehace. Lo de otra configuración se borra, pero
  // solo si después va a haber sitio.
  std::vector<fs::path> old;
  uint64_t old_bytes = 0;
  if (!manifest.same())
    for (const auto& e : fs::directory_iterator(options.out, ec))
      if (const auto n = e.path().filename().string(); n.starts_with("tex1_") && e.path().extension() == ".dds") {
        std::error_code ignore;
        old.push_back(e.path());
        if (const auto size = e.file_size(ignore); !ignore)
          old_bytes += size;
      }
  std::vector<const Texture*> todo;
  for (const Texture* t : work) {
    const std::string* s = manifest.state(t->name);
    std::vector<uint8_t> data;
    if (s && *s == "original")
      ++result.original;
    else if (s && read_file(options.out / (t->name + ".dds"), data) && hex(XXH64(data.data(), data.size(), 0)) == *s) {
      ++result.reused;
      result.bytes += data.size();
    } else {
      manifest.forget(t->name);
      todo.push_back(t);
    }
  }
  uint64_t left = 0;
  for (const Texture* t : todo)
    left += uint64_t(t->width) * t->height * options.scale * options.scale * 4 / 3 + 512;
  const auto space = fs::space(options.out, ec);
  if (!ec && space.available + old_bytes < left + (64ull << 20)) {
    result.missing_mb = (left + (64ull << 20) - space.available - old_bytes) / 1000000 + 1;
    error = "faltan " + std::to_string(result.missing_mb) + " MB libres en el disco";
    return Status::NoSpace;
  }
  for (const fs::path& p : old)
    fs::remove(p, ec);
  if (!manifest.begin()) {
    error = "no se puede escribir en " + options.out.string();
    return Status::Failed;
  }

  bc7enc_compress_block_init();
  struct Job {
    const Texture* texture;
    std::vector<uint8_t> rgba;
    Image big;
  };
  std::mutex mutex;
  std::condition_variable ready, room;
  std::deque<Job> jobs;
  bool closed = false;
  std::atomic<bool> broken{false};
  size_t done = result.reused + result.original;
  const unsigned threads = std::clamp(options.threads ? options.threads : std::thread::hardware_concurrency(), 1u, 16u);

  auto record = [&](const Texture& t, const std::string& state, size_t size) {
    std::lock_guard lock(mutex);
    if (state == "original")
      ++result.original;
    else
      ++result.made, result.bytes += size;
    if (!manifest.add(t.name, state)) {
      error = "no se puede escribir el manifiesto (¿disco lleno?)";
      broken = true;
    }
    if (progress)
      progress(++done, result.total);
  };
  auto worker = [&] {
    std::vector<uint8_t> dds;
    for (;;) {
      std::unique_lock lock(mutex);
      ready.wait(lock, [&] { return !jobs.empty() || closed; });
      if (jobs.empty())
        return;
      Job job = std::move(jobs.front());
      jobs.pop_front();
      room.notify_one();
      lock.unlock();
      if (broken)
        continue;
      const Texture& t = *job.texture;
      float off = 0, tint = 0;
      if (!finish(t, job.rgba, job.big, off, tint)) {
        std::fprintf(stderr, "%s: no se parece a la original (%.1f, %.1f)\n", t.name.c_str(), off, tint);
        record(t, "original", 0);
        continue;
      }
      Level level{job.big.w, job.big.h, {}};
      level.rgba.resize(size_t(level.w) * level.h * 4);
      for (size_t i = 0; i < level.rgba.size() / 4; ++i) {
        for (int c = 0; c < 3; ++c)
          level.rgba[4 * i + c] = uint8_t(job.big.rgb[3 * i + c]);
        level.rgba[4 * i + 3] = job.big.alpha[i];
      }
      if (options.keep_raw)
        store(options.out / (t.name + ".rgba"), level.rgba);
      // BC7 va por bloques de 4x4: si a x2 no da múltiplos de 4, se queda a x4.
      if (options.scale == 2 && t.width % 2 == 0 && t.height % 2 == 0)
        level = half(level);
      const double loss = encode(std::move(level), dds);
      if (loss > kMaxCompression) {
        std::fprintf(stderr, "%s: la compresión la estropea (%.1f)\n", t.name.c_str(), loss);
        record(t, "original", 0);
        continue;
      }
      if (!store(options.out / (t.name + ".dds"), dds)) {
        std::lock_guard guard(mutex);
        error = "no se puede guardar " + t.name + " (¿disco lleno?)";
        broken = true;
        continue;
      }
      record(t, hex(XXH64(dds.data(), dds.size(), 0)), dds.size());
    }
  };
  std::vector<std::thread> pool;
  for (unsigned i = 0; i < threads; ++i)
    pool.emplace_back(worker);

  unsigned failures = 0;
  for (const Texture* t : todo) {
    if (cancel || broken)
      break;
    Job job{t, decode(*t), {}};
    Image in;
    in.w = t->width + 2 * kPad;
    in.h = t->height + 2 * kPad;
    in.rgb.resize(size_t(in.w) * in.h * 3);
    for (int y = 0; y < in.h; ++y)
      for (int x = 0; x < in.w; ++x) {
        const uint8_t* p = &job.rgba[(size_t(edge(y - kPad, t->height, t->wrap_t)) * t->width + edge(x - kPad, t->width, t->wrap_s)) * 4];
        for (int c = 0; c < 3; ++c)
          in.rgb[(size_t(y) * in.w + x) * 3 + c] = p[c];
      }
    const Network& net = options.model == Model::Mix && !prefers_pbrify(*t, job.rgba) ? *cugan : pbrify;
    bool good = false;
    for (int attempt = 0; attempt < 3 && !good; ++attempt)
      good = net.run(in, job.big);
    if (!good) {
      std::fprintf(stderr, "%s: la red falla tres veces\n", t->name.c_str());
      // Si falla con todas es la gráfica, no la textura: no se apuntan como hechas.
      if (++failures >= 5) {
        std::lock_guard lock(mutex);
        error = "la tarjeta gráfica no da resultados válidos";
        broken = true;
      }
      continue;
    }
    failures = 0;
    std::unique_lock lock(mutex);
    room.wait(lock, [&] { return jobs.size() < 2 * threads; });
    jobs.push_back(std::move(job));
    ready.notify_one();
  }
  {
    std::lock_guard lock(mutex);
    closed = true;
  }
  ready.notify_all();
  for (auto& t : pool)
    t.join();
  result.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
  if (broken)
    return Status::Failed;
  if (cancel)
    return Status::Cancelled;
  if (result.made + result.reused + result.original != result.total) {
    error = "faltan texturas por hacer; repite la orden para completarlas";
    return Status::Failed;
  }
  if (!manifest.add("fin", std::to_string(result.total))) {
    error = "no se puede cerrar el manifiesto";
    return Status::Failed;
  }
  return Status::Ok;
}

}  // namespace gatcha::hd
