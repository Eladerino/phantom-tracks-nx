# The Switch programs (devkitA64): the recompiled game from a host build's recomp_generated folder as a static library,
# and the program packed as an NRO. Used by each game's frontend/CMakeLists.txt. (PH_SWITCH turns the Switch build on
# for every game: the name is from when Phantom Hourglass was the only one.)

# ROM-free CI: compile the Switch program's own sources as an OBJECT library, with no recompiled game, no link and
# no NRO (the game's C comes from a player's ROM and is never in CI). Default OFF: a real build is unchanged.
option(NTR_SWITCH_COMPILE_ONLY "Switch: compile the program sources only, no recompiled game, link or NRO (ROM-free CI)" OFF)

# ntr_switch_compile_only(<target>): what ntr_switch_program applies to a program, minus the game, the link and the
# packaging. The linked libraries are usage requirements only on an OBJECT library (includes and definitions).
function(ntr_switch_compile_only target)
  find_path(NTR_GLES3_INCLUDE GLES3/gl3.h)
  if(NOT NTR_GLES3_INCLUDE)
    message(FATAL_ERROR "GLES3/gl3.h not found (switch-mesa is required for the Switch presenter)")
  endif()
  target_include_directories(${target} PRIVATE src ${NTR_ENGINE_DIR}/frontend/src ${NTR_ENGINE_DIR}/third_party/stb ${NTR_GLES3_INCLUDE})
  target_compile_options(${target} PRIVATE -O2)
  target_link_libraries(${target} PRIVATE ntr_runtime ntr_common SDL3::SDL3-static nx)
endfunction()

# ntr_switch_game(<lib> <generated dir>): the recompiled C, linked into the NRO.
function(ntr_switch_game lib dir)
  if(NOT EXISTS "${dir}/func_table.c")
    message(FATAL_ERROR "'${dir}' must be a host build's recomp_generated folder (cmake --build --preset linux-release-generate in this game's folder)")
  endif()
  file(GLOB shards CONFIGURE_DEPENDS "${dir}/funcs_*.c")
  add_library(${lib} STATIC ${dir}/func_table.c ${shards})
  target_include_directories(${lib} PRIVATE ${dir} ${NTR_ENGINE_DIR}/runtime/include)
  target_compile_definitions(${lib} PRIVATE NTR_GAME_MODULE=1)
  set_target_properties(${lib} PROPERTIES C_VISIBILITY_PRESET hidden)
  target_compile_options(${lib} PRIVATE -w -ffreestanding -fno-stack-protector -O2)
endfunction()

# ntr_switch_program(<target> <game lib> <title> <icon>): links the program and packs <target>.nro next to it.
# The presenter is the engine's gl_present.cpp on switch-mesa's GLES through SDL3-nx's EGL context. libGLESv2 is listed
# before SDL3-static: it needs libglapi, which reaches the link through SDL3-static's private dependencies.
function(ntr_switch_program target lib title icon)
  find_path(NTR_GLES3_INCLUDE GLES3/gl3.h)
  find_library(NTR_GLESv2_LIB GLESv2)
  if(NOT NTR_GLES3_INCLUDE OR NOT NTR_GLESv2_LIB)
    message(FATAL_ERROR "GLES3/gl3.h or libGLESv2 not found (switch-mesa is required for the Switch presenter)")
  endif()
  target_include_directories(${target} PRIVATE src ${NTR_ENGINE_DIR}/frontend/src ${NTR_ENGINE_DIR}/third_party/stb ${NTR_GLES3_INCLUDE})
  target_compile_options(${target} PRIVATE -O2)
  target_link_libraries(${target} PRIVATE ${lib} ntr_runtime ntr_common ${NTR_GLESv2_LIB} SDL3::SDL3-static nx)
  if(NOT EXISTS "${icon}")
    message(FATAL_ERROR "NRO icon not found: ${icon} (a 256x256 JPEG)")
  endif()
  find_program(NTR_ELF2NRO elf2nro PATHS "$ENV{DEVKITPRO}/tools/bin" NO_DEFAULT_PATH)
  find_program(NTR_NACPTOOL nacptool PATHS "$ENV{DEVKITPRO}/tools/bin" NO_DEFAULT_PATH)
  if(NOT NTR_ELF2NRO OR NOT NTR_NACPTOOL)
    message(FATAL_ERROR "elf2nro/nacptool not found in $ENV{DEVKITPRO}/tools/bin (devkitPro's switch-dev)")
  endif()
  set(out ${CMAKE_CURRENT_BINARY_DIR}/${target})
  add_custom_command(OUTPUT ${out}.nacp
    COMMAND ${NTR_NACPTOOL} --create "${title}" "Phantom Tracks" "${PROJECT_VERSION}" ${out}.nacp
    COMMENT "Creating ${target}.nacp" VERBATIM)
  add_custom_command(OUTPUT ${out}.nro
    COMMAND ${NTR_ELF2NRO} $<TARGET_FILE:${target}> ${out}.nro --icon=${icon} --nacp=${out}.nacp
    DEPENDS ${target} ${out}.nacp ${icon}
    COMMENT "Packaging ${target}.nro" VERBATIM)
  add_custom_target(${target}-nro ALL DEPENDS ${out}.nro)
endfunction()
