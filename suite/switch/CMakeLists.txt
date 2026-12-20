# The Switch gateway: one NRO with a picker for Phantom Hourglass and Spirit Tracks (src/main.cpp). Build the two games
# for Switch first (games/ph and games/st, --preset switch), then:
#
#   cmake -S suite/switch -B <build> -G Ninja -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/Switch.cmake \
#         -DPH_NRO=<ph-recomp.nro> -DST_NRO=<st-recomp.nro>
#
# A game left out is shown as not in the build. Without the Switch toolchain this builds the PC tests and a picture of
# each screen (tests/).
cmake_minimum_required(VERSION 3.24)
project(PhantomTracksGateway VERSION 0.2.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
add_compile_options(-Wall -Wextra -Wno-unused-parameter)
get_filename_component(NTR_REPO_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(font ${NTR_REPO_DIR}/engine/frontend/res/fonts/Inter-Bold.ttf)
set(scenes ${CMAKE_CURRENT_SOURCE_DIR}/res)  # (drawn by tools/gen_scenes.py)
file(GLOB art CONFIGURE_DEPENDS ${scenes}/*.qoi)

add_library(gateway_core STATIC src/gateway.cpp src/canvas.cpp src/screens.cpp src/title_music.cpp src/jukebox.cpp src/options.cpp src/launcher_ux.cpp)
target_include_directories(gateway_core PUBLIC src PRIVATE ${NTR_REPO_DIR}/engine/third_party/stb)

# The games' own ROM tables and the shared lookup, through the engine's common path (engine/common in its
# suite configuration: both games' tables), so the picker runs the same SHA-1 check the games run at boot
# instead of trusting the header alone. Only the identification sources are taken (not rom.cpp/blz.cpp:
# nothing here opens a ROM as a Rom). The definition is the common library's own suite switch.
target_sources(gateway_core PRIVATE
  ${NTR_REPO_DIR}/engine/common/src/sha1.cpp
  ${NTR_REPO_DIR}/engine/common/src/known_roms.cpp
  ${NTR_REPO_DIR}/engine/common/src/game_registry.cpp
  ${NTR_REPO_DIR}/games/ph/game/known_roms.cpp
  ${NTR_REPO_DIR}/games/st/game/known_roms.cpp)
target_compile_definitions(gateway_core PRIVATE NTR_SUITE_BUILD=1)
target_include_directories(gateway_core PUBLIC ${NTR_REPO_DIR}/engine/common/include)

if(NOT CMAKE_SYSTEM_NAME STREQUAL "NintendoSwitch")
  enable_testing()
  add_executable(test_gateway tests/test_gateway.cpp)
  target_link_libraries(test_gateway PRIVATE gateway_core)
  add_test(NAME gateway COMMAND test_gateway)
  add_executable(test_music tests/test_music.cpp)
  target_link_libraries(test_music PRIVATE gateway_core)
  add_test(NAME music COMMAND test_music)
  add_executable(test_options tests/test_options.cpp)
  target_link_libraries(test_options PRIVATE gateway_core)
  add_test(NAME options COMMAND test_options)
  add_executable(test_launcher_ux tests/test_launcher_ux.cpp)
  target_link_libraries(test_launcher_ux PRIVATE gateway_core)
  add_test(NAME launcher_ux COMMAND test_launcher_ux)
  add_executable(preview tests/preview.cpp)  # preview <font> <res> <out folder>: the screens as .ppm
  target_link_libraries(preview PRIVATE gateway_core)
  return()
endif()

set(PH_NRO "" CACHE FILEPATH "Phantom Hourglass, built for Switch (ph-recomp.nro)")
set(ST_NRO "" CACHE FILEPATH "Spirit Tracks, built for Switch (st-recomp.nro)")
set(PH_LABEL "" CACHE STRING "Its version, as shown")
set(ST_LABEL "" CACHE STRING "Its version, as shown")
set(GATEWAY_ICON "${CMAKE_CURRENT_SOURCE_DIR}/icon.jpg" CACHE FILEPATH "256x256 JPEG icon")

add_executable(phantom-tracks src/main.cpp)
target_link_libraries(phantom-tracks PRIVATE gateway_core nx)

# romfs: the font, the two scenes, each game's program, and its stamp (SHA-256 and version: pack.cmake).
set(out ${CMAKE_CURRENT_BINARY_DIR}/phantom-tracks)
add_custom_command(OUTPUT ${out}.nro
  COMMAND ${CMAKE_COMMAND} -D "ROMFS=${CMAKE_CURRENT_BINARY_DIR}/romfs" -D "FONT=${font}" -D "SCENES=${scenes}"
          -D "PH_NRO=${PH_NRO}" -D "ST_NRO=${ST_NRO}" -D "PH_LABEL=${PH_LABEL}" -D "ST_LABEL=${ST_LABEL}"
          -P ${CMAKE_CURRENT_SOURCE_DIR}/pack.cmake
  COMMAND ${NX_NACPTOOL_EXE} --create "Phantom Tracks" "Phantom Tracks" "${PROJECT_VERSION}" ${out}.nacp
  COMMAND ${NX_ELF2NRO_EXE} $<TARGET_FILE:phantom-tracks> ${out}.nro --icon=${GATEWAY_ICON} --nacp=${out}.nacp
          --romfsdir=${CMAKE_CURRENT_BINARY_DIR}/romfs
  DEPENDS phantom-tracks ${font} ${art} ${PH_NRO} ${ST_NRO} ${GATEWAY_ICON} ${CMAKE_CURRENT_SOURCE_DIR}/pack.cmake
  COMMENT "Packing phantom-tracks.nro" VERBATIM)
add_custom_target(gateway-nro ALL DEPENDS ${out}.nro)
