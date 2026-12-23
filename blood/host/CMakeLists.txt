# bbhost.dll: what is not Blood yet. The original's graphics, network and remaining runtime modules, for
# the Blood loader (loader/). src/probe.c, the original program, is not in it.
cmake_minimum_required(VERSION 3.24)
project(bbhost LANGUAGES C CXX RC)
set(PORT ${CMAKE_CURRENT_SOURCE_DIR}/../..)
add_subdirectory(${PORT}/gpu gpu EXCLUDE_FROM_ALL)
# Runtime modules Blood has taken over, by file name (runtime_time.c;...).
include(${CMAKE_CURRENT_SOURCE_DIR}/ported.cmake)
file(GLOB RUNTIME CONFIGURE_DEPENDS ${PORT}/src/runtime*.c)
foreach (name ${PORTED})
    list(REMOVE_ITEM RUNTIME ${PORT}/src/${name})
endforeach()
add_library(bbhost SHARED host.c ${RUNTIME} ${PORT}/src/compat_win.c ${PORT}/src/local_chalice.cpp ${PORT}/src/lc_desc.cpp
    ${PORT}/src/lc_platform.cpp ${PORT}/src/offline_slot.cpp ${CMAKE_CURRENT_SOURCE_DIR}/bbhost.def)
set_target_properties(bbhost PROPERTIES C_STANDARD 11 PREFIX "")
target_include_directories(bbhost PRIVATE ${PORT} ${PORT}/src)
target_link_libraries(bbhost PRIVATE bbgpu atrac9 onecore bcrypt ws2_32 pdh advapi32 -pthread)
