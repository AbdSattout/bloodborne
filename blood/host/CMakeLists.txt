# bbhost.dll: what is not Blood yet. The original's graphics, network and remaining runtime modules, for
# the Blood loader (loader/). src/probe.c, the original program, is not in it.
cmake_minimum_required(VERSION 3.24)
project(bbhost LANGUAGES C CXX RC)
set(PORT ${CMAKE_CURRENT_SOURCE_DIR}/../..)
add_subdirectory(${PORT}/gpu gpu EXCLUDE_FROM_ALL)
# A module in ported/ is Blood now, and only its glue is C.
file(GLOB PORTED CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/ported/*.c)
file(GLOB RUNTIME CONFIGURE_DEPENDS ${PORT}/src/runtime*.c)
foreach (file ${PORTED})
    get_filename_component(name ${file} NAME)
    list(REMOVE_ITEM RUNTIME ${PORT}/src/${name})
endforeach()
# The four files of the chalice module are one: ported/local_chalice.c takes them all out.
set(CHALICE)
if (NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/ported/local_chalice.c)
    set(CHALICE ${PORT}/src/local_chalice.cpp ${PORT}/src/lc_desc.cpp ${PORT}/src/lc_platform.cpp ${PORT}/src/offline_slot.cpp)
endif()
add_library(bbhost SHARED host.c ${PORTED} ${RUNTIME} ${PORT}/src/compat_win.c ${CHALICE} ${CMAKE_CURRENT_SOURCE_DIR}/bbhost.def)
set_target_properties(bbhost PROPERTIES C_STANDARD 11 PREFIX "")
target_include_directories(bbhost PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${PORT} ${PORT}/src)
target_link_libraries(bbhost PRIVATE bbgpu atrac9 onecore bcrypt ws2_32 pdh advapi32 -pthread)
