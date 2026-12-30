// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 IronGS Core contributors
//
// G5: IronPresent over DXGI with Direct3D 11. hw_dxgi_present.hpp has the promises; this says how Direct3D 11 keeps them. An
// immediate context belongs to one thread, and the GS thread must not wait for the one that presents: the presentation thread
// has a device of its own on the same adapter, and the window's three pictures are shared between both, each behind a keyed mutex.
#pragma once

#include <memory>

#include "hw_dx11_device.hpp"
#include "hw_dxgi_present.hpp"

namespace coregs::dx11 {

// The device outlives it. Frames are drawn with its immediate context, on the thread that calls Present.
std::unique_ptr<coregs::dxgi::Presenter> MakePresenter(const Handles &handles);

}  // namespace coregs::dx11
