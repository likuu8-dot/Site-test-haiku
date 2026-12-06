cmake_minimum_required(VERSION 3.16)
project(BrickEngine LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Threads REQUIRED)

# Engine code shared by the PPM renderer and the viewer.
set(BRICK_CORE
  src/world.cpp
  src/raycast.cpp
  src/renderer.cpp
  src/farm.cpp
  src/tractor.cpp
  src/wind.cpp
  src/wheat.cpp
  src/micromodel.cpp
  src/house.cpp
  src/corn.cpp
  src/meadow.cpp
  src/silo.cpp
  src/combine.cpp
  src/character.cpp
  src/crops.cpp
  src/player.cpp
  src/scythe.cpp
  src/hud.cpp
  src/mow.cpp
)

function(brick_warnings target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /permissive-)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endfunction()

add_executable(brick_engine src/main.cpp ${BRICK_CORE})
target_link_libraries(brick_engine PRIVATE Threads::Threads)
brick_warnings(brick_engine)

# Interactive viewer (needs SDL2). Built only if SDL2 is found.
find_package(SDL2 CONFIG QUIET)
if(NOT TARGET SDL2::SDL2)
  find_package(SDL2 QUIET)
endif()

if(TARGET SDL2::SDL2)
  add_executable(brick_viewer src/viewer.cpp ${BRICK_CORE})
  target_link_libraries(brick_viewer PRIVATE SDL2::SDL2 Threads::Threads)
  if(TARGET SDL2::SDL2main)
    target_link_libraries(brick_viewer PRIVATE SDL2::SDL2main)
  endif()
  brick_warnings(brick_viewer)
else()
  message(STATUS "SDL2 not found: brick_viewer will not be built")
endif()
