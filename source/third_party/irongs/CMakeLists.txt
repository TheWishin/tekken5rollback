cmake_minimum_required(VERSION 3.24)
# IronGS: independent fork of CoreGS 2.0 (moesuito/coregs @ 7b9a763c). See NOTICE and IRONGS.md.
# Modified by IronGS (2026-12-05): project name/version, optional GT4 reference profile.
# IronGS Core counts its own versions from 0.1.0; the IronGS it continues was 0.2.0 (IRONGS_CORE.md). The same numbers are in
# include/coregs/version.h, and the configuration stops if they differ.
project(IronGS VERSION 0.1.0 LANGUAGES CXX)
file(STRINGS include/coregs/version.h IRONGS_CORE_VERSION_LINES REGEX "#define IRONGS_CORE_VERSION_(MAJOR|MINOR|PATCH) ")
string(REGEX REPLACE "[^0-9;]" "" IRONGS_CORE_VERSION_HEADER "${IRONGS_CORE_VERSION_LINES}")
string(REPLACE ";" "." IRONGS_CORE_VERSION_HEADER "${IRONGS_CORE_VERSION_HEADER}")
if(NOT IRONGS_CORE_VERSION_HEADER STREQUAL PROJECT_VERSION)
    message(FATAL_ERROR "include/coregs/version.h says ${IRONGS_CORE_VERSION_HEADER}, CMakeLists.txt ${PROJECT_VERSION}")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(COREGS_BUILD_TESTS "Build the CoreGS test fixtures" ON)
option(COREGS_BUILD_EXAMPLES "Build the example host" ON)
option(COREGS_BUILD_TOOLS "Build the replay tool" ON)
# The GT4 profile is kept only as the reference example the inherited fixtures exercise. Game
# hosts use the generic profile or their own (profiles/<game>), never this one.
option(IRONGS_BUILD_PROFILE_GT4 "Build the GT4 reference profile (inherited fixtures need it)" ${COREGS_BUILD_TESTS})

add_subdirectory(src)
if(IRONGS_BUILD_PROFILE_GT4)
    add_subdirectory(profiles/gt4)
endif()

if(COREGS_BUILD_TOOLS AND IRONGS_HAVE_VULKAN_LOADER_LIB)
    add_subdirectory(tools)
endif()

if(COREGS_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(COREGS_BUILD_EXAMPLES AND WIN32 AND IRONGS_HAVE_VULKAN_LOADER_LIB AND IRONGS_BUILD_PROFILE_GT4)
    add_subdirectory(examples/host)
endif()
