// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 IronGS Core contributors
//
// G4: IronPresent over DXGI. The promises, the swapchain plan, the phase guard and the report are ironpresent.hpp's; the rule
// that hands a picture over is hw_shared_present.hpp's. This class only says how DXGI keeps them:
//
//   GS thread      copies the finished frame into one of three window-sized pictures, on the rendering queue, and goes on. It
//                  never waits for the display: with the presentation behind, the frame is not shown, and counted.
//   presenter      one thread with a direct queue of its own. It waits for DXGI's frame latency object, then for the picture
//                  (on the GPU, through a fence), copies it into the back buffer and presents.
//   shown times    IDXGISwapChain::GetFrameStatistics, asked from a third thread while a picture is on its way.
#pragma once

#include <memory>

#include "hw_dx12_device.hpp"
#include "hw_dxgi_present.hpp"

namespace coregs::dx12 {

// The device outlives it. Frames are drawn on the rendering queue and presented on a queue of its own.
std::unique_ptr<coregs::dxgi::Presenter> MakePresenter(const Handles &handles);

}  // namespace coregs::dx12
