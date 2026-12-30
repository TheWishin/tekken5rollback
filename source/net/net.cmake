# SPDX-License-Identifier: GPL-3.0-or-later
function(ps2g_add_net target)
    set(dir "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
    target_sources(${target} PRIVATE "${dir}/wire.cpp" "${dir}/session.cpp" "${dir}/transport.cpp"
        "${dir}/control.cpp" "${dir}/direct.cpp" "${dir}/lockstep.cpp" "${dir}/rollback_driver.cpp")
    # The match driver is one library of the whole build (host/CMakeLists.txt: PS2G_MATCH_GAME); without it a
    # scripted pair still runs (tests/net/lockstep_pair.py).
    if(TARGET ps2g_match)
        target_compile_definitions(${target} PRIVATE PS2G_MATCH_DRIVER)
        target_link_libraries(${target} PRIVATE ps2g_match)
    endif()
    if(WIN32)
        target_link_libraries(${target} PRIVATE ws2_32 winmm)
    endif()
endfunction()
