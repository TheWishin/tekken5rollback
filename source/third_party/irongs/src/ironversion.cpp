// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 IronGS Core contributors
#include "coregs/version.h"

#define IRONGS_TEXT_(x) #x
#define IRONGS_TEXT(x) IRONGS_TEXT_(x)
#ifndef IRONGS_CORE_COMMIT  // src/CMakeLists.txt
#define IRONGS_CORE_COMMIT "unknown"
#endif

namespace coregs {

static_assert(sizeof IRONGS_CORE_VERSION_PRERELEASE >= 1);

const char *version() {
  static constexpr bool release = sizeof IRONGS_CORE_VERSION_PRERELEASE == 1;
  if constexpr (release) {
    return "IronGS Core " IRONGS_TEXT(IRONGS_CORE_VERSION_MAJOR) "." IRONGS_TEXT(IRONGS_CORE_VERSION_MINOR) "." IRONGS_TEXT(
        IRONGS_CORE_VERSION_PATCH) " (" IRONGS_CORE_COMMIT ")";
  } else {
    return "IronGS Core " IRONGS_TEXT(IRONGS_CORE_VERSION_MAJOR) "." IRONGS_TEXT(IRONGS_CORE_VERSION_MINOR) "." IRONGS_TEXT(
        IRONGS_CORE_VERSION_PATCH) "-" IRONGS_CORE_VERSION_PRERELEASE " (" IRONGS_CORE_COMMIT ")";
  }
}

}  // namespace coregs
