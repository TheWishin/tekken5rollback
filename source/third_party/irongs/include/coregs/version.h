// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 IronGS Core contributors
//
// Which IronGS Core this is. The numbers are the interface a host is built against; version() is what it runs with, and names
// the commit. They follow semantic versioning, and before 1.0 a change of the middle number may break the interface.
#pragma once

#define IRONGS_CORE_VERSION_MAJOR 0
#define IRONGS_CORE_VERSION_MINOR 1
#define IRONGS_CORE_VERSION_PATCH 0
#define IRONGS_CORE_VERSION_PRERELEASE "rc.2"  // empty in a release

namespace coregs {

// "IronGS Core 0.1.0-rc.1 (26b36bc5e0aa)", with "-dirty" after the commit when the tree had changes, or "unknown" without Git.
const char *version();

}  // namespace coregs
