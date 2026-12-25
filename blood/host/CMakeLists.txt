# bbhost.dll: the libraries that Blood calls (bbhost.def), nothing of the port's own. With BB_REFS also the original's
# graphics and online side, for the tests' references (quick.sh).
cmake_minimum_required(VERSION 3.24)
project(bbhost LANGUAGES C CXX)
option(BB_REFS "Also the original program's libraries, which only the tests need" OFF)
get_filename_component(PORT ${CMAKE_CURRENT_SOURCE_DIR}/../.. ABSOLUTE)
set(THIRD_PARTY ${PORT}/gpu/third_party)

# The native Linux milestone needs only VMA. Vulkan is loaded with dlopen by Blood, so this library
# deliberately has no loader, window-system, renderer, FSR, media, or networking dependency.
if (CMAKE_SYSTEM_NAME STREQUAL "Linux")
    if (BB_REFS)
        message(FATAL_ERROR "BB_REFS is still a Windows-only host build; use the root gpu/CMakeLists.txt for Linux references")
    endif()
    find_path(VMA_INCLUDE_DIR vk_mem_alloc.h PATH_SUFFIXES vma REQUIRED)
    find_path(VULKAN_INCLUDE_DIR vulkan/vulkan.h REQUIRED)
    add_library(bbhost SHARED libs/vma.cpp libs/xxhash.c libs/format.c)
    set_target_properties(bbhost PROPERTIES CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON)
    target_include_directories(bbhost PRIVATE ${VMA_INCLUDE_DIR} ${VULKAN_INCLUDE_DIR})
    target_compile_options(bbhost PRIVATE -fno-omit-frame-pointer)
    target_link_libraries(bbhost PRIVATE ${CMAKE_DL_LIBS})
    add_executable(format-test EXCLUDE_FROM_ALL libs/format_test.c libs/format.c)
    return()
endif()

find_path(MINIUPNPC_INCLUDE miniupnpc.h PATH_SUFFIXES miniupnpc REQUIRED)
find_library(MINIUPNPC_LIBRARY NAMES libminiupnpc.a REQUIRED)
find_path(VMA_INCLUDE_DIR vk_mem_alloc.h PATH_SUFFIXES vma REQUIRED)
find_package(Vulkan REQUIRED)
if (BB_REFS)
    # It has FSR and ATRAC9, too.
    enable_language(RC)
    add_subdirectory(${PORT}/gpu gpu EXCLUDE_FROM_ALL)
else()
    # As gpu/CMakeLists.txt has them.
    set(FFX_VK_PORTABLE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(FFX_VK_PORTABLE_BUILD_PROBE OFF CACHE BOOL "" FORCE)
    set(CMAKE_CXX_STANDARD 23)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    add_compile_options(-fno-omit-frame-pointer "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include \"${PORT}/gpu/mingw_libcxx_compat.h\">")
    add_subdirectory(${THIRD_PARTY}/fsr-vulkan gpu/third_party/fsr-vulkan EXCLUDE_FROM_ALL)
    file(GLOB ATRAC9 CONFIGURE_DEPENDS ${PORT}/third_party/LibAtrac9/C/src/*.c)
    add_library(atrac9 STATIC ${ATRAC9})
    target_compile_options(atrac9 PRIVATE -w)
    set_target_properties(atrac9 PROPERTIES C_STANDARD 99)
endif()
add_library(imgui STATIC ${THIRD_PARTY}/imgui/imgui.cpp ${THIRD_PARTY}/imgui/imgui_draw.cpp ${THIRD_PARTY}/imgui/imgui_tables.cpp
    ${THIRD_PARTY}/imgui/imgui_widgets.cpp ${THIRD_PARTY}/imgui/backends/imgui_impl_vulkan.cpp)
target_include_directories(imgui PUBLIC ${THIRD_PARTY}/imgui ${THIRD_PARTY}/imgui/backends)
target_compile_definitions(imgui PUBLIC IMGUI_IMPL_VULKAN_NO_PROTOTYPES VK_USE_PLATFORM_WIN32_KHR NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(imgui PUBLIC Vulkan::Headers)
# What a library needs to be called from Blood: its code, where it is only a header, or plain functions for ImGui.
add_library(bbhost SHARED libs/imgui.cpp libs/vma.cpp libs/stb_truetype.c ${CMAKE_CURRENT_SOURCE_DIR}/bbhost.def)
set_target_properties(bbhost PROPERTIES PREFIX "" CXX_STANDARD 23)
target_include_directories(bbhost PRIVATE ${VMA_INCLUDE_DIR})
target_compile_definitions(bbhost PRIVATE BB_FONT_PATH="${THIRD_PARTY}/fonts/DejaVuSans.ttf")
set_source_files_properties(libs/imgui.cpp PROPERTIES OBJECT_DEPENDS ${THIRD_PARTY}/fonts/DejaVuSans.ttf)
target_link_libraries(bbhost PRIVATE imgui atrac9 ffx-vulkan::portable ffx-vulkan::fsr4-v07-vulkan ffx-vulkan::fsr3-vk-framegeneration-3.1.6
    Vulkan::Vulkan ${MINIUPNPC_LIBRARY} ws2_32 iphlpapi)
if (BB_REFS)
    # Never built: quick.sh links the references with the libraries of its link line.
    add_library(refs SHARED EXCLUDE_FROM_ALL ${PORT}/src/compat_win.c)
    target_link_libraries(refs PRIVATE bbgpu bbnet atrac9 onecore bcrypt ws2_32 pdh advapi32 -pthread)
endif()
