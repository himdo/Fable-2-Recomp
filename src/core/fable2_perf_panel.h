// Extra F3 window. The writer owns sampling, filtering and sorting.
#pragma once

#include <imgui.h>
#include <imgui_internal.h>
#include <rex/perf/frame_recorder.h>
#include <rex/ui/ui_system.h>

#include "fable2_live_perf.h"
#include "fable2_perf_state.h"
#include "game_locales.h"

namespace fable2::liveperf {

struct Labels {
  std::string locale;
  std::string title;
  std::string waiting;
  std::string off;
  std::string gameplay;
  std::string other;
  std::string menu;
  std::string photo;
  std::string stutters;
  std::string frames;
  std::string average;
  std::string second;
  std::string cpu;
  std::string waits;
  std::string idle;
  std::string fence;
  std::string pipeline;
  std::string submit;
  std::string shaders;
  std::string pipelines;
  std::string noFrames;
  std::string threadGame;
  std::string thread3D;
  std::string threadGpu;

  void Update() {
    const auto current = fable2::menu::LastGuestLocale();
    if (current == locale && !title.empty()) return;
    locale = current;
    auto get = [&](const char* id) { return fable2::menu::ResolveGameTextNarrow(id, locale); };
    title = get("Game_F3_Title");
    waiting = get("Game_F3_Waiting");
    off = get("Game_F3_Off");
    gameplay = get("Game_F3_Gameplay");
    other = get("Game_F3_Other");
    menu = get("Game_F3_Menu");
    photo = get("Game_F3_Photo");
    stutters = get("Game_F3_Stutters");
    frames = get("Game_F3_Frames");
    average = get("Game_F3_Average");
    second = get("Game_F3_Second");
    cpu = get("Game_F3_Cpu");
    waits = get("Game_F3_Waits");
    idle = get("Game_F3_Idle");
    fence = get("Game_F3_Fence");
    pipeline = get("Game_F3_Pipeline");
    submit = get("Game_F3_Submit");
    shaders = get("Game_F3_Shaders");
    pipelines = get("Game_F3_Pipelines");
    noFrames = get("Game_F3_NoFrames");
    threadGame = get("Game_F3_ThreadGame");
    thread3D = get("Game_F3_Thread3D");
    threadGpu = get("Game_F3_ThreadGpu");
    title += "###Fable2FrameMetrics";
  }

  const char* State(perf::GameState state) const {
    switch (state) {
      case perf::GameState::kGameplay: return gameplay.c_str();
      case perf::GameState::kMenu: return menu.c_str();
      case perf::GameState::kPhotoMode: return photo.c_str();
      default: return other.c_str();
    }
  }
};

inline void DrawPanel() {
  using namespace std::chrono;
  static Labels labels;
  static Snapshot data;
  static steady_clock::time_point next_labels{};
  const auto now = steady_clock::now();
  if (now >= next_labels) {
    labels.Update();
    next_labels = now + seconds(1);
  }
  Panel().Request(data);
  const auto& io = ImGui::GetIO();
  ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 10, 10), ImGuiCond_FirstUseEver, ImVec2(1, 0));
  ImGui::SetNextWindowBgAlpha(0.80f);
  if (ImGui::Begin(labels.title.c_str(), nullptr,
                   ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing)) {
    if (!perfstate::Wanted() || !rex::perf::FrameRecorderLevel()) {
      ImGui::TextUnformatted(labels.off.c_str());
      ImGui::TextUnformatted("1% low      --\n0.1% low    --");
    } else if (data.sampled == steady_clock::time_point{} || now - data.sampled > seconds(3)) {
      ImGui::TextUnformatted(labels.waiting.c_str());
      ImGui::TextUnformatted("1% low      --\n0.1% low    --");
    } else {
      const auto& low = data.lows;
      ImGui::Text("%s: %llu", labels.frames.c_str(), static_cast<unsigned long long>(low.frames));
      if (low.avg_fps > 0)
        ImGui::Text("%s %.1f FPS", labels.average.c_str(), low.avg_fps);
      if (low.low1_fps > 0)
        ImGui::Text("1%% low      %.1f FPS", low.low1_fps);
      else
        ImGui::TextUnformatted("1% low      --");
      if (low.low01_fps > 0)
        ImGui::Text("0.1%% low    %.1f FPS", low.low01_fps);
      else
        ImGui::Text("0.1%% low    --  (%llu/%llu)", static_cast<unsigned long long>(low.frames),
                    static_cast<unsigned long long>(perf::kMinFramesFor01Low));
      if (low.frames)
        ImGui::Text("P99 %.1f ms    Max %.1f ms", low.p99_ms, low.max_ms);
      ImGui::Separator();
      ImGui::TextUnformatted(labels.stutters.c_str());
      ImGui::Text("%s %llu    %s %llu", labels.gameplay.c_str(),
                  static_cast<unsigned long long>(data.gameplay_stutters), labels.other.c_str(),
                  static_cast<unsigned long long>(data.load_stutters));
      ImGui::Separator();
      ImGui::Text("%s (%s)", labels.second.c_str(), labels.State(data.state));
      if (data.frames) {
        if (data.process_ms >= 0)
          ImGui::Text("%s %.2f ms", labels.cpu.c_str(), data.process_ms);
        const char* names[] = {labels.threadGame.c_str(), labels.thread3D.c_str(),
                               labels.threadGpu.c_str()};
        for (size_t i = 0; i < data.thread_ms.size(); ++i) {
          if (data.thread_ms[i] >= 0) ImGui::Text("  %s %.2f ms", names[i], data.thread_ms[i]);
        }
        const auto& v = data.interval;
        const double scale = 0.001 / static_cast<double>(data.frames);
        ImGui::TextUnformatted(labels.waits.c_str());
        ImGui::Text("  %s %.2f ms    %s %.2f ms", labels.idle.c_str(), v.idle_us * scale,
                    labels.fence.c_str(), v.fence_us * scale);
        ImGui::Text("  %s %.2f ms", labels.pipeline.c_str(), v.pipeline_us * scale);
        ImGui::Text("%s %.2f ms", labels.submit.c_str(), v.submit_us * scale);
        ImGui::Text("%s %llu    %s %llu", labels.shaders.c_str(),
                    static_cast<unsigned long long>(v.shaders), labels.pipelines.c_str(),
                    static_cast<unsigned long long>(v.pipelines));
      } else {
        ImGui::TextUnformatted(labels.noFrames.c_str());
      }
    }
  }
  ImGui::End();
}

// Shows the panel while the SDK's debug overlay (F3) is open, which has no hook of its own.
class PanelDialog final : public rex::ui::DialogBase {
 protected:
  // The SDK draws the dialogs at every present; the panel needs no repaint of its own.
  bool NeedsContinuousPaint() const override { return false; }

  // Always true: false would remove the dialog for good.
  bool Draw(ImGuiIO&) override {
    const ImGuiWindow* debug = ImGui::FindWindowByName("Debug##overlay");
    if (debug && debug->WasActive) DrawPanel();
    return true;
  }
};

}  // namespace fable2::liveperf
