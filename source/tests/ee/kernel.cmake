# Link the production CP0 operations without pulling in the syscall kernel,
# scheduler, device backends or game loader. The test harness supplies now().
function(ee_kernel output)
    set(source "${CMAKE_CURRENT_SOURCE_DIR}/../../engine/runtime/src/kernel.cpp")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${source}")
    file(READ "${source}" kernel)
    string(FIND "${kernel}" "std::uint32_t mfc0(" begin)
    string(FIND "${kernel}" "void set_interrupts(" last)
    if(begin LESS 0 OR last LESS_EQUAL begin)
        message(FATAL_ERROR "Cannot locate the CP0 helpers in kernel.cpp")
    endif()
    string(SUBSTRING "${kernel}" ${last} -1 tail)
    string(FIND "${tail}" "\n}\n" close)
    if(close LESS 0)
        message(FATAL_ERROR "Cannot locate the end of set_interrupts")
    endif()
    math(EXPR length "${last} + ${close} + 3 - ${begin}")
    string(SUBSTRING "${kernel}" ${begin} ${length} helpers)
    set(path "${CMAKE_CURRENT_BINARY_DIR}/ee_kernel.cpp")
    file(CONFIGURE OUTPUT "${path}" CONTENT [=[
#include "ps2/generated.hpp"
#include "ps2/system.hpp"
namespace ps2 {
@helpers@
}
]=] @ONLY)
    set(${output} "${path}" PARENT_SCOPE)
endfunction()
