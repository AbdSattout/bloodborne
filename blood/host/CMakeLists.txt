# bbhost.dll: what is not Blood yet. The original's graphics, network and remaining runtime modules, for
# the Blood loader (loader/). src/probe.c, the original program, is not in it.
cmake_minimum_required(VERSION 3.24)
project(bbhost LANGUAGES C CXX RC)
set(PORT ${CMAKE_CURRENT_SOURCE_DIR}/../..)
add_subdirectory(${PORT}/gpu gpu EXCLUDE_FROM_ALL)
# Online play is Blood (net/), so the game does without the original's, bbnet, and what that needs: protobuf, OpenSSL.
# Only the tests' references link it (`refs` below).
foreach (what LINK_LIBRARIES INTERFACE_LINK_LIBRARIES)
    get_target_property(value bbgpu ${what})
    list(REMOVE_ITEM value bbnet)
    set_property(TARGET bbgpu PROPERTY ${what} "${value}")
endforeach()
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
# The same for the graphics: the glue of a file in ported_gpu/ comes before libbbgpu.a, so the linker leaves the
# original's object there alone.
file(GLOB PORTED_GPU CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/ported_gpu/*.cpp)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
file(GLOB PORTED_NET CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/ported_net/*.cpp)
execute_process(COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/../tools/cut.py ${PORT} ${CMAKE_BINARY_DIR} ${PORTED_GPU} ${PORTED_NET}
    COMMAND_ERROR_IS_FATAL ANY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${PORTED_GPU} ${PORTED_NET} ${CMAKE_CURRENT_SOURCE_DIR}/../tools/cut.py)
# The router (UPnP) is the one file of bbnet that stays.
set(NET ${PORT}/gpu/bbnet/vendor/shadps4)
set_source_files_properties(${PORTED_NET} PROPERTIES INCLUDE_DIRECTORIES "${NET};${NET}/core/libraries/net;${MINIUPNPC_INCLUDE}"
    COMPILE_DEFINITIONS MINIUPNP_STATICLIB)
add_library(bbgpu_ported OBJECT ${PORTED_GPU} ${PORTED_NET})
foreach (what INCLUDE_DIRECTORIES COMPILE_DEFINITIONS COMPILE_OPTIONS CXX_STANDARD)
    get_target_property(value bbgpu ${what})
    if (value)
        set_target_properties(bbgpu_ported PROPERTIES ${what} "${value}")
    endif()
endforeach()
# Some of the original's files have settings of their own.
foreach (glue ${PORTED_GPU})
    file(STRINGS ${glue} cut REGEX "^// CUT ")
    if (cut MATCHES "// CUT ([^ ]+):")
        foreach (what INCLUDE_DIRECTORIES COMPILE_DEFINITIONS)
            get_source_file_property(value ${PORT}/gpu/shadps4/${CMAKE_MATCH_1} DIRECTORY ${PORT}/gpu ${what})
            if (value)
                set_source_files_properties(${glue} PROPERTIES ${what} "${value}")
            endif()
        endforeach()
    endif()
endforeach()
target_include_directories(bbgpu_ported PRIVATE ${CMAKE_BINARY_DIR})
target_link_libraries(bbgpu_ported PRIVATE bbgpu)
add_library(bbhost SHARED host.c $<TARGET_OBJECTS:bbgpu_ported> ${PORTED} ${RUNTIME} ${PORT}/src/compat_win.c ${CHALICE}
    ${CMAKE_CURRENT_SOURCE_DIR}/bbhost.def)
set_target_properties(bbhost PROPERTIES C_STANDARD 11 PREFIX "")
target_include_directories(bbhost PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${PORT} ${PORT}/src)
target_link_libraries(bbhost PRIVATE bbgpu atrac9 ${MINIUPNPC_LIBRARY} onecore bcrypt ws2_32 iphlpapi pdh advapi32 -pthread)
# Never built: host/quick.sh links the references with the libraries of its link line.
add_library(refs SHARED EXCLUDE_FROM_ALL host.c)
target_include_directories(refs PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${PORT} ${PORT}/src)
target_link_libraries(refs PRIVATE bbgpu bbnet atrac9 onecore bcrypt ws2_32 pdh advapi32 -pthread)
