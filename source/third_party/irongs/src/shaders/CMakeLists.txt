# CoreGS shader toolchain.
#
# The GLSL sources in this directory are compiled at build time by glslangValidator into SPIR-V
# and embedded as C++ word arrays (hw_shader_blobs.hpp). A shader error fails the build.
# Permutations are compile-time #define sets listed in the coregs_add_shader() calls below.
#
# The compiler is pinned by SHA-256 so that every build of a release uses the same glslang.
# COREGS_GLSLANG_PIN=OFF exists for CI images whose distro package differs; the build then
# records the compiler version it used and says so.
# Changed on 2026-12-30 for Tekken 5 Rollback and Tekken Tag Rollback: general shaders for internal resolutions of 0.5 and 0.75 for the 3D picture.

# The SDK keeps the tool under Bin/ on Windows and bin/ on Linux, and Windows needs the .exe suffix
# for the existence check to succeed when the SDK's Bin directory is not on PATH.
if(WIN32)
    set(COREGS_GLSLANG_DEFAULT "$ENV{VULKAN_SDK}/Bin/glslangValidator.exe")
else()
    set(COREGS_GLSLANG_DEFAULT "$ENV{VULKAN_SDK}/bin/glslangValidator")
endif()
set(COREGS_GLSLANG "${COREGS_GLSLANG_DEFAULT}"
    CACHE FILEPATH "glslangValidator used to build the CoreGS shaders")
if(NOT EXISTS "${COREGS_GLSLANG}")
    find_program(COREGS_GLSLANG_FOUND NAMES glslangValidator glslang)
    if(COREGS_GLSLANG_FOUND)
        set(COREGS_GLSLANG "${COREGS_GLSLANG_FOUND}" CACHE FILEPATH "glslangValidator used to build the CoreGS shaders" FORCE)
    else()
        message(FATAL_ERROR "CoreGS shaders need glslangValidator: set COREGS_GLSLANG or VULKAN_SDK")
    endif()
endif()

option(COREGS_GLSLANG_PIN "Require the pinned glslangValidator hash" ON)
set(COREGS_GLSLANG_SHA256 "db832826d73049193882d5572ad76e14fcb7b1cdfc1a6b892ac25217b850b6bc"
    CACHE STRING "Pinned SHA-256 of glslangValidator")
if(COREGS_GLSLANG_PIN)
    file(SHA256 "${COREGS_GLSLANG}" COREGS_GLSLANG_ACTUAL_SHA256)
    if(NOT COREGS_GLSLANG_ACTUAL_SHA256 STREQUAL COREGS_GLSLANG_SHA256)
        message(FATAL_ERROR "glslangValidator hash ${COREGS_GLSLANG_ACTUAL_SHA256} does not match the pin "
                            "${COREGS_GLSLANG_SHA256}. Point COREGS_GLSLANG at the pinned binary, or set "
                            "COREGS_GLSLANG_PIN=OFF deliberately.")
    endif()
else()
    message(WARNING "COREGS_GLSLANG_PIN=OFF: the shaders are built with an unpinned glslangValidator.")
endif()
execute_process(COMMAND "${COREGS_GLSLANG}" --version OUTPUT_VARIABLE COREGS_GLSLANG_VERSION_TEXT
                ERROR_QUIET OUTPUT_STRIP_TRAILING_WHITESPACE)
string(REGEX MATCH "Glslang Version: [^\n]*" COREGS_GLSLANG_VERSION_LINE "${COREGS_GLSLANG_VERSION_TEXT}")
message(STATUS "CoreGS shaders: ${COREGS_GLSLANG_VERSION_LINE} (${COREGS_GLSLANG})")

set(COREGS_SHADER_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
set(COREGS_SHADER_INCLUDES "${COREGS_SHADER_DIR}/hw_pixel_core.glsl" "${COREGS_SHADER_DIR}/hw_glm_common.glsl"
    "${COREGS_SHADER_DIR}/core2_scale.glsl" "${COREGS_SHADER_DIR}/hw_read_image.glsl")
set(COREGS_EMBED_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/embed_spirv.cmake")

# coregs_add_shader(<symbol> <source> <vert|frag|comp> [DEFINES <macro=value>...])
# Produces <symbol>_words and <symbol>_word_count in namespace coregs::shaders.
set(COREGS_SHADER_CPP_FILES "")
function(coregs_add_shader SYMBOL SOURCE STAGE)
    cmake_parse_arguments(ARG "" "" "DEFINES" ${ARGN})
    set(defines "")
    foreach(define IN LISTS ARG_DEFINES)
        list(APPEND defines "-D${define}")
    endforeach()
    set(spv "${CMAKE_CURRENT_BINARY_DIR}/${SYMBOL}.spv")
    set(cpp "${CMAKE_CURRENT_BINARY_DIR}/${SYMBOL}_spirv.cpp")
    add_custom_command(
        OUTPUT "${spv}"
        COMMAND "${COREGS_GLSLANG}" -V --target-env vulkan1.2 "-I${COREGS_SHADER_DIR}" -S ${STAGE}
                ${defines} -o "${spv}" "${SOURCE}"
        DEPENDS "${SOURCE}" ${COREGS_SHADER_INCLUDES}
        COMMENT "glslang ${SYMBOL} (${STAGE})"
        VERBATIM)
    add_custom_command(
        OUTPUT "${cpp}"
        COMMAND ${CMAKE_COMMAND} "-DSPV=${spv}" "-DCPP=${cpp}" "-DSYMBOL=${SYMBOL}" -P "${COREGS_EMBED_SCRIPT}"
        DEPENDS "${spv}" "${COREGS_EMBED_SCRIPT}"
        COMMENT "embed ${SYMBOL}"
        VERBATIM)
    set(COREGS_SHADER_CPP_FILES ${COREGS_SHADER_CPP_FILES} "${cpp}" PARENT_SCOPE)
endfunction()

coregs_add_shader(hw_vertex_smooth "${COREGS_SHADER_DIR}/hw_vertex.vert" vert DEFINES HWR_FLAT_COLOUR=0)
coregs_add_shader(hw_vertex_flat "${COREGS_SHADER_DIR}/hw_vertex.vert" vert DEFINES HWR_FLAT_COLOUR=1)
coregs_add_shader(hw_vertex_core2 "${COREGS_SHADER_DIR}/hw_vertex.vert" vert DEFINES HWR_FLAT_COLOUR=0 HWR_PALETTE_ROW=1)
coregs_add_shader(hw_vertex_point_quad "${COREGS_SHADER_DIR}/hw_vertex.vert" vert DEFINES HWR_FLAT_COLOUR=0 HWR_POINT_QUAD=1
    HWR_PALETTE_ROW=1)
coregs_add_shader(hw_pixel_uber_smooth "${COREGS_SHADER_DIR}/hw_pixel_uber.frag" frag DEFINES HWR_FLAT_COLOUR=0)
coregs_add_shader(hw_pixel_uber_smooth_interlock "${COREGS_SHADER_DIR}/hw_pixel_uber.frag" frag
              DEFINES HWR_FLAT_COLOUR=0 HWR_INTERLOCK=1)
coregs_add_shader(hw_pixel_uber_flat "${COREGS_SHADER_DIR}/hw_pixel_uber.frag" frag DEFINES HWR_FLAT_COLOUR=1)
coregs_add_shader(hw_pixel_uber_core2 "${COREGS_SHADER_DIR}/hw_pixel_uber.frag" frag DEFINES HWR_FLAT_COLOUR=0 HWR_EARLY_Z=1
              HWR_PALETTE_ROW=1)
coregs_add_shader(hw_pixel_uber_core2_interlock "${COREGS_SHADER_DIR}/hw_pixel_uber.frag" frag
              DEFINES HWR_FLAT_COLOUR=0 HWR_INTERLOCK=1 HWR_EARLY_Z=1 HWR_PALETTE_ROW=1)
coregs_add_shader(hw_pixel_uber_core2_rop "${COREGS_SHADER_DIR}/hw_pixel_uber.frag" frag DEFINES HWR_FLAT_COLOUR=0 HWR_ROP=1
              HWR_PALETTE_ROW=1)
coregs_add_shader(hw_pixel_uber_core2_rop_blend "${COREGS_SHADER_DIR}/hw_pixel_uber.frag" frag DEFINES HWR_FLAT_COLOUR=0 HWR_ROP=2
              HWR_PALETTE_ROW=1)
coregs_add_shader(hw_glm_decode "${COREGS_SHADER_DIR}/hw_glm_decode.comp" comp)
coregs_add_shader(hw_glm_swizzle "${COREGS_SHADER_DIR}/hw_glm_swizzle.comp" comp)
coregs_add_shader(hw_glm_clut "${COREGS_SHADER_DIR}/hw_glm_clut.comp" comp)
coregs_add_shader(hw_scale_upsample "${COREGS_SHADER_DIR}/hw_scale_upsample.comp" comp)
coregs_add_shader(hw_display_compose_scaled "${COREGS_SHADER_DIR}/hw_display_compose_scaled.comp" comp)
coregs_add_shader(hw_scale_tone_carry "${COREGS_SHADER_DIR}/hw_scale_tone_carry.comp" comp)
coregs_add_shader(hw_tone_strips "${COREGS_SHADER_DIR}/hw_tone_strips.comp" comp)
coregs_add_shader(hw_deinterlace_scaled "${COREGS_SHADER_DIR}/hw_deinterlace_scaled.comp" comp)
coregs_add_shader(hw_deinterlace_scaled_constant "${COREGS_SHADER_DIR}/hw_deinterlace_scaled.comp" comp DEFINES HWR_CONSTANT_INDEXING=1)
coregs_add_shader(hw_postfx_fxaa "${COREGS_SHADER_DIR}/hw_postfx_fxaa.comp" comp)
coregs_add_shader(hw_glm_unswizzle "${COREGS_SHADER_DIR}/hw_glm_unswizzle.comp" comp)
coregs_add_shader(hw_glm_merge "${COREGS_SHADER_DIR}/hw_glm_merge.comp" comp)
coregs_add_shader(hw_glm_host_upload "${COREGS_SHADER_DIR}/hw_glm_host_upload.comp" comp)
coregs_add_shader(hw_display_compose "${COREGS_SHADER_DIR}/hw_display_compose.comp" comp)
coregs_add_shader(core2_patch "${COREGS_SHADER_DIR}/core2_patch.comp" comp)
coregs_add_shader(core2_reduce "${COREGS_SHADER_DIR}/core2_reduce.comp" comp)
coregs_add_shader(core2_tone "${COREGS_SHADER_DIR}/core2_tone.comp" comp)
coregs_add_shader(core2_patch_glm "${COREGS_SHADER_DIR}/core2_patch_glm.comp" comp)
coregs_add_shader(core2_compose "${COREGS_SHADER_DIR}/core2_compose.comp" comp)
coregs_add_shader(core2_present_scale "${COREGS_SHADER_DIR}/core2_present_scale.comp" comp)
coregs_add_shader(hw_hud_vertex "${COREGS_SHADER_DIR}/hw_hud.vert" vert)
coregs_add_shader(hw_hud_fragment "${COREGS_SHADER_DIR}/hw_hud.frag" frag)
coregs_add_shader(core2_fill "${COREGS_SHADER_DIR}/core2_fill.comp" comp)
coregs_add_shader(core2_clut_target "${COREGS_SHADER_DIR}/core2_clut_target.comp" comp)
coregs_add_shader(core2_materialize "${COREGS_SHADER_DIR}/core2_materialize.comp" comp)
coregs_add_shader(hw_blend_exact "${COREGS_SHADER_DIR}/hw_blend_exact.comp" comp)
coregs_add_shader(hw_pixel_exact "${COREGS_SHADER_DIR}/hw_pixel_exact.comp" comp)
coregs_add_shader(hw_material3_exact "${COREGS_SHADER_DIR}/hw_material3_exact.comp" comp)  # lab
coregs_add_shader(hw_tile_raster "${COREGS_SHADER_DIR}/hw_tile_raster.comp" comp)  # lab
coregs_add_shader(hw_tri_raster "${COREGS_SHADER_DIR}/hw_tri_raster.comp" comp)  # lab
coregs_add_shader(hw_tri_raster_game "${COREGS_SHADER_DIR}/hw_tri_raster_game.comp" comp)  # lab
coregs_add_shader(hw_tri_raster_game_f "${COREGS_SHADER_DIR}/hw_tri_raster_game.comp" comp DEFINES TRI_REAL=float)  # lab diagnostic
coregs_add_shader(hw_tri_raster_game_fi "${COREGS_SHADER_DIR}/hw_tri_raster_game.comp" comp DEFINES TRI_REAL=float TRI_WIDE=int)  # lab diagnostic
coregs_add_shader(hw_tri_raster_pass "${COREGS_SHADER_DIR}/hw_tri_raster_pass.comp" comp)  # lab
coregs_add_shader(hw_tri_raster_pass_f "${COREGS_SHADER_DIR}/hw_tri_raster_pass.comp" comp DEFINES TRI_REAL=float)  # lab diagnostic
coregs_add_shader(hw_tri_raster_pass_fi "${COREGS_SHADER_DIR}/hw_tri_raster_pass.comp" comp DEFINES TRI_REAL=float TRI_WIDE=int)  # lab diagnostic

# ---- Direct3D 12 (IronDX12GS, G4) -------------------------------------------------------------
# The same GLSL sources: glslang -> SPIR-V -> SPIRV-Cross -> HLSL -> DXC -> DXIL, all at build time and all from the Vulkan
# SDK. The pixel stage's HLSL is embedded too: DXIL has no specialization constants, so its variants are compiled while the
# game runs (dxcompiler.dll), with the constants as macros. -DIRONGS_HLSL marks this build in the sources.
get_filename_component(IRONGS_SDK_BIN "${COREGS_GLSLANG}" DIRECTORY)
# A host may pin a glslang outside the SDK: the other two then come from the installed SDK (VULKAN_SDK).
find_program(IRONGS_SPIRV_CROSS NAMES spirv-cross HINTS "${IRONGS_SDK_BIN}" "$ENV{VULKAN_SDK}/Bin")
find_program(IRONGS_DXC NAMES dxc HINTS "${IRONGS_SDK_BIN}" "$ENV{VULKAN_SDK}/Bin" NO_DEFAULT_PATH)
set(IRONGS_DX12_SHADERS OFF)
if(WIN32 AND IRONGS_SPIRV_CROSS AND IRONGS_DXC)
    set(IRONGS_DX12_SHADERS ON)
    # One list for the build and for the variants compiled at run time (core2_gpu_dx12.cpp reads IRONGS_DXC_FLAGS).
    set(IRONGS_DXC_FLAGS "-O3" CACHE STRING "DXC optimisation and float flags of the Direct3D 12 shaders")
    set(IRONGS_HLSL_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/fix_hlsl.cmake")
    set(IRONGS_BYTES_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/embed_bytes.cmake")
    # irongs_add_hlsl(<symbol> <source> <vert|frag|comp> [TEXT | TEXT_ONLY] [DEFINES ...] [CONSTANTS id=value ...]):
    # <symbol>_dxil, and <symbol>_hlsl with TEXT (only that with TEXT_ONLY). CONSTANTS: specialization constants of the DXIL.
    function(irongs_add_hlsl SYMBOL SOURCE STAGE)
        cmake_parse_arguments(ARG "TEXT;TEXT_ONLY" "" "DEFINES;CONSTANTS" ${ARGN})
        set(defines -DIRONGS_HLSL=1)
        foreach(define IN LISTS ARG_DEFINES)
            list(APPEND defines "-D${define}")
        endforeach()
        set(base "${CMAKE_CURRENT_BINARY_DIR}/dx12_${SYMBOL}")
        set(profile_vert vs_6_0)
        set(profile_frag ps_6_0)
        set(profile_comp cs_6_0)
        set(flip "")
        if(STAGE STREQUAL "vert")
            set(flip --flip-vert-y)  # Vulkan's clip space points down, Direct3D's up
        endif()
        separate_arguments(flags NATIVE_COMMAND "${IRONGS_DXC_FLAGS}")
        foreach(constant IN LISTS ARG_CONSTANTS)
            list(APPEND flags -D "SPIRV_CROSS_CONSTANT_ID_${constant}")
        endforeach()
        add_custom_command(
            OUTPUT "${base}.hlsl" "${base}.dxil"
            COMMAND "${COREGS_GLSLANG}" -V --target-env vulkan1.2 "-I${COREGS_SHADER_DIR}" -S ${STAGE}
                    ${defines} -o "${base}.spv" "${SOURCE}"
            COMMAND "${IRONGS_SPIRV_CROSS}" "${base}.spv" --hlsl --shader-model 60 ${flip} --output "${base}.raw.hlsl"
            COMMAND ${CMAKE_COMMAND} "-DIN=${base}.raw.hlsl" "-DOUT=${base}.hlsl" -P "${IRONGS_HLSL_SCRIPT}"
            COMMAND "${IRONGS_DXC}" -nologo -T ${profile_${STAGE}} -E main ${flags} -Wno-ambig-lit-shift -WX
                    -Fo "${base}.dxil" "${base}.hlsl"
            DEPENDS "${SOURCE}" ${COREGS_SHADER_INCLUDES} "${IRONGS_HLSL_SCRIPT}"
            COMMENT "DXIL ${SYMBOL} (${STAGE})"
            VERBATIM)
        add_custom_command(
            OUTPUT "${base}_dxil.cpp"
            COMMAND ${CMAKE_COMMAND} "-DIN=${base}.dxil" "-DCPP=${base}_dxil.cpp" "-DSYMBOL=${SYMBOL}_dxil" -P "${IRONGS_BYTES_SCRIPT}"
            DEPENDS "${base}.dxil" "${IRONGS_BYTES_SCRIPT}" VERBATIM)
        set(files "${base}_dxil.cpp")
        if(ARG_TEXT_ONLY)
            set(files "")
        endif()
        if(ARG_TEXT OR ARG_TEXT_ONLY)
            add_custom_command(
                OUTPUT "${base}_hlsl.cpp"
                COMMAND ${CMAKE_COMMAND} "-DIN=${base}.hlsl" "-DCPP=${base}_hlsl.cpp" "-DSYMBOL=${SYMBOL}_hlsl" -P "${IRONGS_BYTES_SCRIPT}"
                DEPENDS "${base}.hlsl" "${IRONGS_BYTES_SCRIPT}" VERBATIM)
            list(APPEND files "${base}_hlsl.cpp")
        endif()
        set(COREGS_SHADER_CPP_FILES ${COREGS_SHADER_CPP_FILES} ${files} PARENT_SCOPE)
    endfunction()

    set(pixel "${COREGS_SHADER_DIR}/hw_pixel_uber.frag")
    irongs_add_hlsl(hw_vertex_core2 "${COREGS_SHADER_DIR}/hw_vertex.vert" vert DEFINES HWR_FLAT_COLOUR=0 HWR_PALETTE_ROW=1)
    irongs_add_hlsl(hw_vertex_point_quad "${COREGS_SHADER_DIR}/hw_vertex.vert" vert DEFINES HWR_FLAT_COLOUR=0 HWR_POINT_QUAD=1 HWR_PALETTE_ROW=1)
    irongs_add_hlsl(hw_pixel_uber_core2 "${pixel}" frag TEXT_ONLY DEFINES HWR_FLAT_COLOUR=0 HWR_EARLY_Z=1 HWR_PALETTE_ROW=1)
    irongs_add_hlsl(hw_pixel_uber_core2_interlock "${pixel}" frag TEXT_ONLY DEFINES HWR_FLAT_COLOUR=0 HWR_INTERLOCK=1 HWR_EARLY_Z=1 HWR_PALETTE_ROW=1)
    irongs_add_hlsl(hw_pixel_uber_core2_rop "${pixel}" frag TEXT_ONLY DEFINES HWR_FLAT_COLOUR=0 HWR_ROP=1 HWR_PALETTE_ROW=1)
    irongs_add_hlsl(hw_pixel_uber_core2_rop_blend "${pixel}" frag TEXT_ONLY DEFINES HWR_FLAT_COLOUR=0 HWR_ROP=2 HWR_PALETTE_ROW=1)
    # The uber pipelines must exist before any run-time compile: one per value of constant 104 (the quarters of a fractional
    # scale, 0 at whole ones), with constant 103 at its default of 2 (IN-492).
    foreach(quarters 0 2 3 5 6 7)
        irongs_add_hlsl(hw_pixel_uber_core2_q${quarters} "${pixel}" frag
                        DEFINES HWR_FLAT_COLOUR=0 HWR_EARLY_Z=1 HWR_PALETTE_ROW=1 CONSTANTS 103=2u 104=${quarters}u)
        irongs_add_hlsl(hw_pixel_uber_core2_interlock_q${quarters} "${pixel}" frag
                        DEFINES HWR_FLAT_COLOUR=0 HWR_INTERLOCK=1 HWR_EARLY_Z=1 HWR_PALETTE_ROW=1 CONSTANTS 103=2u 104=${quarters}u)
    endforeach()
    foreach(kernel hw_glm_decode core2_patch_glm core2_clut_target)
        irongs_add_hlsl(${kernel} "${COREGS_SHADER_DIR}/${kernel}.comp" comp DEFINES IRONGS_GLM_READONLY=1)
    endforeach()
    foreach(kernel core2_materialize core2_patch core2_reduce core2_tone core2_compose core2_fill core2_present_scale
                   core2_present_blit
                   hw_deinterlace_scaled hw_postfx_fxaa)
        irongs_add_hlsl(${kernel} "${COREGS_SHADER_DIR}/${kernel}.comp" comp)
    endforeach()
    message(STATUS "IronGS: Direct3D 12 shaders with ${IRONGS_DXC} (${IRONGS_DXC_FLAGS})")
elseif(WIN32)
    message(STATUS "IronGS: no spirv-cross or dxc beside glslangValidator: built without the Direct3D 12 backend")
endif()
set(IRONGS_DX12_SHADERS ${IRONGS_DX12_SHADERS} PARENT_SCOPE)
set(IRONGS_HAVE_DX12 ${IRONGS_DX12_SHADERS} CACHE INTERNAL "IronDX12GS is part of this build (for tests/)")
set(IRONGS_DXC "${IRONGS_DXC}" PARENT_SCOPE)

# ---- Direct3D 11 (IronDX11GS, G5) -------------------------------------------------------------
# The same GLSL again, for Shader Model 5.0: glslang -> SPIR-V -> SPIRV-Cross -> HLSL -> FXC -> DXBC. FXC comes with the Windows
# SDK; the variants of the pixel stage are compiled while the game runs by the d3dcompiler_47.dll that Windows carries.
# -DIRONGS_SM5 marks this build in the sources.
file(GLOB IRONGS_KIT_BINS "$ENV{ProgramFiles\(x86\)}/Windows Kits/10/bin/10.*/x64")
list(SORT IRONGS_KIT_BINS COMPARE NATURAL ORDER DESCENDING)
find_program(IRONGS_FXC NAMES fxc HINTS "$ENV{WindowsSdkVerBinPath}/x64" ${IRONGS_KIT_BINS})
set(IRONGS_DX11_SHADERS OFF)
if(WIN32 AND IRONGS_SPIRV_CROSS AND IRONGS_FXC)
    set(IRONGS_DX11_SHADERS ON)
    set(IRONGS_HLSL11_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/fix_hlsl11.cmake")
    set(IRONGS_BYTES_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/embed_bytes.cmake")
    # irongs_add_hlsl11(<symbol> <source> <vert|frag|comp> [TEXT] [ORDERED] [QUICK] [DEFINES ...] [CONSTANTS id=value ...]):
    # <symbol>_dxbc, or <symbol>_hlsl with TEXT. QUICK: /O1 (the uber pixel shader takes FXC a minute with /O3, and no less GPU).
    function(irongs_add_hlsl11 SYMBOL SOURCE STAGE)
        cmake_parse_arguments(ARG "TEXT;ORDERED;QUICK" "" "DEFINES;CONSTANTS" ${ARGN})
        set(defines -DIRONGS_HLSL=1 -DIRONGS_SM5=1)
        foreach(define IN LISTS ARG_DEFINES)
            list(APPEND defines "-D${define}")
        endforeach()
        set(base "${CMAKE_CURRENT_BINARY_DIR}/dx11_${SYMBOL}")
        set(profile_vert vs_5_0)
        set(profile_frag ps_5_0)
        set(profile_comp cs_5_0)
        set(flip "")
        if(STAGE STREQUAL "vert")
            set(flip --flip-vert-y)
        endif()
        set(level /O3)
        if(ARG_QUICK)
            set(level /O1)
        endif()
        set(constants "")
        foreach(constant IN LISTS ARG_CONSTANTS)
            list(APPEND constants /D "SPIRV_CROSS_CONSTANT_ID_${constant}")
        endforeach()
        add_custom_command(
            OUTPUT "${base}.hlsl"
            COMMAND "${COREGS_GLSLANG}" -V --target-env vulkan1.2 "-I${COREGS_SHADER_DIR}" -S ${STAGE}
                    ${defines} -o "${base}.spv" "${SOURCE}"
            COMMAND "${IRONGS_SPIRV_CROSS}" "${base}.spv" --hlsl --shader-model 50 ${flip} --output "${base}.raw.hlsl"
            COMMAND ${CMAKE_COMMAND} "-DIN=${base}.raw.hlsl" "-DOUT=${base}.hlsl" "-DORDERED=${ARG_ORDERED}" -P "${IRONGS_HLSL11_SCRIPT}"
            DEPENDS "${SOURCE}" ${COREGS_SHADER_INCLUDES} "${IRONGS_HLSL11_SCRIPT}"
            COMMENT "HLSL 5.0 ${SYMBOL} (${STAGE})"
            VERBATIM)
        set(kind hlsl)
        if(NOT ARG_TEXT)
            set(kind dxbc)
            add_custom_command(
                OUTPUT "${base}.dxbc"
                COMMAND "${IRONGS_FXC}" /nologo /T ${profile_${STAGE}} /E main ${level} ${constants} /Fo "${base}.dxbc" "${base}.hlsl"
                DEPENDS "${base}.hlsl"
                COMMENT "DXBC ${SYMBOL} (${STAGE})"
                VERBATIM)
        endif()
        add_custom_command(
            OUTPUT "${base}_${kind}.cpp"
            COMMAND ${CMAKE_COMMAND} "-DIN=${base}.${kind}" "-DCPP=${base}_${kind}.cpp" "-DSYMBOL=${SYMBOL}_${kind}" -DSPACE=dx11
                    -P "${IRONGS_BYTES_SCRIPT}"
            DEPENDS "${base}.${kind}" "${IRONGS_BYTES_SCRIPT}" VERBATIM)
        set(COREGS_SHADER_CPP_FILES ${COREGS_SHADER_CPP_FILES} "${base}_${kind}.cpp" PARENT_SCOPE)
    endfunction()

    set(pixel "${COREGS_SHADER_DIR}/hw_pixel_uber.frag")
    set(core2 HWR_FLAT_COLOUR=0 HWR_PALETTE_ROW=1)
    irongs_add_hlsl11(hw_vertex_core2 "${COREGS_SHADER_DIR}/hw_vertex.vert" vert DEFINES ${core2})
    irongs_add_hlsl11(hw_vertex_point_quad "${COREGS_SHADER_DIR}/hw_vertex.vert" vert DEFINES ${core2} HWR_POINT_QUAD=1)
    irongs_add_hlsl11(hw_pixel_uber_core2 "${pixel}" frag TEXT DEFINES ${core2} HWR_EARLY_Z=1)
    irongs_add_hlsl11(hw_pixel_uber_core2_ordered "${pixel}" frag TEXT ORDERED DEFINES ${core2} HWR_EARLY_Z=1)
    irongs_add_hlsl11(hw_pixel_uber_core2_rop "${pixel}" frag TEXT DEFINES ${core2} HWR_ROP=1)
    irongs_add_hlsl11(hw_pixel_uber_core2_rop_blend "${pixel}" frag TEXT DEFINES ${core2} HWR_ROP=2)
    foreach(quarters 0 2 3 5 6 7)
        irongs_add_hlsl11(hw_pixel_uber_core2_q${quarters} "${pixel}" frag QUICK
                          DEFINES ${core2} HWR_EARLY_Z=1 CONSTANTS 103=2u 104=${quarters}u)
        irongs_add_hlsl11(hw_pixel_uber_core2_ordered_q${quarters} "${pixel}" frag QUICK ORDERED
                          DEFINES ${core2} HWR_EARLY_Z=1 CONSTANTS 103=2u 104=${quarters}u)
    endforeach()
    set(quad "${CMAKE_CURRENT_BINARY_DIR}/dx11_core2_line_quad")
    add_custom_command(
        OUTPUT "${quad}.dxbc"
        COMMAND "${IRONGS_FXC}" /nologo /T gs_5_0 /E main /O3 /Fo "${quad}.dxbc" "${COREGS_SHADER_DIR}/core2_line_quad.hlsl"
        DEPENDS "${COREGS_SHADER_DIR}/core2_line_quad.hlsl" COMMENT "DXBC core2_line_quad (geometry)" VERBATIM)
    add_custom_command(
        OUTPUT "${quad}_dxbc.cpp"
        COMMAND ${CMAKE_COMMAND} "-DIN=${quad}.dxbc" "-DCPP=${quad}_dxbc.cpp" -DSYMBOL=core2_line_quad_dxbc -DSPACE=dx11 -P "${IRONGS_BYTES_SCRIPT}"
        DEPENDS "${quad}.dxbc" "${IRONGS_BYTES_SCRIPT}" VERBATIM)
    list(APPEND COREGS_SHADER_CPP_FILES "${quad}_dxbc.cpp")
    foreach(kernel hw_glm_decode core2_patch_glm core2_clut_target)
        irongs_add_hlsl11(${kernel} "${COREGS_SHADER_DIR}/${kernel}.comp" comp DEFINES IRONGS_GLM_READONLY=1)
    endforeach()
    foreach(kernel core2_materialize core2_patch core2_reduce core2_tone core2_compose core2_fill core2_present_scale
                   core2_present_blit hw_postfx_fxaa)
        irongs_add_hlsl11(${kernel} "${COREGS_SHADER_DIR}/${kernel}.comp" comp)
    endforeach()
    irongs_add_hlsl11(hw_deinterlace_scaled "${COREGS_SHADER_DIR}/hw_deinterlace_scaled.comp" comp DEFINES HWR_CONSTANT_INDEXING=1)
    message(STATUS "IronGS: Direct3D 11 shaders with ${IRONGS_FXC}")
elseif(WIN32)
    message(STATUS "IronGS: no spirv-cross or fxc: built without the Direct3D 11 backend")
endif()
set(IRONGS_DX11_SHADERS ${IRONGS_DX11_SHADERS} PARENT_SCOPE)
set(IRONGS_HAVE_DX11 ${IRONGS_DX11_SHADERS} CACHE INTERNAL "IronDX11GS is part of this build (for tests/)")

add_library(coregs_shaders STATIC ${COREGS_SHADER_CPP_FILES})
if(IRONGS_DX11_SHADERS)
    target_compile_definitions(coregs_shaders PUBLIC IRONGS_DX11=1)
endif()
if(IRONGS_DX12_SHADERS)
    target_compile_definitions(coregs_shaders PUBLIC IRONGS_DX12=1 "IRONGS_DXC_FLAGS=\"${IRONGS_DXC_FLAGS}\"")
endif()
target_include_directories(coregs_shaders PUBLIC "${COREGS_SHADER_DIR}")
target_compile_features(coregs_shaders PUBLIC cxx_std_20)
