# Native Windows x64 foundation; the runtime/bridge integration is a separate
# target boundary until the ARM64 guest can actually execute on x64.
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
find_path(DSR_VULKAN_HEADERS vulkan/vulkan.h REQUIRED)
set(DSR_SRC "${CMAKE_SOURCE_DIR}/src")
add_executable(dsrm_desktop
    desktop_main.cpp
    desktop_vulkan.cpp
    "${DSR_SRC}/common/virtual_memory.cpp"
    "${DSR_SRC}/common/log.cpp"
    "${DSR_SRC}/loader/module.cpp"
    "${DSR_SRC}/loader/nso.cpp"
    "${DSR_SRC}/loader/sha256.cpp"
    "${DSR_SRC}/loader/thunks.cpp"
    "${DSR_SRC}/loader/dynamic_thunks.cpp"
    "${DSR_SRC}/loader/guest_thunk_registry.cpp"
    "${DSR_SRC}/arch/arch.cpp"
    "${DSR_SRC}/arch/x64/guest_abi.cpp"
    "${DSR_SRC}/arch/x64/dynarmic_guest.cpp")
target_include_directories(dsrm_desktop PRIVATE "${DSR_SRC}" "${DSR_VULKAN_HEADERS}")
target_compile_definitions(dsrm_desktop PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE
    _WIN32_WINNT=0x0A00 DSR_DESKTOP_FOUNDATION=1 DSR_X64_GUEST_BACKEND=1)
target_compile_options(dsrm_desktop PRIVATE -Wall -Wextra -Wno-unused-parameter
    -Wno-missing-field-initializers -Wno-cast-function-type)
target_link_options(dsrm_desktop PRIVATE -static -municode)
target_link_libraries(dsrm_desktop PRIVATE user32 dynarmic)
set_target_properties(dsrm_desktop PROPERTIES OUTPUT_NAME "DSRM-Desktop-Foundation")
dsr_attach_shaders(dsrm_desktop)

install(TARGETS dsrm_desktop RUNTIME DESTINATION . COMPONENT DesktopRuntime)
install(DIRECTORY "${CMAKE_BINARY_DIR}/generated/" DESTINATION shaders COMPONENT DesktopRuntime
        FILES_MATCHING PATTERN "*.spv")

install(FILES "${dynarmic_SOURCE_DIR}/LICENSE.txt" DESTINATION licenses
        RENAME Dynarmic-LICENSE.txt COMPONENT DesktopRuntime)
# Compile the original backend and native desktop adapters from shared sources.
# The archive will be linked to the complete Windows HLE runtime after the
# remaining OS/networking dependencies are ported; no alternate renderer.
add_library(dsrm_desktop_runtime_parts STATIC
    "${DSR_SRC}/hle/nvn/vk_backend.cpp"
    "${DSR_SRC}/hle/nvn/commands.cpp"
    "${DSR_SRC}/hle/nvn/null_driver.cpp"
    "${DSR_SRC}/hle/nvn/state.cpp"
    "${DSR_SRC}/hle/nvn/shader/translator.cpp"
    "${DSR_SRC}/hle/audio.cpp"
    "${DSR_SRC}/hle/hid.cpp"
    "${DSR_SRC}/hle/os/memory_time.cpp"
    "${DSR_SRC}/hle/os/primitives.cpp"
    desktop_audio.cpp
    desktop_input.cpp)
target_include_directories(dsrm_desktop_runtime_parts PRIVATE
    "${DSR_SRC}" "${DSR_VULKAN_HEADERS}" "${CMAKE_SOURCE_DIR}/third_party/spirv")
target_compile_definitions(dsrm_desktop_runtime_parts PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN
    _WIN32_WINNT=0x0A00 DSR_X64_GUEST_BACKEND=1 DSR_DESKTOP_RENDERER=1)
target_compile_options(dsrm_desktop_runtime_parts PRIVATE -Wall -Wextra
    -Wno-unused-parameter -Wno-missing-field-initializers -Wno-cast-function-type)
target_link_libraries(dsrm_desktop_runtime_parts PRIVATE user32 dwmapi psapi winmm synchronization)
dsr_attach_shaders(dsrm_desktop_runtime_parts)
add_dependencies(dsrm_desktop dsrm_desktop_runtime_parts)
