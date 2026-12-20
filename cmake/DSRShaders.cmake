# Shared shader generation used by all platforms. One list, one generator, one output.
function(dsr_attach_shaders target)
  if(NOT DSR_GLSLC)
    message(WARNING "dsr: glslc not found: the FSR 1 upscaler is left out of this build")
    return()
  endif()
  set(DSR_GEN_DIR "${CMAKE_BINARY_DIR}/generated")
  set(DSR_SHADERS_DIR "${CMAKE_SOURCE_DIR}/src/hle/nvn/shaders")
  file(GLOB DSR_SHADER_INPUTS CONFIGURE_DEPENDS
       "${DSR_SHADERS_DIR}/*.vert" "${DSR_SHADERS_DIR}/*.frag" "${DSR_SHADERS_DIR}/*.glsl")
  if(NOT TARGET dsr_fsr1_shaders)
    add_custom_command(OUTPUT "${DSR_GEN_DIR}/fsr1_spv.h"
      COMMAND ${CMAKE_COMMAND} "-DGLSLC=${DSR_GLSLC}" "-DSRC_DIR=${DSR_SHADERS_DIR}"
              "-DOUT=${DSR_GEN_DIR}/fsr1_spv.h" "-DWORK=${DSR_GEN_DIR}"
              -P "${CMAKE_SOURCE_DIR}/cmake/build_fsr1_spv.cmake"
      DEPENDS ${DSR_SHADER_INPUTS} "${CMAKE_SOURCE_DIR}/cmake/build_fsr1_spv.cmake"
      VERBATIM)
    add_custom_target(dsr_fsr1_shaders DEPENDS "${DSR_GEN_DIR}/fsr1_spv.h")
  endif()
  add_dependencies(${target} dsr_fsr1_shaders)
  target_include_directories(${target} PRIVATE "${DSR_GEN_DIR}")
  target_compile_definitions(${target} PRIVATE DSR_HAVE_FSR1=1)
  message(STATUS "dsr: shared Enhanced shaders with ${DSR_GLSLC}")
endfunction()
