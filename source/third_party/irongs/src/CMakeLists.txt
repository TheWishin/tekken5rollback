# CoreGS library targets.
#
#   coregs_core     portable CPU side: GS front end, shadow memory, CLUT, pixel rules,
#                   display mapping, texture replacement, CPU reference, caches
#   coregs_gpu      Vulkan side: the CoreGS 2.0 renderer and its GPU drawer
#   coregs_shaders  GLSL sources compiled to embedded SPIR-V
#   coregs          the renderer front end a host talks to (device, swapchain, present)

add_subdirectory(shaders)

# ---- Vulkan headers and loader (modified by IronGS, 2026-12-05) -------------------------------
# Headers: the official Khronos Vulkan-Headers (IRONGS_VULKAN_HEADERS_DIR = <Vulkan-Headers>/include).
# The libraries never link a Vulkan loader: hw_gs_vulkan_loader resolves every entry point at run time
# (LoadLibrary / dlopen). Only test fixtures and tools that call Vulkan prototypes directly link
# coregs_vulkan_loader, and they are built only when an import library / shared loader is available.
set(IRONGS_VULKAN_HEADERS_DIR "" CACHE PATH "Khronos Vulkan-Headers include directory (holds vulkan/vulkan.h)")
if(IRONGS_VULKAN_HEADERS_DIR)
    if(NOT EXISTS "${IRONGS_VULKAN_HEADERS_DIR}/vulkan/vulkan.h")
        message(FATAL_ERROR "IRONGS_VULKAN_HEADERS_DIR=${IRONGS_VULKAN_HEADERS_DIR} has no vulkan/vulkan.h")
    endif()
    set(COREGS_VULKAN_INCLUDE_DIR "${IRONGS_VULKAN_HEADERS_DIR}")
else()
    find_path(COREGS_VULKAN_INCLUDE_DIR vulkan/vulkan.h HINTS "$ENV{VULKAN_SDK}/Include" "$ENV{VULKAN_SDK}/include")
    if(NOT COREGS_VULKAN_INCLUDE_DIR)
        message(FATAL_ERROR "IronGS needs the Khronos Vulkan headers: set IRONGS_VULKAN_HEADERS_DIR")
    endif()
    message(WARNING "IRONGS_VULKAN_HEADERS_DIR not set: using ${COREGS_VULKAN_INCLUDE_DIR}")
endif()
message(STATUS "IronGS Vulkan headers: ${COREGS_VULKAN_INCLUDE_DIR}")
add_library(coregs_vulkan INTERFACE)
target_include_directories(coregs_vulkan INTERFACE "${COREGS_VULKAN_INCLUDE_DIR}")
if(NOT WIN32)
    target_link_libraries(coregs_vulkan INTERFACE ${CMAKE_DL_LIBS})
endif()

# Loader link library for the fixtures/tools that call Vulkan prototypes directly.
option(IRONGS_GENERATE_VULKAN_IMPORTLIB
       "Windows without the Vulkan SDK: generate vulkan-1.lib from the system loader's exports (llvm-readobj + llvm-dlltool)" ON)
set(IRONGS_HAVE_VULKAN_LOADER_LIB OFF)
add_library(coregs_vulkan_loader INTERFACE)
if(WIN32)
    find_library(COREGS_VULKAN_LIBRARY NAMES vulkan-1 HINTS "$ENV{VULKAN_SDK}/Lib")
    if(NOT COREGS_VULKAN_LIBRARY AND IRONGS_GENERATE_VULKAN_IMPORTLIB)
        get_filename_component(_ir_llvm_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
        find_program(IRONGS_LLVM_READOBJ llvm-readobj HINTS "${_ir_llvm_bin}")
        find_program(IRONGS_LLVM_DLLTOOL llvm-dlltool HINTS "${_ir_llvm_bin}")
        set(_ir_dll "$ENV{SystemRoot}/System32/vulkan-1.dll")
        if(IRONGS_LLVM_READOBJ AND IRONGS_LLVM_DLLTOOL AND EXISTS "${_ir_dll}")
            execute_process(COMMAND "${IRONGS_LLVM_READOBJ}" --coff-exports "${_ir_dll}"
                            OUTPUT_VARIABLE _ir_exports RESULT_VARIABLE _ir_rc)
            string(REGEX MATCHALL "Name: vk[A-Za-z0-9_]+" _ir_names "${_ir_exports}")
            set(_ir_def "LIBRARY vulkan-1.dll\nEXPORTS\n")
            foreach(_n IN LISTS _ir_names)
                string(REPLACE "Name: " "" _n "${_n}")
                string(APPEND _ir_def "    ${_n}\n")
            endforeach()
            file(WRITE "${CMAKE_BINARY_DIR}/vulkan-1.def" "${_ir_def}")
            execute_process(COMMAND "${IRONGS_LLVM_DLLTOOL}" -m i386:x86-64 -d "${CMAKE_BINARY_DIR}/vulkan-1.def"
                                    -l "${CMAKE_BINARY_DIR}/vulkan-1.lib" RESULT_VARIABLE _ir_rc2)
            if(_ir_rc EQUAL 0 AND _ir_rc2 EQUAL 0)
                list(LENGTH _ir_names _ir_count)
                set(COREGS_VULKAN_LIBRARY "${CMAKE_BINARY_DIR}/vulkan-1.lib" CACHE FILEPATH "" FORCE)
                message(STATUS "IronGS: generated vulkan-1.lib import library (${_ir_count} exports of ${_ir_dll})")
            endif()
        endif()
    endif()
else()
    find_library(COREGS_VULKAN_LIBRARY NAMES vulkan libvulkan.so.1)
endif()
if(COREGS_VULKAN_LIBRARY)
    target_link_libraries(coregs_vulkan_loader INTERFACE "${COREGS_VULKAN_LIBRARY}")
    set(IRONGS_HAVE_VULKAN_LOADER_LIB ON)
else()
    message(WARNING "IronGS: no Vulkan loader link library; the GPU fixtures and tools are not built")
endif()
set(IRONGS_HAVE_VULKAN_LOADER_LIB "${IRONGS_HAVE_VULKAN_LOADER_LIB}" PARENT_SCOPE)

# ---- coregs_core: portable CPU side -----------------------------------------------------------
set(COREGS_CORE_SOURCES
    hw_gs_options.cpp
    config/irongs_config.cpp
    memory/hw_memory.cpp
    clut/hw_clut.cpp
    frontend/hw_gs_registers.cpp
    frontend/hw_gif_parser.cpp
    frontend/hw_transfers.cpp
    frontend/hw_batch.cpp
    frontend/hw_front_end.cpp
    pixel/hw_gs_pixel.cpp
    display/hw_gs_display.cpp
    cpuref/cpuref_memory.cpp
    cpuref/cpuref_draw.cpp
    cpuref/cpuref_renderer.cpp
    cpuref/cpuref_vram_dump.cpp
    cpuref/cpuref_replay.cpp
    cpuref/cpuref_replay_v2.cpp
    cache/hw_cache.cpp
    cache/hw_cache_dirty.cpp
    cache/hw_cache_fake_gpu.cpp
    cache/hw_cache_geometry.cpp
    decide/hw_gs_decide.cpp
    decide/hw_gs_decide_extra.cpp
    lod/hw_gs_lod.cpp
    replace/src/gs_types.cpp
    replace/src/xxh3.cpp
    replace/src/xxh3_impl.cpp
    replace/src/clut.cpp
    replace/src/keys.cpp
    replace/src/names.cpp
    replace/src/packs.cpp
    replace/src/images.cpp
    replace/src/stb_image_impl.cpp
    replace/src/png_encode.cpp
    core2/core2_upload.cpp
    core2/core2_depth_alias.cpp)

add_library(coregs_core STATIC ${COREGS_CORE_SOURCES})
target_include_directories(coregs_core
    PUBLIC
        "${PROJECT_SOURCE_DIR}/include"
        "${CMAKE_CURRENT_SOURCE_DIR}"
        "${CMAKE_CURRENT_SOURCE_DIR}/memory"
        "${CMAKE_CURRENT_SOURCE_DIR}/clut"
        "${CMAKE_CURRENT_SOURCE_DIR}/frontend"
        "${CMAKE_CURRENT_SOURCE_DIR}/pixel"
        "${CMAKE_CURRENT_SOURCE_DIR}/display"
        "${CMAKE_CURRENT_SOURCE_DIR}/cpuref"
        "${CMAKE_CURRENT_SOURCE_DIR}/cache"
        "${CMAKE_CURRENT_SOURCE_DIR}/decide"
        "${CMAKE_CURRENT_SOURCE_DIR}/lod"
        "${CMAKE_CURRENT_SOURCE_DIR}/replace/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/replace/tests"
        "${CMAKE_CURRENT_SOURCE_DIR}/replace/src"
        "${CMAKE_CURRENT_SOURCE_DIR}/replace/third_party"
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/core2")
target_compile_features(coregs_core PUBLIC cxx_std_20)
if(MSVC)
    target_compile_options(coregs_core PRIVATE /W4 /permissive- -Wno-unused-parameter)
    target_compile_definitions(coregs_core PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(coregs_core PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

# ---- coregs_gpu: CoreGS 2.0 and its GPU drawer ------------------------------------------------
set(COREGS_GPU_SOURCES
    ironcaps.cpp
    ironprofile.cpp
    ironversion.cpp
    hw_gs_vulkan_loader.cpp
    writeback/hw_gs_writeback_gpu.cpp
    writeback/hw_gs_vulkan_device_table.cpp
    writeback/hw_gs_writeback.cpp
    writeback/hw_gs_present_scheduler.cpp
    core2/core2_gpu.cpp
    core2/core2_renderer.cpp
    core2/core2_replace.cpp)

if(IRONGS_DX12_SHADERS)  # G4: IronDX12GS (spirv-cross and DXC were found, src/shaders)
    list(APPEND COREGS_GPU_SOURCES hw_dx12_device.cpp core2/core2_gpu_dx12.cpp)
endif()
if(IRONGS_DX11_SHADERS)  # G5: IronDX11GS (spirv-cross and FXC were found)
    list(APPEND COREGS_GPU_SOURCES hw_dx11_device.cpp core2/core2_gpu_dx11.cpp)
endif()

add_library(coregs_gpu STATIC ${COREGS_GPU_SOURCES})
target_include_directories(coregs_gpu PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(coregs_gpu PUBLIC coregs_core coregs_shaders coregs_vulkan)
target_compile_features(coregs_gpu PUBLIC cxx_std_20)
# G6: the commit in coregs::version(). Taken when CMake configures, which a new commit asks for.
find_program(IRONGS_GIT git)
mark_as_advanced(IRONGS_GIT)
set(IRONGS_CORE_COMMIT "unknown")
if(IRONGS_GIT)
    execute_process(COMMAND "${IRONGS_GIT}" describe --always --dirty --exclude=* --abbrev=12 WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
        OUTPUT_VARIABLE IRONGS_GIT_TEXT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE IRONGS_GIT_RESULT)
    if(IRONGS_GIT_RESULT EQUAL 0)
        set(IRONGS_CORE_COMMIT "${IRONGS_GIT_TEXT}")
        execute_process(COMMAND "${IRONGS_GIT}" rev-parse --git-path logs/HEAD WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
            OUTPUT_VARIABLE IRONGS_GIT_LOG OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
        cmake_path(ABSOLUTE_PATH IRONGS_GIT_LOG BASE_DIRECTORY "${PROJECT_SOURCE_DIR}")
        if(EXISTS "${IRONGS_GIT_LOG}")
            set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${IRONGS_GIT_LOG}")
        endif()
    endif()
endif()
set_source_files_properties(ironversion.cpp PROPERTIES COMPILE_DEFINITIONS "IRONGS_CORE_COMMIT=\"${IRONGS_CORE_COMMIT}\"")
message(STATUS "IronGS Core ${PROJECT_VERSION} (${IRONGS_CORE_COMMIT})")
if(MSVC)
    target_compile_options(coregs_gpu PRIVATE /W4 -Wno-unused-parameter -Wno-missing-field-initializers)
    target_compile_definitions(coregs_gpu PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(coregs_gpu PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)
endif()

# ---- coregs: the front end a host talks to ----------------------------------------------------
set(COREGS_RENDERER_SOURCES hw_present_mode.cpp)
if(WIN32)
    list(APPEND COREGS_RENDERER_SOURCES hw_gs_backend.cpp)
    if(IRONGS_DX12_SHADERS)  # G4: IronPresent over DXGI
        list(APPEND COREGS_RENDERER_SOURCES hw_dx12_present.cpp)
    endif()
    if(IRONGS_DX11_SHADERS)
        list(APPEND COREGS_RENDERER_SOURCES hw_dx11_present.cpp)
    endif()
    if(IRONGS_DX12_SHADERS OR IRONGS_DX11_SHADERS)
        list(APPEND COREGS_RENDERER_SOURCES hw_dxgi_present.cpp)
    endif()
endif()

add_library(coregs STATIC ${COREGS_RENDERER_SOURCES})
target_include_directories(coregs PUBLIC "${PROJECT_SOURCE_DIR}/include" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/writeback")
target_link_libraries(coregs PUBLIC coregs_gpu coregs_vulkan)
target_compile_features(coregs PUBLIC cxx_std_20)
if(MSVC)
    target_compile_options(coregs PRIVATE /W4 -Wno-unused-parameter -Wno-missing-field-initializers)
    target_compile_definitions(coregs PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(coregs PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)
endif()
if(WIN32)
    target_link_libraries(coregs PUBLIC user32 gdi32)
endif()
