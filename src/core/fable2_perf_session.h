// fable2_perf_session.h - the performance session log ([perf] session_log).
//
// While the game runs, a background thread writes how it ran to a folder of
// its own (docs/feature/performance_settings/technical.md, Phase 1):
//
//   <data>/perf/sessions/<yyyyMMdd-HHmmss>/
//     session.json  build, renderer, PC, a snapshot of both settings files, and
//                   at exit the summary ("complete": true). A session whose
//                   game crashed keeps "complete": false; its frames are still
//                   in frames.csv.
//     frames.csv    one row per guest frame: when it ended, its length, the
//                   time it spent in the frame recorder's sections, the draws,
//                   the host work done during it (textures loaded, KB uploaded,
//                   shaders and pipelines made) and what the game was doing
//                   (G/M/O/P, fable2_perf_state.h).
//     seconds.csv   one row per second: frames, FPS, the slowest frame, p99,
//                   stutters, host presents, process CPU and memory, state.
//     pinned        (made by the launcher) keeps the session from being deleted.
//
// <data> is the one data folder (fable2_data_root.h), so under RecompLauncher
// the sessions sit next to the saves and the logs.
//
// The frames come from the SDK's frame recorder (rex/perf/frame_recorder.h),
// which ConfigureEngine (fable2_engine_settings.h) sets to level 1 while this
// log is on. The thread takes
// the new rows every kPollMs with rex_frame_recorder_read and writes the files
// once a second, so nothing here runs on the frame path. Fable2App starts it
// in OnPostSetup and stops it in OnShutdown, next to the title-bar meter.
//
// The maths is in fable2_perf_metrics.h, where the native tests cover it.
#pragma once

#include <rex/gpu/graphics_system.h>
#include <rex/logging/log_category.h>
#include <rex/perf/frame_recorder.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
#else
#include <sys/utsname.h>
#include <unistd.h>
#endif

#include "fable2_perf_metrics.h"
#include "fable2_perf_state.h"
#include "fable2_settings.h"
#ifdef _WIN32
#include "fable2_thread_times.h"
#endif
#include "game_branding.h"

namespace fable2::perfsession {

inline constexpr int kPollMs = 100;
inline constexpr uint32_t kReadBatch = 512;
// Sessions take about 3 MB an hour at 30 FPS; the size cap is a backstop.
inline constexpr uint64_t kMaxStoredBytes = 500ull * 1024 * 1024;
inline constexpr int kFormat = 1;

struct Options {
  std::filesystem::path data_root;  // the one data folder
  std::filesystem::path exe_dir;    // for fable2_build.json
  int keep = 50;                    // sessions kept, this one included
};

namespace detail {

using rex::perf::FrameRecord;
using rex::perf::FrameZone;

inline uint32_t Zone(FrameZone zone) { return static_cast<uint32_t>(zone); }

inline std::string ReadText(const std::filesystem::path& path) {
  std::ifstream file(path, std::ios::binary);
  if (!file) return {};
  std::ostringstream text;
  text << file.rdbuf();
  return text.str();
}

// A text value from fable2_build.json, or "" when it isn't there:
//   "version"  a packaged release has one, a local build doesn't (the
//              launcher's UpdateChecker reads the same key);
//   "commit"   what the exe was built from (tools/stamp_build_info.py).
inline std::string BuildInfo(const std::filesystem::path& exe_dir, const std::string& name) {
  const std::string text = ReadText(exe_dir / "fable2_build.json");
  const size_t key = text.find("\"" + name + "\"");
  if (key == std::string::npos) return {};
  const size_t open = text.find('"', text.find(':', key) + 1);
  if (open == std::string::npos) return {};
  const size_t close = text.find('"', open + 1);
  if (close == std::string::npos) return {};
  return text.substr(open + 1, close - open - 1);
}

inline std::string NowLocalIso() {
  const std::time_t now = std::time(nullptr);
  std::tm local{};
#ifdef _WIN32
  localtime_s(&local, &now);
#else
  localtime_r(&now, &local);
#endif
  char buffer[32];
  std::strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%S", &local);
  return buffer;
}

inline std::tm NowLocal() {
  const std::time_t now = std::time(nullptr);
  std::tm local{};
#ifdef _WIN32
  localtime_s(&local, &now);
#else
  localtime_r(&now, &local);
#endif
  return local;
}

// The PC, as far as the game can tell cheaply. The GPU isn't here: the SDK
// doesn't expose the adapter's name, and the log beside the session has it.
struct PcInfo {
  std::string os;
  std::string cpu;
  unsigned logical_cores = 0;
  int performance_cores = -1;  // logical processors per kind; -1 when unknown
  int efficiency_cores = -1;
  uint64_t ram_mb = 0;
};

inline PcInfo ReadPcInfo() {
  PcInfo pc;
  pc.logical_cores = std::thread::hardware_concurrency();
#ifdef _WIN32
  char name[256] = {};
  DWORD size = sizeof(name);
  if (RegGetValueA(HKEY_LOCAL_MACHINE, "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
                   "ProcessorNameString", RRF_RT_REG_SZ, nullptr, name, &size) == ERROR_SUCCESS)
    pc.cpu = name;
  char build[32] = {};
  size = sizeof(build);
  pc.os = "Windows";
  if (RegGetValueA(HKEY_LOCAL_MACHINE, "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
                   "CurrentBuild", RRF_RT_REG_SZ, nullptr, build, &size) == ERROR_SUCCESS)
    pc.os += std::string(" build ") + build;
  MEMORYSTATUSEX memory{};
  memory.dwLength = sizeof(memory);
  if (GlobalMemoryStatusEx(&memory)) pc.ram_mb = memory.ullTotalPhys / (1024 * 1024);
  // Performance and efficiency cores, as prefer_performance_cores sees them
  // (fable2_cpu_affinity.h): the highest efficiency class is the performance one.
  ULONG length = 0;
  GetSystemCpuSetInformation(nullptr, 0, &length, GetCurrentProcess(), 0);
  if (length) {
    std::vector<uint8_t> buffer(length);
    if (GetSystemCpuSetInformation(reinterpret_cast<PSYSTEM_CPU_SET_INFORMATION>(buffer.data()),
                                   length, &length, GetCurrentProcess(), 0)) {
      BYTE max_class = 0, min_class = 0xFF;
      std::vector<BYTE> classes;
      for (ULONG offset = 0; offset < length;) {
        const auto* entry =
            reinterpret_cast<const SYSTEM_CPU_SET_INFORMATION*>(buffer.data() + offset);
        if (entry->Type == CpuSetInformation) {
          classes.push_back(entry->CpuSet.EfficiencyClass);
          max_class = std::max(max_class, entry->CpuSet.EfficiencyClass);
          min_class = std::min(min_class, entry->CpuSet.EfficiencyClass);
        }
        offset += entry->Size;
      }
      if (!classes.empty()) {
        pc.performance_cores =
            static_cast<int>(std::count(classes.begin(), classes.end(), max_class));
        pc.efficiency_cores = max_class == min_class ? 0 : static_cast<int>(classes.size()) -
                                                               pc.performance_cores;
      }
    }
  }
#else
  struct utsname uts {};
  if (uname(&uts) == 0) pc.os = std::string(uts.sysname) + " " + uts.release;
  std::ifstream cpuinfo("/proc/cpuinfo");
  for (std::string line; std::getline(cpuinfo, line);) {
    if (line.rfind("model name", 0) == 0) {
      const size_t colon = line.find(':');
      if (colon != std::string::npos) {
        pc.cpu = line.substr(line.find_first_not_of(' ', colon + 1));
        break;
      }
    }
  }
  const long pages = sysconf(_SC_PHYS_PAGES);
  const long page_size = sysconf(_SC_PAGE_SIZE);
  if (pages > 0 && page_size > 0)
    pc.ram_mb = static_cast<uint64_t>(pages) * static_cast<uint64_t>(page_size) / (1024 * 1024);
#endif
  return pc;
}

// The process's CPU time in seconds (all threads) and its resident memory in MB.
struct ProcessSample {
  double cpu_seconds = -1.0;
  double rss_mb = -1.0;
};

inline ProcessSample ReadProcessSample() {
  ProcessSample s;
#ifdef _WIN32
  FILETIME created, exited, kernel, user;
  if (GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user)) {
    auto seconds = [](const FILETIME& t) {
      return static_cast<double>((uint64_t(t.dwHighDateTime) << 32) | t.dwLowDateTime) / 1e7;
    };
    s.cpu_seconds = seconds(kernel) + seconds(user);
  }
  PROCESS_MEMORY_COUNTERS memory{};
  if (K32GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory)))
    s.rss_mb = static_cast<double>(memory.WorkingSetSize) / (1024.0 * 1024.0);
#else
  std::ifstream stat("/proc/self/stat");
  std::string text((std::istreambuf_iterator<char>(stat)), std::istreambuf_iterator<char>());
  // Fields after the command name (in parentheses, which may hold spaces):
  // utime and stime are the 14th and 15th fields of the whole line.
  const size_t close = text.rfind(')');
  if (close != std::string::npos) {
    std::istringstream fields(text.substr(close + 2));
    std::string field;
    unsigned long long utime = 0, stime = 0;
    for (int i = 3; i <= 15 && fields >> field; ++i) {
      if (i == 14) utime = std::strtoull(field.c_str(), nullptr, 10);
      if (i == 15) stime = std::strtoull(field.c_str(), nullptr, 10);
    }
    const long ticks = sysconf(_SC_CLK_TCK);
    if (ticks > 0) s.cpu_seconds = static_cast<double>(utime + stime) / static_cast<double>(ticks);
  }
  std::ifstream statm("/proc/self/statm");
  unsigned long long size_pages = 0, resident_pages = 0;
  if (statm >> size_pages >> resident_pages) {
    s.rss_mb = static_cast<double>(resident_pages) * static_cast<double>(sysconf(_SC_PAGE_SIZE)) /
               (1024.0 * 1024.0);
  }
#endif
  return s;
}

inline uint64_t FolderBytes(const std::filesystem::path& folder) {
  uint64_t bytes = 0;
  std::error_code ec;
  for (auto it = std::filesystem::recursive_directory_iterator(folder, ec);
       !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
    if (it->is_regular_file(ec)) bytes += it->file_size(ec);
  }
  return bytes;
}

// Deletes the oldest sessions so that, with the one about to start, at most
// `keep` are left and the folder stays under kMaxStoredBytes.
inline void PruneSessions(const std::filesystem::path& sessions_dir, int keep) {
  std::error_code ec;
  std::vector<perf::StoredSession> stored;
  for (const auto& entry : std::filesystem::directory_iterator(sessions_dir, ec)) {
    if (!entry.is_directory(ec)) continue;
    perf::StoredSession s;
    s.name = entry.path().filename().string();
    s.bytes = FolderBytes(entry.path());
    s.pinned = std::filesystem::exists(entry.path() / "pinned", ec);
    stored.push_back(std::move(s));
  }
  const size_t keep_before_new = keep > 1 ? static_cast<size_t>(keep - 1) : 0;
  for (const std::string& name : perf::SessionsToDelete(stored, keep_before_new, kMaxStoredBytes)) {
    std::filesystem::remove_all(sessions_dir / name, ec);
    if (ec) REXSYS_WARN("[perf] session_log: could not delete old session {}: {}", name, ec.message());
  }
}

// The settings the launcher shows, by the launcher's names, and the SDK's
// settings that hold them (GraphicsSettings.EngineNames in the launcher).
inline constexpr std::pair<const char*, const char*> kSettings[] = {
    {"gpu_plugin", "gpu.driver"},
    {"resolution_scale", "gpu.resolution_scale_x"},
    {"window_width", "ui.window_width"},
    {"window_height", "ui.window_height"},
    {"fullscreen", "ui.fullscreen"},
    {"vsync", "gpu.vsync"},
    {"frame_limit", "gpu.xenos.guest_frame_limit"},
    {"host_frame_limit", "gpu.frame_limit"},
    {"swap_post_effect", "gpu.xenos.swap_post_effect"},
    {"anisotropic_override", "gpu.anisotropic_override"},
    {"frame_recorder", "gpu.xenos.frame_recorder"}};

// The setting's value now, as the launcher writes it.
inline std::string LauncherText(std::string_view name) {
  const auto setting = std::ranges::find(kSettings, name, [](const auto& s) { return s.first; });
  if (setting == std::end(kSettings)) return {};
  const std::string text = SettingText(setting->second);
  if (name == "gpu_plugin") return text == "vulkan" ? "xenos-vulkan" : "xenos";
  return text;
}

inline uint64_t PresentCount() {
  const rex::gpu::IGraphicsSystem* graphics = REX_GRAPHICS();
  return graphics ? graphics->GetFrameStats().present_count : 0;
}

// Running totals over the session, for the summary.
struct Totals {
  std::vector<double> all_ms;
  uint64_t all_stutters = 0;
  double all_stutter_ms = 0.0;
  perf::GameplayTotals gameplay;
};

class Writer {
 public:
  explicit Writer(Options options) : options_(std::move(options)) {}

  bool Open() {
    std::error_code ec;
    const std::filesystem::path sessions = options_.data_root / "perf" / "sessions";
    std::filesystem::create_directories(sessions, ec);
    if (ec) {
      REXSYS_WARN("[perf] session_log: could not create {}: {}", sessions.string(), ec.message());
      return false;
    }
    PruneSessions(sessions, options_.keep);
    std::string name = perf::SessionFolderName(NowLocal());
    folder_ = sessions / name;
    // Two starts in one second (a quick restart): add a suffix.
    for (int n = 2; std::filesystem::exists(folder_, ec); ++n)
      folder_ = sessions / (name + "_" + std::to_string(n));
    std::filesystem::create_directories(folder_, ec);
    if (ec) return false;
    frames_.open(folder_ / "frames.csv", std::ios::binary | std::ios::trunc);
    seconds_.open(folder_ / "seconds.csv", std::ios::binary | std::ios::trunc);
    if (!frames_ || !seconds_) return false;
    frames_ << "t_ms,frame_ms,idle_ms,reg_wait_ms,limiter_ms,draw_ms,fence_wait_ms,"
               "pipeline_wait_ms,present_ms,draws,texture_loads,upload_kb,shaders,pipelines,"
               "state\n";
    seconds_ << "t_s,frames,fps,p99_ms,max_ms,stutters,presents,cpu_pct,rss_mb,state\n";
    started_ = NowLocalIso();
    pc_ = ReadPcInfo();
    settings_fable2_ = ReadText(options_.data_root / "fable2_config.toml");
    settings_sdk_ = ReadText(options_.data_root / "fable_2.toml");
    for (const auto& [name, engine_name] : kSettings)
      settings_.push_back({name, LauncherText(name), ""});
    const std::string limit = LauncherText("frame_limit");
    target_ms_ = 0.0;
    try {
      const int fps = std::stoi(limit);
      if (fps > 0) target_ms_ = 1000.0 / fps;
    } catch (...) {
    }
    WriteSessionJson(false);
    last_process_ = ReadProcessSample();
    second_start_ = std::chrono::steady_clock::now();
    last_presents_ = PresentCount();
    REXSYS_INFO("[perf] session_log: writing {}", folder_.string());
    return true;
  }

  // Takes the new frames; once a second also writes them out.
  void Poll() {
    const perf::GameState state = perfstate::Current();
    for (;;) {
      const uint32_t got = rex_frame_recorder_read(&cursor_, batch_, kReadBatch);
      for (uint32_t i = 0; i < got; ++i) AddFrame(batch_[i], state);
      if (got < kReadBatch) break;
    }
    const auto now = std::chrono::steady_clock::now();
    if (now - second_start_ >= std::chrono::seconds(1)) EndSecond(now, state);
  }

  void Close() {
    Poll();
    EndSecond(std::chrono::steady_clock::now(), perfstate::Current());
    frames_.close();
    seconds_.close();
    totals_.gameplay.Finish();
    WriteSessionJson(true);
    REXSYS_INFO("[perf] session_log: {} frames ({} of gameplay) in {}", totals_.all_ms.size(),
                totals_.gameplay.frame_ms().size(), folder_.string());
  }

 private:
  void AddFrame(const FrameRecord& row, perf::GameState state) {
    if (!have_first_) {
      have_first_ = true;
      first_end_us_ = row.end_us;
    }
    const double t_ms = static_cast<double>(row.end_us - first_end_us_) / 1000.0;
    const double frame_ms = row.frame_us / 1000.0;
    auto ms = [&row](FrameZone zone) { return row.zone_us[Zone(zone)] / 1000.0; };
    char line[256];
    std::snprintf(line, sizeof(line),
                  "%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%u,%u,%u,%u,%u,%c\n", t_ms,
                  frame_ms, ms(FrameZone::kIdle), ms(FrameZone::kRegWait),
                  ms(FrameZone::kLimiter), ms(FrameZone::kDraw), ms(FrameZone::kFenceWait),
                  ms(FrameZone::kPipelineWait), ms(FrameZone::kPresent),
                  row.zone_calls[Zone(FrameZone::kDraw)], row.events.texture_loads,
                  row.events.upload_kb, row.events.shader_translations,
                  row.events.pipelines_created, static_cast<char>(state));
    pending_frames_ += line;

    const bool stutter = detector_.Add(frame_ms);
    totals_.all_ms.push_back(frame_ms);
    if (stutter) {
      ++totals_.all_stutters;
      totals_.all_stutter_ms += frame_ms;
    }
    perf::ZoneMeans z;
    z.frame_ms = frame_ms;
    z.limiter_ms = ms(FrameZone::kLimiter);
    z.reg_wait_ms = ms(FrameZone::kRegWait);
    z.fence_wait_ms = ms(FrameZone::kFenceWait);
    z.idle_ms = ms(FrameZone::kIdle);
    z.pipeline_wait_ms = ms(FrameZone::kPipelineWait);
    totals_.gameplay.Add(state, t_ms / 1000.0, z, stutter);
#ifdef _WIN32
    interval_.idle_us += row.zone_us[Zone(FrameZone::kIdle)];
    interval_.fence_us += row.zone_us[Zone(FrameZone::kFenceWait)];
    interval_.pipeline_us += row.zone_us[Zone(FrameZone::kPipelineWait)];
    interval_.submit_us += row.zone_us[Zone(FrameZone::kEndSubmission)];
    interval_.shaders += row.events.shader_translations;
    interval_.pipelines += row.events.pipelines_created;
#endif
    second_ms_.push_back(frame_ms);
    if (stutter) ++second_stutters_;
  }

  void EndSecond(std::chrono::steady_clock::time_point now, perf::GameState state) {
    const double elapsed = std::chrono::duration<double>(now - second_start_).count();
    if (elapsed <= 0.0) return;
    second_start_ = now;
    seconds_elapsed_ += elapsed;
    const uint64_t count = PresentCount();
    const uint64_t presents = count > last_presents_ ? count - last_presents_ : 0;
    last_presents_ = count;
    const ProcessSample process = ReadProcessSample();
    double cpu_pct = -1.0;
    if (process.cpu_seconds >= 0.0 && last_process_.cpu_seconds >= 0.0 && pc_.logical_cores) {
      cpu_pct = 100.0 * (process.cpu_seconds - last_process_.cpu_seconds) /
                (elapsed * pc_.logical_cores);
    }
#ifdef _WIN32
    if (liveperf::Panel().Requested()) {
      liveperf::Snapshot snapshot;
      snapshot.sampled = now;
      snapshot.state = state;
      snapshot.interval = interval_;
      snapshot.frames = second_ms_.size();
      snapshot.lows = liveperf::Recent(totals_.gameplay.frame_ms());
      snapshot.gameplay_stutters = totals_.gameplay.stutters();
      snapshot.load_stutters = totals_.gameplay.transition_stutters();
      snapshot.process_ms = liveperf::CpuPerFrame(last_process_.cpu_seconds, process.cpu_seconds,
                                                   snapshot.frames);
      const auto threads = liveperf::SampleThreads(last_threads_);
      for (size_t i = 0; i < threads.size(); ++i)
        snapshot.thread_ms[i] = liveperf::ThreadPerFrame(last_threads_[i], threads[i], snapshot.frames);
      last_threads_ = threads;
      liveperf::Panel().Publish(snapshot);
    } else {
      last_threads_ = {};
    }
    interval_ = {};
#endif
    last_process_ = process;
    const perf::FrameStats s = perf::ComputeStats(second_ms_, second_stutters_, 0.0, 0.0);
    char line[256];
    std::snprintf(line, sizeof(line), "%.1f,%llu,%.2f,%.3f,%.3f,%llu,%llu,%.1f,%.1f,%c\n",
                  seconds_elapsed_, static_cast<unsigned long long>(second_ms_.size()),
                  static_cast<double>(second_ms_.size()) / elapsed, std::max(0.0, s.p99_ms),
                  std::max(0.0, s.max_ms), static_cast<unsigned long long>(second_stutters_),
                  static_cast<unsigned long long>(presents), cpu_pct, process.rss_mb,
                  static_cast<char>(state));
    seconds_ << line;
    frames_ << pending_frames_;
    pending_frames_.clear();
    frames_.flush();
    seconds_.flush();
    second_ms_.clear();
    second_stutters_ = 0;
    NoteSettings();
  }

  // Keeps the settings that change while the game runs. Saved at once, so a
  // session cut short has them too.
  void NoteSettings() {
    bool news = false;
    for (perf::TrackedSetting& setting : settings_) {
      if (!setting.Note(LauncherText(setting.name))) continue;
      news = true;
      // No single rhythm to measure pacing against any more.
      if (setting.name == "frame_limit") target_ms_ = 0.0;
    }
    if (news) WriteSessionJson(false);
  }

  void WriteSessionJson(bool complete) {
    using perf::JsonNumber;
    using perf::JsonString;
    std::string j = "{\n";
    j += "  \"format\": " + std::to_string(kFormat) + ",\n";
    j += "  \"complete\": " + std::string(complete ? "true" : "false") + ",\n";
    j += "  \"start\": " + JsonString(started_) + ",\n";
    j += "  \"end\": " + (complete ? JsonString(NowLocalIso()) : std::string("null")) + ",\n";
    j += "  \"build\": {\"version\": " + JsonString(BuildInfo(options_.exe_dir, "version")) +
         ", \"commit\": " + JsonString(BuildInfo(options_.exe_dir, "commit")) +
         ", \"renderer\": " + JsonString(branding::RendererName()) + "},\n";
    j += "  \"pc\": {\"os\": " + JsonString(pc_.os) + ", \"cpu\": " + JsonString(pc_.cpu) +
         ", \"logical_cores\": " + std::to_string(pc_.logical_cores) +
         ", \"performance_cores\": " +
         (pc_.performance_cores < 0 ? "null" : std::to_string(pc_.performance_cores)) +
         ", \"efficiency_cores\": " +
         (pc_.efficiency_cores < 0 ? "null" : std::to_string(pc_.efficiency_cores)) +
         ", \"ram_mb\": " + std::to_string(pc_.ram_mb) + "},\n";
    // The settings as the game started with them, those that changed while it
    // ran, then both files as they were when the game started.
    std::string started, changed;
    for (const perf::TrackedSetting& setting : settings_) {
      started += (started.empty() ? "" : ", ") + JsonString(setting.name) + ": " +
                 JsonString(setting.start);
      if (!setting.changed_to.empty())
        changed += (changed.empty() ? "" : ", ") + JsonString(setting.name) + ": " +
                   JsonString(setting.changed_to);
    }
    j += "  \"settings\": {" + started + "},\n";
    j += "  \"settings_changed\": {" + changed + "},\n";
    j += "  \"settings_files\": {\"fable2_config.toml\": " + JsonString(settings_fable2_) +
         ", \"fable_2.toml\": " + JsonString(settings_sdk_) + "},\n";
    if (complete) {
      const perf::FrameStats all = perf::ComputeStats(totals_.all_ms, totals_.all_stutters,
                                                      totals_.all_stutter_ms, target_ms_);
      const perf::FrameStats gameplay =
          perf::ComputeStats(totals_.gameplay.frame_ms(), totals_.gameplay.stutters(),
                             totals_.gameplay.stutter_ms(), target_ms_);
      const perf::ZoneMeans z = totals_.gameplay.Means();
      j += "  \"summary\": {\n";
      j += "    \"target_ms\": " + JsonNumber(target_ms_ > 0.0 ? target_ms_ : -1.0) + ",\n";
      j += "    \"frames_dropped\": " + std::to_string(cursor_.dropped) + ",\n";
      j += "    \"all\": " + perf::StatsJson(all) + ",\n";
      j += "    \"gameplay\": " + perf::StatsJson(gameplay) + ",\n";
      j += "    \"gameplay_zones_ms\": {\"limiter\": " + JsonNumber(z.limiter_ms) +
           ", \"reg_wait\": " + JsonNumber(z.reg_wait_ms) +
           ", \"fence_wait\": " + JsonNumber(z.fence_wait_ms) +
           ", \"idle\": " + JsonNumber(z.idle_ms) +
           ", \"pipeline_wait\": " + JsonNumber(z.pipeline_wait_ms) + "},\n";
      j += "    \"limited_by\": " + JsonString(perf::LimitedBy(z)) + "\n";
      j += "  }\n";
    } else {
      j += "  \"summary\": null\n";
    }
    j += "}\n";
    // Written next to the file and moved over it, so a crash mid-write leaves
    // the previous version.
    std::error_code ec;
    const std::filesystem::path path = folder_ / "session.json";
    const std::filesystem::path temp = folder_ / "session.json.tmp";
    {
      std::ofstream file(temp, std::ios::binary | std::ios::trunc);
      if (!file) return;
      file << j;
    }
    std::filesystem::rename(temp, path, ec);
    if (ec) REXSYS_WARN("[perf] session_log: could not write session.json: {}", ec.message());
  }

  Options options_;
  std::filesystem::path folder_;
  std::ofstream frames_;
  std::ofstream seconds_;
  std::string pending_frames_;
  std::string started_;
  std::string settings_fable2_;
  std::string settings_sdk_;
  PcInfo pc_;
  std::vector<perf::TrackedSetting> settings_;
  double target_ms_ = 0.0;
  rex::perf::FrameRecorderCursor cursor_{};
  FrameRecord batch_[kReadBatch];
  bool have_first_ = false;
  uint64_t first_end_us_ = 0;
  perf::StutterDetector detector_;
  Totals totals_;
  std::vector<double> second_ms_;
  uint64_t second_stutters_ = 0;
  double seconds_elapsed_ = 0.0;
  std::chrono::steady_clock::time_point second_start_{};
  uint64_t last_presents_ = 0;
  ProcessSample last_process_;
#ifdef _WIN32
  liveperf::Interval interval_;
  liveperf::Threads last_threads_{};
#endif
};

inline std::atomic<bool>& Running() {
  static std::atomic<bool> value{false};
  return value;
}
inline std::thread& Worker() {
  static std::thread thread;
  return thread;
}

}  // namespace detail

// Starts the writer thread (a no-op when it already runs).
inline void Start(Options options) {
  if (detail::Running().exchange(true)) return;
#ifdef _WIN32
  liveperf::Panel().Publish({});
#endif
  perfstate::Reset();
  perfstate::SetWanted(true);
  detail::Worker() = std::thread([options = std::move(options)]() mutable {
    auto writer = std::make_unique<detail::Writer>(std::move(options));
    if (!writer->Open()) {
      REXSYS_WARN("[perf] session_log: could not start the session log");
      perfstate::SetWanted(false);
      return;
    }
    while (detail::Running().load(std::memory_order_relaxed)) {
      std::this_thread::sleep_for(std::chrono::milliseconds(kPollMs));
      writer->Poll();
    }
    writer->Close();
  });
}

// Stops the writer, which finishes the session's files, and joins it (OnShutdown).
inline void Stop() {
  detail::Running().store(false);
  if (detail::Worker().joinable()) detail::Worker().join();
  perfstate::SetWanted(false);
}

}  // namespace fable2::perfsession
