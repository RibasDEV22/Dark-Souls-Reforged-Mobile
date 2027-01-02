cmake_minimum_required(VERSION 3.22)
project(dsr_native LANGUAGES C CXX ASM)

# Build identifier logged at startup: the commit CI built (GITHUB_SHA) or the local checkout.
set(DSR_BUILD_ID "$ENV{GITHUB_SHA}")
if(NOT DSR_BUILD_ID)
  execute_process(COMMAND git rev-parse HEAD WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
                  OUTPUT_VARIABLE DSR_BUILD_ID OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
endif()
if(NOT DSR_BUILD_ID)
  set(DSR_BUILD_ID "unknown")
endif()
string(SUBSTRING "${DSR_BUILD_ID}" 0 7 DSR_BUILD_ID)
add_compile_definitions(DSR_BUILD_ID="${DSR_BUILD_ID}")

# VSE artifacts survive a non-graphics application update. Reconfigure on changes
# to every direct compiler input, then scope the heavier pipeline recipes to the
# actual backend implementation as well.
function(dsr_vesper_fingerprint out)
    set(material "${CMAKE_CXX_COMPILER_ID}:${CMAKE_CXX_COMPILER_VERSION}")
    foreach(path IN LISTS ARGN)
        set(file "${CMAKE_CURRENT_SOURCE_DIR}/${path}")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${file}")
        file(SHA256 "${file}" hash)
        string(APPEND material ":${path}:${hash}")
    endforeach()
    string(SHA256 result "${material}")
    set(${out} "${result}" PARENT_SCOPE)
endfunction()
dsr_vesper_fingerprint(DSR_VSE_SHADER_ID
    src/hle/nvn/shader/translator.cpp
    src/hle/nvn/shader/translator.h
    src/hle/nvn/shader/spirv_builder.h
    src/hle/nvn/reforged_shadows/policy.h
    src/hle/nvn/reforged_water/vertex_waves.h
    src/hle/nvn/reforged_water/policy.h
    src/hle/nvn/vesper_shader/engine.h
    src/hle/nvn/vesper_shader/patch_registry.h
    src/hle/nvn/enhanced_optimization/engine.h
    src/hle/nvn/enhanced_optimization/patch_engine.h
    third_party/spirv/spirv.h)
dsr_vesper_fingerprint(DSR_VSE_BACKEND_ID
    src/hle/nvn/vk_backend.cpp
    src/hle/nvn/flat_map.h
    src/hle/nvn/reforged_water/perfect_material.h
    src/hle/nvn/reforged_water/native_registry.h
    src/hle/nvn/reforged_water/vesper_normal_data.h
    src/hle/nvn/shaders/reforged_water.frag
    cmake/build_fsr1_spv.cmake
    src/hle/nvn/nvn_types.h
    src/hle/nvn/backend.h
    src/hle/nvn/vesper_graphic_rendering/vulkan_context.h
    src/hle/nvn/vesper_shader/pipeline_recipe.h
    src/hle/nvn/enhanced_optimization/engine.h
    src/hle/nvn/enhanced_optimization/patch_engine.h)
string(SHA256 DSR_VSE_PIPELINE_ID "${DSR_VSE_SHADER_ID}:${DSR_VSE_BACKEND_ID}")
add_compile_definitions(DSR_VSE_SHADER_ID="${DSR_VSE_SHADER_ID}"
                        DSR_VSE_PIPELINE_ID="${DSR_VSE_PIPELINE_ID}")


set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(DSR_ENABLE_IPO "Experimental interprocedural optimization for Android runtime" OFF)

# All HLE functions register themselves from static constructors, so the core is an OBJECT library:
# a static archive would let the linker drop "unreferenced" HLE translation units.
file(GLOB_RECURSE DSR_CORE_SOURCES CONFIGURE_DEPENDS
    src/common/*.cpp
    src/loader/*.cpp
    src/arch/*.cpp
    src/hle/*.cpp
    src/runtime/*.cpp)
# x64 translator uses Win32 and Dynarmic; only the Windows target links it.
list(FILTER DSR_CORE_SOURCES EXCLUDE REGEX "/arch/x64/")

if(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64" OR ANDROID_ABI STREQUAL "arm64-v8a")
    list(APPEND DSR_CORE_SOURCES src/arch/arm64/abi.S)
    set(DSR_ARM64 ON)
endif()

# FSR 1 upscaler shaders (settings fsr): GLSL compiled to SPIR-V at build time with glslc, which the Android NDK ships
# (shader-tools/) and the Vulkan SDK too (from pull request #47). Without it the build still works: FSR is left out
# (DSR_HAVE_FSR1 not defined) and the picture is enlarged by the plain blit. (FXAA's SPIR-V is checked in:
# src/hle/nvn/postfx_spv.h, from shaders/ by tools/gen_postfx_shaders.py.)
set(DSR_GLSLC_HINTS)
if(ANDROID AND ANDROID_NDK AND ANDROID_NDK_HOST_SYSTEM_NAME)
  list(APPEND DSR_GLSLC_HINTS "${ANDROID_NDK}/shader-tools/${ANDROID_NDK_HOST_SYSTEM_NAME}")
endif()
if(ANDROID)
  foreach(_ndk IN ITEMS "${ANDROID_NDK}" "${CMAKE_ANDROID_NDK}")
    foreach(_host IN ITEMS "${ANDROID_NDK_HOST_SYSTEM_NAME}" linux-x86_64 darwin-x86_64 windows-x86_64)
      list(APPEND DSR_GLSLC_HINTS "${_ndk}/shader-tools/${_host}")
    endforeach()
  endforeach()
endif()
find_program(DSR_GLSLC glslc HINTS ${DSR_GLSLC_HINTS} ENV VULKAN_SDK PATH_SUFFIXES Bin bin NO_CMAKE_FIND_ROOT_PATH)
if((ANDROID OR WIN32) AND NOT DSR_GLSLC)
  message(FATAL_ERROR "Enhanced Rendering requires glslc; install NDK shader-tools or Vulkan SDK / shaderc or set DSR_GLSLC")
endif()
include(cmake/DSRShaders.cmake)

# Phase I: native Win64 loader/WSI foundation. Do not fall through to Linux
# dry-run targets or try to execute AArch64 machine code directly on x64.
if(WIN32 AND NOT ANDROID)
    add_subdirectory(src/platform/windows)
    return()
endif()
add_library(dsrcore OBJECT ${DSR_CORE_SOURCES})
target_include_directories(dsrcore PUBLIC src third_party/spirv)
dsr_attach_shaders(dsrcore)
target_compile_options(dsrcore PRIVATE
    -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -Wno-cast-function-type
    $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>)
if(ANDROID)
    # The Android Gradle plugin builds its debug variant with CMAKE_BUILD_TYPE=Debug (-O0). The emulator must
    # be optimised whatever the variant: these come after the build type's flags, so they win.
    message(STATUS "dsr: CMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE}; native code forced to -O2")
    target_compile_options(dsrcore PRIVATE -O2 -fno-omit-frame-pointer)
endif()
if(ANDROID)
    # abi.S reads the thread_local dsr_host_x18 through TLSDESC relocations, which needs real ELF TLS
    # (API 29+). Emulated TLS would rename the symbol and break the link.
    target_compile_options(dsrcore PUBLIC -fno-emulated-tls)
endif()
if(DSR_ARM64 AND NOT ANDROID)
    # Android reserves x18 by default; on other arm64 targets reserve it explicitly so host code
    # never depends on a value guest code may have clobbered.
    target_compile_options(dsrcore PUBLIC -ffixed-x18)
endif()

if(ANDROID)
    # libadrenotools (BSD-2-Clause): loads custom Vulkan drivers (settings.txt gpu_driver) and BCeNabler. Its hook
    # libraries (libhook_impl.so, libmain_hook.so, ...) are packaged in the APK and loaded from the app's native
    # library folder (hence useLegacyPackaging in android/app/build.gradle).
    add_subdirectory(third_party/libadrenotools)
    target_include_directories(dsrcore PRIVATE third_party/libadrenotools/include)
    add_library(dsr SHARED
        src/platform/android/android_main.cpp
        ${ANDROID_NDK}/sources/android/native_app_glue/android_native_app_glue.c)
    target_include_directories(dsr PRIVATE ${ANDROID_NDK}/sources/android/native_app_glue)
    target_link_libraries(dsr PRIVATE dsrcore adrenotools android log aaudio mediandk z)
    if(DSR_ENABLE_IPO)
        # Android NDK Clang uses LLD and supports ThinLTO directly. CMake's
        # CheckIPOSupported probe incorrectly selects the obsolete GNU gold
        # linker for its temporary ARMv7 test, even when the real target is
        # ARM64. Avoid that host-side probe and enable the NDK-supported mode.
        target_compile_options(dsrcore PRIVATE -flto=thin)
        # abi.S accesses dsr_host_x18 through a TLSDESC relocation. ThinLTO
        # cannot see references made only from assembly and may internalize the
        # C++ definition, leaving the final ARM64 link with an undefined symbol.
        # Keep the owning translation unit as a regular ELF object; the rest of
        # dsrcore remains eligible for ThinLTO.
        set_source_files_properties(src/arch/arch.cpp PROPERTIES
            COMPILE_OPTIONS "-fno-lto")
        target_compile_options(dsr PRIVATE -flto=thin)
        target_link_options(dsr PRIVATE -flto=thin)
        message(STATUS "dsr: Android ThinLTO enabled with NDK Clang/LLD")
    endif()
    # Keep ANativeActivity_onCreate exported from the glue.
    target_link_options(dsr PRIVATE -u ANativeActivity_onCreate)
    foreach(target dsr hook_impl main_hook file_redirect_hook gsl_alloc_hook)
        target_link_options(${target} PRIVATE -Wl,-z,max-page-size=16384 -Wl,-z,common-page-size=16384)
    endforeach()
else()
    add_executable(dsr_dryrun src/platform/host/dryrun_main.cpp)
    target_link_libraries(dsr_dryrun PRIVATE dsrcore pthread)
    # Translates a shader dump written by the app (tools/shader_tool/shader_tool.cpp).
    add_executable(dsr_shader_tool tools/shader_tool/shader_tool.cpp)
    target_link_libraries(dsr_shader_tool PRIVATE dsrcore pthread)
endif()

# ---- tests (host only; on arm64 they also exercise the assembly transition code) ----
if(NOT ANDROID)
    set(DSR_TEST_SOURCES tests/runtime_tests.cpp)
    if(DSR_ARM64)
        list(APPEND DSR_TEST_SOURCES tests/guest_test.S)
    endif()
    add_executable(dsr_tests ${DSR_TEST_SOURCES})
    target_link_libraries(dsr_tests PRIVATE dsrcore pthread)
    enable_testing()
    add_test(NAME dsr_tests COMMAND dsr_tests)

    # Keep combat authority, PvP direction, and native-impact policies in the
    # normal host test suite instead of relying on an ad-hoc workflow step.
    add_executable(mimic_combat_tests tests/mimic_combat_tests.cpp)
    target_include_directories(mimic_combat_tests PRIVATE src)
    target_compile_options(mimic_combat_tests PRIVATE -Wall -Wextra -Werror -UNDEBUG)
    add_test(NAME mimic_combat_tests COMMAND mimic_combat_tests)

    add_executable(vesper_shader_tests tests/vesper_shader_tests.cpp src/hle/nvn/shader/translator.cpp)
    target_include_directories(vesper_shader_tests PRIVATE src third_party/spirv)
    target_link_libraries(vesper_shader_tests PRIVATE pthread)
    target_compile_options(vesper_shader_tests PRIVATE -UNDEBUG)
    add_test(NAME vesper_shader_tests COMMAND vesper_shader_tests
             "${CMAKE_CURRENT_BINARY_DIR}/vesper_test_cache.bin")

    add_executable(enhanced_performance_engine_tests tests/enhanced_performance_engine_tests.cpp)
    target_include_directories(enhanced_performance_engine_tests PRIVATE src)
    target_compile_options(enhanced_performance_engine_tests PRIVATE -UNDEBUG)
    add_test(NAME enhanced_performance_engine_tests COMMAND enhanced_performance_engine_tests)

    add_executable(enhanced_optimization_engine_tests tests/enhanced_optimization_engine_tests.cpp)
    target_include_directories(enhanced_optimization_engine_tests PRIVATE src)
    target_link_libraries(enhanced_optimization_engine_tests PRIVATE pthread)
    target_compile_options(enhanced_optimization_engine_tests PRIVATE -UNDEBUG)
    add_test(NAME enhanced_optimization_engine_tests COMMAND enhanced_optimization_engine_tests)

    add_executable(vesper_graphic_rendering_tests
        tests/vesper_graphic_rendering_tests.cpp
        src/hle/nvn/vesper_graphic_rendering/render_controller.cpp)
    target_include_directories(vesper_graphic_rendering_tests PRIVATE src)
    target_compile_options(vesper_graphic_rendering_tests PRIVATE -UNDEBUG)
    add_test(NAME vesper_graphic_rendering_tests COMMAND vesper_graphic_rendering_tests)

    add_executable(enhanced_aa_policy_tests tests/enhanced_aa_policy_tests.cpp)
    target_include_directories(enhanced_aa_policy_tests PRIVATE src)
    target_compile_options(enhanced_aa_policy_tests PRIVATE -UNDEBUG)
    add_test(NAME enhanced_aa_policy_tests COMMAND enhanced_aa_policy_tests)
endif()
