// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 IronGS Core contributors
//
// G5: the specialised pixel shaders of the Direct3D backends, taken out of IronDX12GS (G4): which draw states have been seen, the
// threads that compile them while the game draws with the uber shader, their compiled code and the list of them on disk. How one
// is compiled, and what a pipeline is, belongs to each backend (`Pipeline`: a COM pointer).
#pragma once

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "../config/irongs_config.hpp"
#include "core2_draw_rules.hpp"
#include "gs_device.hpp"

namespace coregs::core2 {

template <typename Pipeline>
class VariantStore {
public:
  enum class Mode { off, async, sync };
  struct Names {
    const char *tag;                  // of the log lines: [dx12]
    const char *folder;               // under COREGS_HW_SHADER_CACHE
    const char *extension;            // of a compiled shader
    char codeMagic[9], listMagic[9];  // 8 characters each
  };
  explicit VariantStore(const Names &names) : names_(names) {}
  VariantStore(const VariantStore &) = delete;
  VariantStore &operator=(const VariantStore &) = delete;
  ~VariantStore() { stop(); release(); }

  static constexpr std::size_t kMaxPipelines = 2048;
  // G6: dxc takes most of a second for one shader and Tekken 5 asks for forty in its first seconds. A quarter of the processor's
  // threads, two to four, below the game's in priority.
  const unsigned workers = std::clamp(std::thread::hardware_concurrency() / 4u, 2u, 4u);

  std::function<Pipeline(const SpecKey &, std::string &)> make;  // compiles one: any thread
  std::function<bool(const SpecKey &)> allowed;                  // whether this session draws with it

  Mode mode = [] {
    const char *text = ::irongs::config::Raw(::irongs::config::Switch::COREGS_CORE2_SPECIALIZE);
    if (text && (std::strcmp(text, "0") == 0 || std::strcmp(text, "off") == 0)) return Mode::off;
    return text && std::strcmp(text, "sync") == 0 ? Mode::sync : Mode::async;
  }();
  std::uint64_t set_hash = 0;  // of the shaders the variants come from
  std::atomic<std::uint64_t> from_disk{0}, compiled{0};

  static std::uint64_t hash_bytes(std::uint64_t h, const void *data, std::size_t size) {
    const auto *bytes = static_cast<const std::uint8_t *>(data);
    for (std::size_t i = 0; i < size; ++i) h = (h ^ bytes[i]) * 1099511628211ull;
    return h;
  }
  static constexpr std::uint64_t kHashStart = 1469598103934665603ull;
  static std::vector<std::uint8_t> read_whole_file(const std::filesystem::path &path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) return {};
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(file.tellg()));
    file.seekg(0);
    file.read(reinterpret_cast<char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!file) bytes.clear();
    return bytes;
  }
  static void write_whole_file(const std::filesystem::path &path, const void *first, std::size_t firstSize, const void *second, std::size_t secondSize) {
    std::filesystem::path temporary = path;
    temporary += "." + std::to_string(GetCurrentProcessId()) + "." + std::to_string(GetCurrentThreadId()) + ".tmp";  // other processes share the folder
    {
      std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
      file.write(static_cast<const char *>(first), static_cast<std::streamsize>(firstSize));
      if (secondSize != 0) file.write(static_cast<const char *>(second), static_cast<std::streamsize>(secondSize));
      if (!file) return;
    }
    std::error_code ignored;
    std::filesystem::rename(temporary, path, ignored);
  }


  void open_folder() {
    const auto *folder = ::irongs::config::Path(::irongs::config::Switch::COREGS_HW_SHADER_CACHE);
    if (!folder || !*folder) return;
    folder_ = std::filesystem::path(folder) / names_.folder;
    std::error_code ignored;
    std::filesystem::create_directories(folder_, ignored);
  }

  // The compiled code that `key` names: from the disk, else compiled now (and kept). Any thread.
  template <typename Compile>
  bool code(std::uint64_t key, std::vector<std::uint8_t> &out, Compile &&compile) {
    std::filesystem::path path;
    if (!folder_.empty()) {
      char name[40];
      std::snprintf(name, sizeof name, "%016llx.%s", static_cast<unsigned long long>(key), names_.extension);
      path = folder_ / name;
      const std::vector<std::uint8_t> file = read_whole_file(path);
      CodeHeader header;
      if (file.size() > sizeof header) {
        std::memcpy(&header, file.data(), sizeof header);
        if (std::memcmp(header.magic, names_.codeMagic, sizeof header.magic) == 0 && header.key == key &&
            header.content == hash_bytes(kHashStart, file.data() + sizeof header, file.size() - sizeof header)) {
          out.assign(file.begin() + sizeof header, file.end());
          from_disk.fetch_add(1);
          return true;
        }
      }
    }
    if (!compile(out)) return false;
    compiled.fetch_add(1);
    if (!path.empty()) {
      CodeHeader header;
      std::memcpy(header.magic, names_.codeMagic, sizeof header.magic);
      header.key = key;
      header.content = hash_bytes(kHashStart, out.data(), out.size());
      write_whole_file(path, &header, sizeof header, out.data(), out.size());
    }
    return true;
  }

  // The pipeline of `key`; null while it is being compiled, or when it cannot be.
  Pipeline find(const SpecKey &key, Core2GpuStats &stats) {
    auto found = local_.find(key);
    if (found == local_.end() && doneCount_.load(std::memory_order_acquire) != doneSeen_) {
      std::lock_guard<std::mutex> lock(mutex_);
      take_results(stats);
      found = local_.find(key);
    }
    if (found != local_.end()) {
      stats.specialisedBatches++;
      return found->second;
    }
    if (seen_.size() >= kMaxPipelines || !seen_.insert(key).second) return nullptr;
    stats.specRequested = seen_.size();
    if (mode == Mode::async) {
      {
        std::lock_guard<std::mutex> lock(mutex_);
        queue_.push_back(key);
      }
      start_workers();
      wake_.notify_one();
      return nullptr;
    }
    const auto start = std::chrono::steady_clock::now();
    std::string error;
    const Pipeline pipeline = make(key, error);
    const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start);
    std::lock_guard<std::mutex> lock(mutex_);
    note_compile(static_cast<std::uint64_t>(ns.count()));
    if (pipeline) {
      all_.push_back(pipeline);
      local_[key] = pipeline;
      stats.specialisedBatches++;
    } else if (failures_++ == 0) {
      report_failure(error);
    }
    take_results(stats);
    return pipeline;
  }

  // The variants of the last sessions, compiled (or read) by the threads from now on.
  void queue_known() {
    if (folder_.empty() || mode != Mode::async) return;
    const char *preparing = ::irongs::config::Raw(::irongs::config::Switch::COREGS_HW_SHADER_PREPARE);
    if (preparing && *preparing) return;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      for (const SpecKey &key : stored()) {
        if (!seen_.insert(key).second) continue;
        queue_.push_back(key);
        known_.push_back(key);
      }
    }
    std::fprintf(stderr, "[%s] shader cache: %zu variants of the last sessions to prepare\n", names_.tag, known_.size());
    if (!known_.empty()) start_workers();
  }

  // GsDevice::PrepareShaders. `listed`: the profile's keys, one after another. `about`: what else the compiled code depends on.
  bool prepare(const std::vector<std::uint32_t> &listed, const std::vector<std::uint64_t> &about, const ShaderProgress &progress, std::string &error) {
    if (folder_.empty() || mode != Mode::async) {
      error = "no shader cache to prepare (COREGS_HW_SHADER_CACHE, and a run-time shader compiler)";
      return false;
    }
    std::vector<SpecKey> keys;
    {
      std::unordered_set<SpecKey, SpecKeyHash> once;
      constexpr std::size_t kKeyWords = std::tuple_size_v<SpecKey>;
      for (std::size_t i = 0; i + kKeyWords <= listed.size(); i += kKeyWords) {
        SpecKey key;
        std::memcpy(key.data(), listed.data() + i, sizeof key);
        if (keys.size() < kMaxPipelines && allowed(key) && once.insert(key).second) keys.push_back(key);
      }
      for (const SpecKey &key : stored()) {
        if (keys.size() < kMaxPipelines && once.insert(key).second) keys.push_back(key);
      }
    }
    // What was prepared: these shaders, this list, this scale and these paths on this adapter and driver.
    std::uint64_t stamp = hash_bytes(set_hash, keys.data(), keys.size() * sizeof(SpecKey));
    stamp = hash_bytes(stamp, about.data(), about.size() * sizeof(std::uint64_t));
    const std::vector<std::uint8_t> before = read_whole_file(folder_ / "prepared.bin");
    std::error_code ignored;
    if (before.size() == sizeof stamp && std::memcmp(before.data(), &stamp, sizeof stamp) == 0 &&
        std::filesystem::exists(folder_ / "variants.bin", ignored)) return true;
    progress(0, keys.size());
    std::atomic<std::size_t> next{0}, done{0}, failures{0};
    const unsigned hardware = std::thread::hardware_concurrency(), count = hardware > 1u ? hardware - 1u : 1u;
    std::vector<std::thread> workers;
    for (unsigned i = 0; i < count; ++i) {
      workers.emplace_back([&] {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        for (std::size_t index = next.fetch_add(1); index < keys.size(); index = next.fetch_add(1)) {
          std::string compileError;
          if (const Pipeline pipeline = make(keys[index], compileError)) pipeline->Release();
          else if (failures.fetch_add(1) == 0) report_failure(compileError);
          done.fetch_add(1);
        }
      });
    }
    std::size_t reported = 0;
    while (done.load() < keys.size()) {
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
      if (const std::size_t now = done.load(); now != reported && now < keys.size()) progress(reported = now, keys.size());
    }
    for (std::thread &worker : workers) worker.join();
    {
      std::lock_guard<std::mutex> lock(mutex_);
      known_ = keys;
      knownChanged_ = true;
    }
    save();
    if (failures.load() == 0) write_whole_file(folder_ / "prepared.bin", &stamp, sizeof stamp, nullptr, 0);
    progress(keys.size(), keys.size());
    std::fprintf(stderr, "[%s] shader cache prepared: %zu variants, %zu failed, %u threads\n", names_.tag, keys.size(), failures.load(), count);
    return true;
  }

  void stop() {  // joins the threads and keeps the list
    {
      std::lock_guard<std::mutex> lock(mutex_);
      stop_ = true;
    }
    wake_.notify_all();
    for (std::thread &worker : threads_) worker.join();
    threads_.clear();
    {  // G6: the states seen but not compiled yet are kept too, or a short session leaves the next one as cold as itself
      std::lock_guard<std::mutex> lock(mutex_);
      for (const SpecKey &key : queue_) {
        if (known_.size() < kMaxPipelines && std::find(known_.begin(), known_.end(), key) == known_.end()) {
          known_.push_back(key);
          knownChanged_ = true;
        }
      }
    }
    save();
  }
  void release() {  // after stop(), with the GPU idle
    for (const Pipeline pipeline : all_) pipeline->Release();
    all_.clear();
    local_.clear();
    done_.clear();
  }

private:
  struct CodeHeader { char magic[8] = {}; std::uint64_t key = 0, content = 0; };
  struct ListHeader {
    char magic[8] = {};
    std::uint64_t shaderSet = 0;
    std::uint32_t keyWords = kSpecFieldCount + 3, count = 0;
  };

  std::vector<SpecKey> stored() const {
    std::vector<SpecKey> keys;
    const std::vector<std::uint8_t> bytes = read_whole_file(folder_ / "variants.bin");
    ListHeader header;
    const ListHeader wanted;
    if (bytes.size() < sizeof header) return keys;
    std::memcpy(&header, bytes.data(), sizeof header);
    if (std::memcmp(header.magic, names_.listMagic, sizeof header.magic) != 0 || header.shaderSet != set_hash ||
        header.keyWords != wanted.keyWords || bytes.size() != sizeof header + std::size_t{header.count} * sizeof(SpecKey)) return keys;
    for (std::uint32_t i = 0; i < header.count; ++i) {
      SpecKey key;
      std::memcpy(key.data(), bytes.data() + sizeof header + i * sizeof(SpecKey), sizeof key);
      if (keys.size() < kMaxPipelines && allowed(key)) keys.push_back(key);
    }
    return keys;
  }
  void save() {
    if (folder_.empty()) return;
    std::vector<SpecKey> keys;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (!knownChanged_) return;
      knownChanged_ = false;
      keys = known_;
    }
    ListHeader header;
    std::memcpy(header.magic, names_.listMagic, sizeof header.magic);
    header.shaderSet = set_hash;
    header.count = static_cast<std::uint32_t>(keys.size());
    write_whole_file(folder_ / "variants.bin", &header, sizeof header, keys.data(), keys.size() * sizeof(SpecKey));
  }
  void report_failure(const std::string &error) const {
    std::fprintf(stderr, "[%s] a specialised pipeline failed (%s); its draws keep the uber pipeline\n", names_.tag, error.c_str());
  }
  void start_workers() {
    while (threads_.size() < workers) {
      threads_.emplace_back([this, first = threads_.empty()] { worker(first); });
    }
  }
  void note_compile(std::uint64_t ns) {  // mutex_ held
    compileNs_ += ns;
    compileMaxNs_ = std::max(compileMaxNs_, ns);
  }
  void worker(bool saves) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);  // IN-476: the game draws with the uber pipeline meanwhile
    auto lastSave = std::chrono::steady_clock::now();
    for (;;) {
      if (saves && std::chrono::steady_clock::now() - lastSave > std::chrono::seconds(10)) {
        save();
        lastSave = std::chrono::steady_clock::now();
      }
      SpecKey key;
      {
        std::unique_lock<std::mutex> lock(mutex_);
        wake_.wait_for(lock, std::chrono::seconds(5), [&] { return stop_ || !queue_.empty(); });
        if (stop_) return;
        if (queue_.empty()) continue;
        key = queue_.front();
        queue_.pop_front();
      }
      const auto start = std::chrono::steady_clock::now();
      std::string error;
      const Pipeline pipeline = make(key, error);
      const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start);
      {
        std::lock_guard<std::mutex> lock(mutex_);
        note_compile(static_cast<std::uint64_t>(ns.count()));
        if (pipeline) {
          done_.push_back({key, pipeline});
          all_.push_back(pipeline);
          if (std::find(known_.begin(), known_.end(), key) == known_.end()) {
            known_.push_back(key);
            knownChanged_ = true;
          }
        } else if (failures_++ == 0) {
          report_failure(error);
        }
      }
      doneCount_.fetch_add(1, std::memory_order_release);
    }
  }
  void take_results(Core2GpuStats &stats) {  // mutex_ held
    for (const auto &[key, pipeline] : done_) local_[key] = pipeline;
    done_.clear();
    doneSeen_ = doneCount_.load(std::memory_order_acquire);
    stats.specPipelines = all_.size();
    stats.specCompileNs = compileNs_;
    stats.specCompileMaxNs = compileMaxNs_;
    stats.specFailures = failures_;
  }

  const Names names_;
  std::filesystem::path folder_;
  std::unordered_map<SpecKey, Pipeline, SpecKeyHash> local_;  // the GS thread's
  std::unordered_set<SpecKey, SpecKeyHash> seen_;
  std::mutex mutex_;
  std::condition_variable wake_;
  std::deque<SpecKey> queue_;  // mutex_, and the members below
  std::vector<std::pair<SpecKey, Pipeline>> done_;
  std::vector<Pipeline> all_;
  std::vector<SpecKey> known_;
  bool stop_ = false, knownChanged_ = false;
  std::uint64_t compileNs_ = 0, compileMaxNs_ = 0, failures_ = 0;
  std::atomic<std::uint32_t> doneCount_{0};
  std::uint32_t doneSeen_ = 0;
  std::vector<std::thread> threads_;
};

}  // namespace coregs::core2
