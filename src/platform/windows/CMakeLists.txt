# Native Windows x64 foundation; the runtime/bridge integration is a separate
# target boundary until the ARM64 guest can actually execute on x64.
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64|X86_64)$")
    message(FATAL_ERROR "DSRM Desktop currently targets Windows x86-64")
endif()
if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU" OR MSVC)
    message(FATAL_ERROR "Use the native MSYS2 CLANG64/UCRT64 toolchain (GNU-style frontend)")
endif()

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
    "${DSR_SRC}/arch/arch.cpp")
target_include_directories(dsrm_desktop PRIVATE "${DSR_SRC}" "${DSR_VULKAN_HEADERS}")
target_compile_definitions(dsrm_desktop PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE
    _WIN32_WINNT=0x0A00 DSR_DESKTOP_FOUNDATION=1)
target_compile_options(dsrm_desktop PRIVATE -Wall -Wextra -Wno-unused-parameter
    -Wno-missing-field-initializers -Wno-cast-function-type)
target_link_options(dsrm_desktop PRIVATE -static -municode)
target_link_libraries(dsrm_desktop PRIVATE user32)
set_target_properties(dsrm_desktop PROPERTIES OUTPUT_NAME "DSRM-Desktop-Foundation")
dsr_attach_shaders(dsrm_desktop)

install(TARGETS dsrm_desktop RUNTIME DESTINATION .)
install(DIRECTORY "${CMAKE_BINARY_DIR}/generated/" DESTINATION shaders
        FILES_MATCHING PATTERN "*.spv")
