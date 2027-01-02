# The desktop executable and shared object runtime are both eligible for LTO.
# Keep this opt-in so local/debug builds retain fast incremental compilation.
if(DSR_ENABLE_IPO)
    include(CheckIPOSupported)
    check_ipo_supported(RESULT DSR_DESKTOP_IPO_OK
        OUTPUT DSR_DESKTOP_IPO_REASON LANGUAGES C CXX)
    if(NOT DSR_DESKTOP_IPO_OK)
        message(FATAL_ERROR "DSRM Desktop IPO/LTO is unavailable: ${DSR_DESKTOP_IPO_REASON}")
    endif()
    set_property(TARGET dsrm_desktop_core dsrm_desktop
        PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
    message(STATUS "dsr desktop: interprocedural optimization enabled")
endif()

# Native Win64 development runtime, using the shared HLE/NVN object library.
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64|X86_64)$")
    message(FATAL_ERROR "DSRM Desktop currently targets Windows x86-64")
endif()
if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU" OR MSVC)
    message(FATAL_ERROR "Use the native MSYS2 CLANG64/UCRT64 toolchain (GNU-style frontend)")
endif()

# Pinned permissively licensed upstream AArch64 recompiler. No tests, no
# Android toolchain; CMake FetchContent supports an existing local checkout
# via FETCHCONTENT_SOURCE_DIR_DYNARMIC.
include(FetchContent)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(DYNARMIC_TESTS OFF CACHE BOOL "" FORCE)
set(DYNARMIC_FRONTENDS A64 CACHE STRING "" FORCE)
set(DYNARMIC_USE_BUNDLED_EXTERNALS ON CACHE BOOL "" FORCE)
set(DYNARMIC_WARNINGS_AS_ERRORS OFF CACHE BOOL "" FORCE)
set(DYNARMIC_USE_PRECOMPILED_HEADERS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(dynarmic
    GIT_REPOSITORY https://github.com/lioncash/dynarmic.git
    GIT_TAG a41c380246d3d9f9874f0f792d234dc0cc17c180)
FetchContent_MakeAvailable(dynarmic)
# The pinned Dynarmic IR header uses std::vector without including <vector>.
# CLANG64/libc++ does not provide it transitively. Patch the downloaded
# header before compilation, including on cached/reused dependency checkouts.
set(_dsr_dynarmic_ir_header "${dynarmic_SOURCE_DIR}/src/dynarmic/ir/ir_emitter.h")
file(READ "${_dsr_dynarmic_ir_header}" _dsr_dynarmic_ir_original)
if(NOT _dsr_dynarmic_ir_original MATCHES "#include[ \t]*<vector>")
    string(REPLACE "#include <mcl/stdint.hpp>"
                   "#include <vector>\n\n#include <mcl/stdint.hpp>"
                   _dsr_dynarmic_ir_fixed "${_dsr_dynarmic_ir_original}")
    if(_dsr_dynarmic_ir_fixed STREQUAL _dsr_dynarmic_ir_original)
        message(FATAL_ERROR "Dynarmic IR compatibility patch: include anchor not found")
    endif()
    file(WRITE "${_dsr_dynarmic_ir_header}" "${_dsr_dynarmic_ir_fixed}")
endif()
# Clang 23 rejects subtracting pointers from separate evaluations of an
# FMT_STRING literal. Use the stored view for both the parser and checker.
# Keep fmt's compile-time format validation and all Android targets unchanged.
if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 23)
    set(_dsr_fmt_core "${dynarmic_SOURCE_DIR}/externals/fmt/include/fmt/core.h")
    if(EXISTS "${_dsr_fmt_core}")
        file(READ "${_dsr_fmt_core}" _dsr_fmt_original)
        string(REPLACE "detail::parse_format_string<true>(str_, checker(s));"
                       "detail::parse_format_string<true>(str_, checker(str_));"
                       _dsr_fmt_fixed "${_dsr_fmt_original}")
        if(NOT _dsr_fmt_fixed STREQUAL _dsr_fmt_original)
            file(WRITE "${_dsr_fmt_core}" "${_dsr_fmt_fixed}")
        endif()
    endif()
endif()
# CLANG64 23 + libc++ fails to match mcl's dependent template-template pack
# against std::integer_sequence in the fixed-point emitter. Provide an exact
# standard sequence specialization without changing the generic mcl adapter.
set(_dsr_mcl_lift "${dynarmic_SOURCE_DIR}/externals/mcl/include/mcl/mp/typelist/lift_sequence.hpp")
file(READ "${_dsr_mcl_lift}" _dsr_mcl_lift_original)
if(NOT _dsr_mcl_lift_original MATCHES "lift_sequence_impl<std::integer_sequence")
    string(REPLACE "#include <type_traits>" "#include <type_traits>\n#include <utility>"
        _dsr_mcl_lift_fixed "${_dsr_mcl_lift_original}")
    set(_dsr_mcl_lift_before "${_dsr_mcl_lift_fixed}")
    string(REPLACE "template<class T, template<class, T...> class VLT, T... values>"
        "template<class T, T... values>\nstruct lift_sequence_impl<std::integer_sequence<T, values...>> {\n    using type = list<std::integral_constant<T, values>...>;\n};\n\ntemplate<class T, template<class, T...> class VLT, T... values>"
        _dsr_mcl_lift_fixed "${_dsr_mcl_lift_fixed}")
    if(_dsr_mcl_lift_fixed STREQUAL _dsr_mcl_lift_before)
        message(FATAL_ERROR "Dynarmic mcl compatibility patch: sequence anchor not found")
    endif()
    file(WRITE "${_dsr_mcl_lift}" "${_dsr_mcl_lift_fixed}")
endif()

# The pinned fmt uses a private libc++ header and __stdoutbuf internals to
# write Unicode directly to Windows consoles. Modern libc++ no longer ships
# <__std_stream> at that path (CI: fatal error in reg_alloc.cpp). Use fmt's
# public ostream fallback instead; keep the MSVC/libstdc++ paths and the
# normal formatting implementation unchanged.
set(_dsr_fmt_ostream "${dynarmic_SOURCE_DIR}/externals/fmt/include/fmt/ostream.h")
file(READ "${_dsr_fmt_ostream}" _dsr_fmt_ostream_original)
# Windows Git checkouts can use CRLF; normalize before matching pinned blocks.
string(REPLACE "\r\n" "\n" _dsr_fmt_ostream_original "${_dsr_fmt_ostream_original}")
if(_dsr_fmt_ostream_original MATCHES "__std_stream|__stdoutbuf")
    string(REPLACE [=[#elif defined(_WIN32) && defined(_LIBCPP_VERSION)
#  include <__std_stream>
]=] "" _dsr_fmt_ostream_fixed "${_dsr_fmt_ostream_original}")
    string(REPLACE [=[#elif defined(_WIN32) && defined(_LIBCPP_VERSION)
template class file_access<file_access_tag, std::__stdoutbuf<char>,
                           &std::__stdoutbuf<char>::__file_>;
auto get_file(std::__stdoutbuf<char>&) -> FILE*;
]=] "" _dsr_fmt_ostream_fixed "${_dsr_fmt_ostream_fixed}")
    string(REPLACE [=[#elif defined(_WIN32) && defined(_LIBCPP_VERSION)
  if (auto* buf = dynamic_cast<std::__stdoutbuf<char>*>(os.rdbuf()))
    if (FILE* f = get_file(*buf)) return write_console(f, data);
]=] "" _dsr_fmt_ostream_fixed "${_dsr_fmt_ostream_fixed}")
    if(_dsr_fmt_ostream_fixed MATCHES "__std_stream|__stdoutbuf")
        message(FATAL_ERROR "Dynarmic fmt ostream compatibility patch: private libc++ references remain")
    endif()
    file(WRITE "${_dsr_fmt_ostream}" "${_dsr_fmt_ostream_fixed}")
endif()

find_path(DSR_VULKAN_HEADERS vulkan/vulkan.h REQUIRED)
set(DSR_SRC "${CMAKE_SOURCE_DIR}/src")
# Use precisely the same HLE/runtime source list as the Android core. Native
# Windows diagnostics replace the platform-specific signal/procfs implementation.
set(DESKTOP_CORE_SOURCES ${DSR_CORE_SOURCES})
list(FILTER DESKTOP_CORE_SOURCES EXCLUDE REGEX "/common/(crash|profiler)[.]cpp$")
add_library(dsrm_desktop_core OBJECT ${DESKTOP_CORE_SOURCES}
    "${DSR_SRC}/arch/x64/guest_abi.cpp"
    "${DSR_SRC}/arch/x64/guest_printf.cpp"
    "${DSR_SRC}/arch/x64/guest_quad.cpp"
    "${DSR_SRC}/arch/x64/dynarmic_guest.cpp"
    desktop_diagnostics.cpp desktop_audio.cpp desktop_input.cpp desktop_media.cpp)
target_include_directories(dsrm_desktop_core PUBLIC "${DSR_SRC}"
    "${DSR_VULKAN_HEADERS}" "${CMAKE_SOURCE_DIR}/third_party/spirv")
target_compile_definitions(dsrm_desktop_core PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE
    _WIN32_WINNT=0x0A00 DSR_X64_GUEST_BACKEND=1 DSR_X64_GAME_RUNTIME=1 DSR_DESKTOP_RENDERER=1)
target_compile_options(dsrm_desktop_core PRIVATE -Wall -Wextra
    -Wno-unused-parameter -Wno-missing-field-initializers -Wno-cast-function-type -fno-omit-frame-pointer)
find_package(Threads REQUIRED)
target_link_libraries(dsrm_desktop_core PUBLIC dynarmic Threads::Threads user32 dwmapi psapi winmm synchronization ws2_32 mfplat mfreadwrite mfuuid ole32)
dsr_attach_shaders(dsrm_desktop_core)

add_executable(dsrm_desktop desktop_main.cpp desktop_vulkan.cpp desktop_launcher.cpp desktop_lobby.cpp)
target_link_libraries(dsrm_desktop PRIVATE dsrm_desktop_core shell32 ole32 gdi32 winhttp uuid)
# Compatible builds are identified by their actual desktop revision, never
# by a copied Android version string. Keep the ID within the lobby's limit.
set(_desktop_build "desktop-${DSR_BUILD_ID}")
if(DEFINED ENV{GITHUB_SHA} AND DEFINED ENV{GITHUB_RUN_ID} AND DEFINED ENV{GITHUB_RUN_ATTEMPT})
    set(_desktop_build "desktop-$ENV{GITHUB_RUN_ID}.$ENV{GITHUB_RUN_ATTEMPT}.$ENV{GITHUB_SHA}")
endif()
target_compile_definitions(dsrm_desktop PRIVATE DSR_DESKTOP_BUILD_ID="${_desktop_build}")
target_link_options(dsrm_desktop PRIVATE -static -municode)
set_target_properties(dsrm_desktop PROPERTIES OUTPUT_NAME "DSRM-Desktop")
install(TARGETS dsrm_desktop RUNTIME DESTINATION . COMPONENT DesktopRuntime)
install(DIRECTORY "${CMAKE_BINARY_DIR}/generated/" DESTINATION shaders COMPONENT DesktopRuntime
        FILES_MATCHING PATTERN "*.spv")
install(FILES "${dynarmic_SOURCE_DIR}/LICENSE.txt" DESTINATION licenses
        RENAME Dynarmic-LICENSE.txt COMPONENT DesktopRuntime)
