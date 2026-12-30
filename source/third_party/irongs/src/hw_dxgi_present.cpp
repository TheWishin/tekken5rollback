// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 IronGS Core contributors
#include "hw_dxgi_present.hpp"

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <dxgi1_6.h>
#include <wrl/client.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>

#include "config/irongs_config.hpp"
#include "hw_present_latency.hpp"
#include "hw_present_mode.hpp"
#include "hw_present_spacing.hpp"
#include "hw_shared_present.hpp"

namespace coregs::dxgi {
namespace {

using Microsoft::WRL::ComPtr;
using ::irongs::config::Is;
using ::irongs::config::Raw;
using ::irongs::config::Switch;

constexpr std::uint32_t kPicturesInFlight = 2;  // presents_in_flight
constexpr std::size_t kSpacedPictures = 2;
constexpr DWORD kDisplayWaitMs = 100;  // no room in the display's queue for this long: the picture is not shown

std::string hresult_text(long hr) {
  char text[24];
  std::snprintf(text, sizeof text, "0x%08lX", static_cast<unsigned long>(hr));
  return text;
}
bool ok(HRESULT hr, const char *what, std::string &error) {
  if (SUCCEEDED(hr)) return true;
  error = std::string(what) + " failed " + hresult_text(hr);
  return false;
}

unsigned long long u(std::uint64_t v) { return static_cast<unsigned long long>(v); }

}  // namespace

struct Presenter::Impl {
  std::unique_ptr<Api> api;
  bool created = false, sized = false;
  ComPtr<IDXGISwapChain2> swapchain;
  ComPtr<IDXGISwapChainMedia> media;  // says whether Windows composes the window
  HANDLE room = nullptr;  // DXGI's frame latency waitable object
  HWND window = nullptr;
  std::uint32_t width = 0, height = 0;
  UINT swapchainFlags = 0;
  ironpresent::Intent want = ironpresent::Intent::lowest_latency;
  ironpresent::DxgiPlan plan{};
  ironpresent::Method method = ironpresent::Method::mailbox;

  std::uint64_t submissions = 0, calls = 0, requests = 0, leftOut = 0;  // GS thread
  std::atomic<std::uint64_t> shown{0}, failed{0}, hidden{0};
  std::atomic<std::uint64_t> notShown[static_cast<std::size_t>(ironpresent::NotShown::count)] = {};
  void drop(ironpresent::NotShown why) { ++notShown[static_cast<std::size_t>(why)]; }
  std::uint64_t dropped() const {
    std::uint64_t n = 0;
    for (const auto &count : notShown) n += count.load(std::memory_order_relaxed);
    return n;
  }
  double gsStepUs = 0;  // GS thread
  std::atomic<std::uint64_t> displayWaitNs{0}, presentCallNs{0}, presentCallLongestNs{0};
  bool lostReported = false;

  const bool latencyControlOn = !Is(Switch::COREGS_HW_LATENCY_CONTROL, "0");
  const bool phaseGuardOn = !Is(Switch::COREGS_HW_PRESENT_PHASE_GUARD, "0");
  coregs::PresentLatencyControl latencyControl;

  // ---- The clock of the shown times: the performance counter, which is also DXGI's ------------------------------------------
  std::int64_t counterStart = 0;
  double counterToMs = 0.0;
  double ms_of(std::int64_t counter) const { return static_cast<double>(counter - counterStart) * counterToMs; }
  double now_ms() const {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return ms_of(now.QuadPart);
  }

  // ---- Creation -----------------------------------------------------------------------------------------------------------
  bool create_objects(std::string &error) {
    if (created) return true;
    LARGE_INTEGER value;
    QueryPerformanceFrequency(&value);
    counterToMs = 1000.0 / static_cast<double>(value.QuadPart);
    QueryPerformanceCounter(&value);
    counterStart = value.QuadPart;
    return created = api->create(error);
  }

  bool create_swapchain(std::string &error) {
    plan = ironpresent::dxgi_plan(want, api->tearing());
    // Two images with vsync make the copy wait for the one on screen (IN-511); COREGS_HW_SWAPCHAIN_IMAGES is the A/B.
    if (const char *forced = Raw(Switch::COREGS_HW_SWAPCHAIN_IMAGES)) plan.buffers = static_cast<std::uint32_t>(std::atoi(forced));
    plan.buffers = std::clamp(plan.buffers, 2u, kMaxBuffers);
    method = plan.allow_tearing ? ironpresent::Method::immediate : plan.sync_interval != 0 ? ironpresent::Method::fifo : ironpresent::Method::mailbox;
    if (want == ironpresent::Intent::unsynchronised && !plan.allow_tearing) {
      std::fprintf(stderr, "[ironpresent] this system has no tearing presents: every picture is shown whole\n");
    }
    swapchainFlags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT | (plan.allow_tearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0u);
    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = width;
    desc.Height = height;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;  // the PS2's output is display-referred (chapter 12.5)
    desc.SampleDesc = {1, 0};
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = plan.buffers;
    desc.Scaling = DXGI_SCALING_NONE;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
    desc.Flags = swapchainFlags;
    ComPtr<IDXGISwapChain1> fresh;
    IDXGIFactory2 *const factory = api->factory();
    if (!ok(factory->CreateSwapChainForHwnd(api->swapchain_device(), window, &desc, nullptr, nullptr, &fresh), "CreateSwapChainForHwnd", error) ||
        !ok(fresh.As(&swapchain), "IDXGISwapChain2", error)) return false;
    factory->MakeWindowAssociation(window, DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES);  // the host's window is the host's
    if (!ok(swapchain->SetMaximumFrameLatency(plan.maximum_frame_latency), "SetMaximumFrameLatency", error)) return false;
    room = swapchain->GetFrameLatencyWaitableObject();
    swapchain.As(&media);
    return size_buffers(error);
  }
  bool size_buffers(std::string &error) {
    if (!api->size(swapchain.Get(), plan.buffers, width, height, error)) return false;
    sized = true;
    std::fprintf(stderr, "[ironpresent] DXGI flip-discard swapchain %ux%u: %u buffers, sync interval %u, tearing %s, frame latency %u: %s\n", width, height,
                 plan.buffers, plan.sync_interval, plan.allow_tearing ? "allowed" : "never", plan.maximum_frame_latency, ironpresent::name(method));
    return true;
  }
  bool client_size() {
    RECT client{};
    GetClientRect(window, &client);
    width = static_cast<std::uint32_t>(std::max<LONG>(client.right - client.left, 0));
    height = static_cast<std::uint32_t>(std::max<LONG>(client.bottom - client.top, 0));
    return width != 0 && height != 0;
  }
  void release_buffers() {
    sized = false;
    api->release();
  }
  void close_swapchain() {
    release_buffers();
    if (room) CloseHandle(room);
    room = nullptr;
    media.Reset();
    swapchain.Reset();
  }

  // ---- The presentation thread ----------------------------------------------------------------------------------------------
  struct Picture {
    std::uint32_t slot;
    std::uint64_t call;
    std::chrono::steady_clock::time_point arrival;
    bool spaced;
  };
  std::thread presenterThread;
  std::mutex mutex;  // the queue below
  std::condition_variable changed;
  std::deque<Picture> queue;
  bool busy = false, stopping = false;
  std::uint32_t slotsHeld = 0;
  coregs::PresentSpacing spacing;
  // A/B: "0" none (G5), "g6" the G6 cushion (it saw only the pictures replaced, and the GS thread still let two be on their way),
  // anything else G7's: it counts the pictures lost at the door too, and lets one more be on its way while it is up.
  const bool cushionOn = !Is(Switch::COREGS_HW_PRESENT_CUSHION, "0");
  const bool cushionG6 = Is(Switch::COREGS_HW_PRESENT_CUSHION, "g6");
  ironpresent::Cushion cushion;  // presentation thread
  std::atomic<std::uint32_t> cushionDepth{0};  // cushion.pictures(), for the GS thread
  std::atomic<std::uint64_t> doorLost{0};      // pictures the GS thread could not hand over
  std::uint64_t doorSeen = 0;                  // presentation thread
  // G7: what tells the causes apart where a test cannot be watched (the ROG Ally X). Arrivals closer than half a refresh; waits
  // for the display longer than a refresh and a quarter; the longest copy into the swapchain's image, with its lock.
  std::atomic<std::uint64_t> closeArrivals{0}, longDisplayWaits{0}, copyLongestNs{0};
  std::atomic<std::int64_t> refreshUs{0};  // learnt by the thread of the shown times
  std::chrono::steady_clock::time_point lastArrival{};  // GS thread
  HANDLE holdTimer = nullptr;
  std::atomic<std::int64_t> holdUs{0};  // PhaseGuard's, set by the thread of the shown times

  static void sleep_us(HANDLE timer, std::int64_t us) {
    if (us <= 0) return;
    LARGE_INTEGER due{};
    due.QuadPart = -us * 10;  // relative, in 100 ns units
    if (timer && SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(timer, INFINITE);
    else std::this_thread::sleep_for(std::chrono::microseconds(us));
  }
  static std::int64_t us_until(std::chrono::steady_clock::time_point when) {
    return std::chrono::duration_cast<std::chrono::microseconds>(when - std::chrono::steady_clock::now()).count();
  }

  void presenter_worker() {
    std::uint32_t finished = UINT32_MAX;
    for (;;) {
      Picture picture{};
      std::int64_t place = 0;
      {
        std::unique_lock<std::mutex> lock(mutex);
        busy = false;
        if (finished != UINT32_MAX) slotsHeld &= ~(1u << finished);
        changed.notify_all();
        changed.wait(lock, [&] { return stopping || !queue.empty(); });
        if (queue.empty()) return;
        picture = queue.front();
        queue.pop_front();
        busy = true;
        if (picture.spaced) {
          place = spacing.place(std::chrono::duration_cast<std::chrono::microseconds>(picture.arrival.time_since_epoch()).count(), !queue.empty());
        }
      }
      if (picture.spaced) {
        const auto when = std::chrono::steady_clock::time_point(std::chrono::microseconds(place));
        sleep_us(holdTimer, us_until(when));
      } else if (const std::int64_t hold = holdUs.load(std::memory_order_relaxed); hold > 0) {
        sleep_us(holdTimer, us_until(picture.arrival + std::chrono::microseconds(hold)));
      }
      const auto start = std::chrono::steady_clock::now();
      const bool hasRoom = WaitForSingleObjectEx(room, kDisplayWaitMs, FALSE) == WAIT_OBJECT_0;
      const auto waitedNs = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count());
      displayWaitNs += waitedNs;
      if (const std::int64_t refresh = refreshUs.load(std::memory_order_relaxed); refresh > 0 && waitedNs > static_cast<std::uint64_t>(refresh) * 1250u) ++longDisplayWaits;
      if (hasRoom && method != ironpresent::Method::fifo && !picture.spaced) {
        // A newer picture came while this one waited for the display: it takes its place, as in a mailbox.
        const std::lock_guard<std::mutex> lock(mutex);
        bool lost = false;
        while (queue.size() > cushion.pictures() && !queue.front().spaced) {
          lost = true;
          slotsHeld &= ~(1u << picture.slot);
          drop(ironpresent::NotShown::replaced);
          picture = queue.front();
          queue.pop_front();
        }
        if (!cushionG6) {
          const std::uint64_t door = doorLost.load(std::memory_order_relaxed);
          lost = lost || door != doorSeen;
          doorSeen = door;
        }
        if (cushionOn && cushion.picture(lost)) cushionDepth.store(cushionG6 ? 0u : static_cast<std::uint32_t>(cushion.pictures()), std::memory_order_relaxed);
      }
      finished = picture.slot;
      if (hasRoom) show(picture);
      else drop(ironpresent::NotShown::no_room);
    }
  }

  // Experiment (G7): a slower way to the display, as measured on the ROG Ally X's DX11, where the bench cannot go.
  const std::int64_t slowShowUs = Raw(Switch::COREGS_HW_PRESENT_SLOW_SHOW_US) ? std::atoll(Raw(Switch::COREGS_HW_PRESENT_SLOW_SHOW_US)) : 0;
  void show(const Picture &picture) {
    const double copyStart = now_ms();
    if (slowShowUs > 0) sleep_us(holdTimer, slowShowUs);
    api->show(picture.slot);
    const double start = now_ms();
    const auto copyNs = static_cast<std::uint64_t>((start - copyStart) * 1.0e6);
    if (copyNs > copyLongestNs.load(std::memory_order_relaxed)) copyLongestNs = copyNs;
    HRESULT hr;
    UINT id = 0;
    {
      const std::lock_guard<std::mutex> lock(swapchainMutex);
      hr = swapchain->Present(plan.sync_interval, plan.allow_tearing ? DXGI_PRESENT_ALLOW_TEARING : 0u);
      if (SUCCEEDED(hr)) swapchain->GetLastPresentCount(&id);
    }
    const double end = now_ms();
    const auto ns = static_cast<std::uint64_t>((end - start) * 1.0e6);
    presentCallNs += ns;
    presentCallLongestNs = std::max(presentCallLongestNs.load(), ns);
    if (FAILED(hr)) {
      ++failed;
      if (!lostReported) {
        lostReported = true;
        std::fprintf(stderr, "[ironpresent] Present failed %s (device: %s)\n", hresult_text(hr).c_str(), hresult_text(api->lost()).c_str());
      }
      return;
    }
    ++shown;
    if (hr == DXGI_STATUS_OCCLUDED) ++hidden;  // covered, minimised or locked: Windows does not show it, and its times mean nothing
    if (!shownThread.joinable() && (latencyControlOn || phaseGuardOn || frametimePath)) shownThread = std::thread([this] { shown_worker(); });
    if (shownThread.joinable()) {
      {
        const std::lock_guard<std::mutex> lock(shownMutex);
        shownQueue.push_back({id, picture.call, start, end - start, hr == DXGI_STATUS_OCCLUDED});
      }
      shownChanged.notify_all();
    }
  }

  // ---- The shown times ------------------------------------------------------------------------------------------------------
  struct Asked { std::uint64_t id, call; double presentMs, callMs; bool hidden; };
  std::atomic<bool> abandonShown{false};  // the swapchain is about to change: nobody waits for the times of what is on its way
  std::mutex swapchainMutex;  // Present and GetFrameStatistics
  std::thread shownThread;
  std::mutex shownMutex;
  std::condition_variable shownChanged;
  std::deque<Asked> shownQueue;
  bool shownStop = false, shownBusy = false;
  ironpresent::PhaseGuard phaseGuard;
  ironpresent::Report report;
  std::atomic<std::uint64_t> heldSoFar{0};
  const char *frametimePath = Raw(Switch::COREGS_HW_FRAMETIME_LOG);
  std::FILE *frametimeFile = nullptr;

  // While Windows composes the window DXGI's counts are its composer's and not this window's: no rule acts on those times. (A
  // window wholly covered by another is not shown at all: Windows drops its pictures, and the counts jump by whole seconds.)
  bool composed_by_windows() {
    DXGI_FRAME_STATISTICS_MEDIA at{};
    const std::lock_guard<std::mutex> lock(swapchainMutex);
    return media && SUCCEEDED(media->GetFrameStatisticsMedia(&at)) && at.CompositionMode == DXGI_FRAME_PRESENTATION_MODE_COMPOSED;
  }
  std::uint64_t composedPictures = 0;  // shown times thread

  // When the presentation `id` reached the screen, 0 when DXGI does not say within half a second. One replaced by a newer
  // picture gets that one's time, as VK_KHR_present_wait2 gives it.
  double wait_until_shown(std::uint64_t id, HANDLE timer, double &refreshMs) {
    const double limit = now_ms() + 500.0;
    for (;;) {
      DXGI_FRAME_STATISTICS at{};
      HRESULT hr;
      {
        const std::lock_guard<std::mutex> lock(swapchainMutex);
        hr = swapchain ? swapchain->GetFrameStatistics(&at) : E_FAIL;
      }
      if (SUCCEEDED(hr) && at.SyncQPCTime.QuadPart != 0 && at.PresentCount != 0) {
        if (lastSync.SyncQPCTime.QuadPart != 0 && at.SyncRefreshCount > lastSync.SyncRefreshCount) {
          refreshMs = (ms_of(at.SyncQPCTime.QuadPart) - ms_of(lastSync.SyncQPCTime.QuadPart)) / (at.SyncRefreshCount - lastSync.SyncRefreshCount);
          refreshUs.store(static_cast<std::int64_t>(refreshMs * 1000.0), std::memory_order_relaxed);
        }
        lastSync = at;
        if (at.PresentCount >= id) {
          const std::uint32_t since = at.SyncRefreshCount >= at.PresentRefreshCount ? at.SyncRefreshCount - at.PresentRefreshCount : 0u;
          return ms_of(at.SyncQPCTime.QuadPart) - since * refreshMs;
        }
      }
      if (now_ms() >= limit || abandonShown.load(std::memory_order_relaxed) || composed_by_windows()) return 0.0;
      sleep_us(timer, 500);
    }
  }
  DXGI_FRAME_STATISTICS lastSync{};

  void shown_worker() {
    const HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (frametimePath && !frametimeFile) {
      frametimeFile = std::fopen(frametimePath, "w");
      if (frametimeFile) std::fprintf(frametimeFile, "id,vblank,present_ms,call_ms,shown_ms\n");
      else std::fprintf(stderr, "[hw] COREGS_HW_FRAMETIME_LOG: cannot open %s\n", frametimePath);
    }
    double last = 0.0, refreshMs = 0.0;
    for (;;) {
      Asked asked{};
      {
        std::unique_lock<std::mutex> lock(shownMutex);
        shownBusy = false;
        shownChanged.notify_all();
        shownChanged.wait(lock, [&] { return shownStop || !shownQueue.empty(); });
        if (shownQueue.empty()) break;
        asked = shownQueue.front();
        shownQueue.pop_front();
        shownBusy = true;
      }
      // Torn pictures have no refresh of their own: DXGI gives no time for them.
      double at = plan.allow_tearing || asked.hidden ? 0.0 : wait_until_shown(asked.id, timer, refreshMs);
      if (asked.hidden) last = 0.0;
      else if (!plan.allow_tearing && composed_by_windows()) {
        ++composedPictures;
        at = last = 0.0;
      }
      report.shown(asked.presentMs, at);
      heldSoFar = report.held_so_far();
      if (at > 0.0) {
        if (last > 0.0) {
          if (phaseGuardOn && ironpresent::tear_free(method) && phaseGuard.shown(at - last)) {
            holdUs = static_cast<std::int64_t>(phaseGuard.hold_ms() * 1000.0);
            std::fprintf(stderr, "[ironpresent] pictures were landing on the flip: held %.2f ms from now on\n", phaseGuard.hold_ms());
          }
          if (latencyControlOn) latencyControl.shown(at - asked.presentMs, at - last);
        }
        last = at;
      }
      if (frametimeFile) {
        std::fprintf(frametimeFile, "%llu,%llu,%.3f,%.3f,%.3f\n", u(asked.id), u(asked.call), asked.presentMs, asked.callMs, at);
        if (asked.id % 300 == 0) std::fflush(frametimeFile);
      }
    }
    if (timer) CloseHandle(timer);
  }

  void drain_shown() {
    if (!shownThread.joinable()) return;
    // G6: up to half a second for each picture the display gave no time for, with the GS thread stopped: a window that changed
    // (or was said to) in its first moments, or while another covered it, cost 0.7 to 0.9 s. Nothing needs those times.
    abandonShown = true;
    {
      std::unique_lock<std::mutex> lock(shownMutex);
      shownChanged.wait(lock, [&] { return shownQueue.empty() && !shownBusy; });
    }
    abandonShown = false;
  }
  void drain() {
    if (presenterThread.joinable()) {
      std::unique_lock<std::mutex> lock(mutex);
      changed.wait(lock, [&] { return queue.empty() && !busy; });
    }
    drain_shown();
  }
  void wait_idle() {
    drain();
    if (created) api->wait_idle();
  }

  void print_report() {
    const auto at = [&](double share) { return ironpresent::Report::at(report.intervals(), share); };
    std::fprintf(stderr, "[ironpresent] %s, dxgi: asked %llu, presented %llu, not shown (display behind) %llu, left out (latency) %llu, replaced unseen %llu, phase holds %llu",
                 ironpresent::name(method), u(requests), u(shown), u(dropped()), u(leftOut), u(report.replaced()), u(phaseGuard.changes()));
    if (!report.intervals().empty()) {
      std::fprintf(stderr, "; held %llu; on screen every P50 %.2f P95 %.2f P99 %.2f P99.9 %.2f ms; to the screen P50 %.1f P99 %.1f ms; waiting for it mean %.2f max %zu",
                   u(report.held()), at(.5), at(.95), at(.99), at(.999), ironpresent::Report::at(report.lags(), .5),
                   ironpresent::Report::at(report.lags(), .99), report.depth_mean(), report.depth_max());
    }
    if (dropped() != 0) {
      const char *before = "; not shown because:";
      for (std::size_t i = 0; i < static_cast<std::size_t>(ironpresent::NotShown::count); ++i) {
        if (notShown[i] == 0) continue;
        std::fprintf(stderr, "%s %s %llu", before, ironpresent::name(static_cast<ironpresent::NotShown>(i)), u(notShown[i]));
        before = ",";
      }
    }
    if (cushion.changes() != 0) std::fprintf(stderr, "; cushion of one picture: %llu pictures, %llu changes", u(cushion.covered()), u(cushion.changes()));
    std::fprintf(stderr, "; arrivals within half a refresh %llu, display waits over a refresh %llu, longest copy %.2f ms", u(closeArrivals.load()), u(longDisplayWaits.load()),
                 static_cast<double>(copyLongestNs.load()) / 1.0e6);
    if (hidden != 0) std::fprintf(stderr, "; %llu while the window was covered or minimised", u(hidden));
    if (composedPictures != 0) std::fprintf(stderr, "; %llu composed by Windows, with no time of their own", u(composedPictures));
    std::fprintf(stderr, "; GS thread waited %.0f ms in all; longest present call %.2f ms\n", (api->fence_us + api->submit_us) / 1000.0,
                 static_cast<double>(presentCallLongestNs.load()) / 1.0e6);
  }

  void close_threads() {
    if (presenterThread.joinable()) {
      {
        const std::lock_guard<std::mutex> lock(mutex);
        stopping = true;
      }
      changed.notify_all();
      presenterThread.join();
      stopping = false;
    }
    if (shownThread.joinable()) {
      {
        const std::lock_guard<std::mutex> lock(shownMutex);
        shownStop = true;
      }
      shownChanged.notify_all();
      shownThread.join();
      shownStop = false;
    }
    if (frametimeFile) std::fclose(frametimeFile);
    frametimeFile = nullptr;
  }

  void present(const Frame *frame, const PresentRect &rect, bool spaced) {
    if (!presenterThread.joinable()) presenterThread = std::thread([this] { presenter_worker(); });
    const std::uint32_t slot = static_cast<std::uint32_t>(submissions % kSlots);
    {
      const std::lock_guard<std::mutex> lock(mutex);
      const auto arrival = std::chrono::steady_clock::now();
      if (const std::int64_t refresh = refreshUs.load(std::memory_order_relaxed);
          refresh > 0 && lastArrival.time_since_epoch().count() != 0 && std::chrono::duration_cast<std::chrono::microseconds>(arrival - lastArrival).count() * 2 < refresh) {
        ++closeArrivals;
      }
      lastArrival = arrival;
      if (spaced) {
        spacing.note_arrival(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
      }
      const coregs::PresenterLoad load{queue.size(), busy, slotsHeld};
      const auto copied = [&] { return api->copied(slot); };
      // The cushion keeps one picture waiting: while it is up one more may be on its way, or it would only move the loss to the door.
      const std::size_t inFlight = kPicturesInFlight + cushionDepth.load(std::memory_order_relaxed);
      const auto at_door = [&](ironpresent::NotShown why) {
        doorLost.fetch_add(1, std::memory_order_relaxed);
        drop(why);
      };
      switch (coregs::hand_over_decision(load, slot, spaced, kSpacedPictures, inFlight, copied)) {
      case coregs::HandOverVerdict::draw: break;
      case coregs::HandOverVerdict::presenter_behind: return at_door(ironpresent::NotShown::queue_full);
      case coregs::HandOverVerdict::slot_held: return at_door(ironpresent::NotShown::slot_held);
      case coregs::HandOverVerdict::copy_pending: return at_door(ironpresent::NotShown::copy_pending);
      }
    }
    api->draw(slot, frame, rect);
    ++submissions;
    {
      const std::lock_guard<std::mutex> lock(mutex);
      queue.push_back({slot, calls, std::chrono::steady_clock::now(), spaced});
      slotsHeld |= 1u << slot;
    }
    changed.notify_all();
  }
};

Presenter::Presenter(std::unique_ptr<Api> api) : impl_(std::make_unique<Impl>()) {
  impl_->api = std::move(api);
  impl_->holdTimer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
}

Presenter::~Presenter() {
  Detach();
  if (impl_->holdTimer) CloseHandle(impl_->holdTimer);
}

bool Presenter::Attach(void *window, std::uint32_t, std::uint32_t, ironpresent::Intent want, std::string &error) {
  Impl &s = *impl_;
  s.window = static_cast<HWND>(window);
  s.want = want;
  if (!s.create_objects(error)) return false;
  return Resize(error) || error.empty();  // a window without area gets its swapchain when it has one
}

void Presenter::Detach() {
  Impl &s = *impl_;
  if (!s.window) return;
  s.wait_idle();
  s.close_threads();
  if (s.swapchain) s.print_report();
  s.close_swapchain();
  s.window = nullptr;
}

bool Presenter::Resize(std::string &error) {
  Impl &s = *impl_;
  error.clear();
  if (s.swapchain && s.sized) {  // hosts announce their window's size when it opens, and when it only moved
    const std::uint32_t width = s.width, height = s.height;
    if (s.client_size() && s.width == width && s.height == height) return true;
    s.width = width;
    s.height = height;
  }
  s.wait_idle();
  if (!s.client_size()) {
    s.release_buffers();
    return false;
  }
  if (!s.swapchain) return s.create_swapchain(error);
  s.release_buffers();
  s.lastSync = {};  // the counts may start again
  if (!ok(s.swapchain->ResizeBuffers(s.plan.buffers, s.width, s.height, DXGI_FORMAT_UNKNOWN, s.swapchainFlags), "ResizeBuffers", error)) return false;
  return s.size_buffers(error);
}

bool Presenter::Ready() const { return impl_->swapchain && impl_->sized; }
std::uint32_t Presenter::Width() const { return impl_->width; }
std::uint32_t Presenter::Height() const { return impl_->height; }
ironpresent::Method Presenter::Method() const { return impl_->method; }
void Presenter::Drain() { impl_->drain(); }
void Presenter::WaitIdle() { impl_->wait_idle(); }

void Presenter::Present(const Frame *frame, const PresentRect &rect, bool frames_left_out) {
  Impl &s = *impl_;
  if (!Ready()) return;
  ++s.calls;
  ++s.requests;
  if (s.latencyControlOn) {
    if (const std::int32_t shift = s.latencyControl.take_grid_shift_us()) {
      coregs::grid_shift_us.fetch_add(shift, std::memory_order_relaxed);
      std::fprintf(stderr, "[hw] latency control: frames miss the flip, grid %+.1f ms at call %llu\n", shift / 1000.0, u(s.calls));
    }
    if (s.latencyControl.leave_out() && !frames_left_out) {
      std::fprintf(stderr, "[hw] latency control: a presentation left out at call %llu (%llu so far), %.1f ms to the display, target %.1f ms\n", u(s.calls),
                   u(s.latencyControl.left_out()), s.latencyControl.last_lag_ms(), s.latencyControl.target_ms());
      ++s.leftOut;
      return;
    }
  }
  const auto start = std::chrono::steady_clock::now();
  s.present(frame, rect, frames_left_out);
  s.gsStepUs += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count();
}

Presenter::Counters Presenter::Count() const {
  const Impl &s = *impl_;
  Counters c;
  c.requests = s.requests;
  c.shown = s.shown;
  c.dropped = s.dropped();
  for (std::size_t i = 0; i < std::size(c.not_shown); ++i) c.not_shown[i] = s.notShown[i];
  c.hidden = s.hidden;
  c.held = s.heldSoFar;
  c.failed = s.failed;
  c.left_out = s.leftOut;
  c.gs_step_us = s.gsStepUs;
  c.gs_fence_us = s.api->fence_us;
  c.gs_submit_us = s.api->submit_us;
  c.display_wait_us = static_cast<double>(s.displayWaitNs.load()) / 1000.0;
  c.present_call_us = static_cast<double>(s.presentCallNs.load()) / 1000.0;
  c.present_call_longest_us = static_cast<double>(s.presentCallLongestNs.load()) / 1000.0;
  return c;
}

}  // namespace coregs::dxgi
