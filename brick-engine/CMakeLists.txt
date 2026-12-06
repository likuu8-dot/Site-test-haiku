cmake_minimum_required(VERSION 3.16)
project(BrickEngine LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Threads REQUIRED)

add_executable(brick_engine
  src/main.cpp
  src/world.cpp
  src/raycast.cpp
  src/renderer.cpp
)

target_link_libraries(brick_engine PRIVATE Threads::Threads)

if(MSVC)
  target_compile_options(brick_engine PRIVATE /W4 /permissive-)
else()
  target_compile_options(brick_engine PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Interactive viewer (needs SDL2). Built only if SDL2 is found.
find_package(SDL2 CONFIG QUIET)
if(NOT TARGET SDL2::SDL2)
  find_package(SDL2 QUIET)
endif()

if(TARGET SDL2::SDL2)
  add_executable(brick_viewer
    src/viewer.cpp
    src/world.cpp
    src/raycast.cpp
    src/renderer.cpp
  )
  target_link_libraries(brick_viewer PRIVATE SDL2::SDL2 Threads::Threads)
  if(TARGET SDL2::SDL2main)
    target_link_libraries(brick_viewer PRIVATE SDL2::SDL2main)
  endif()
  if(MSVC)
    target_compile_options(brick_viewer PRIVATE /W4 /permissive-)
  else()
    target_compile_options(brick_viewer PRIVATE -Wall -Wextra -Wpedantic)
  endif()
else()
  message(STATUS "SDL2 not found: brick_viewer will not be built")
endif()
